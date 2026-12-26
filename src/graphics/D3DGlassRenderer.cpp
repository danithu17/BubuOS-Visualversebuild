#include "D3DGlassRenderer.h"
#include "GlassParams.h"

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <fstream>
#include <vector>
#include <string>
#include <memory>
#include <algorithm>
#include <cstring>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

namespace visualverse::graphics {
using Microsoft::WRL::ComPtr;

namespace {
std::wstring ExecutableDirectory() {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L".";
    std::wstring full(path, length);
    const size_t slash = full.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : full.substr(0, slash);
}

bool ReadBytes(const std::wstring& path, std::vector<char>& bytes) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const auto size = file.tellg();
    if (size <= 0) return false;
    bytes.resize(static_cast<size_t>(size));
    file.seekg(0, std::ios::beg);
    return static_cast<bool>(file.read(bytes.data(), static_cast<std::streamsize>(bytes.size())));
}

struct SurfaceResources {
    HWND hwnd = nullptr;
    int width = 0;
    int height = 0;
    ComPtr<ID3D11Texture2D> capture;
    ComPtr<ID3D11ShaderResourceView> captureSrv;
    ComPtr<ID3D11Texture2D> output;
    ComPtr<ID3D11RenderTargetView> outputRtv;
    ComPtr<ID3D11Texture2D> staging;
    HDC memoryDc = nullptr;
    HBITMAP dib = nullptr;
    HBITMAP oldBitmap = nullptr;
    void* dibBits = nullptr;

    void Reset() {
        if (memoryDc && oldBitmap) SelectObject(memoryDc, oldBitmap);
        if (dib) DeleteObject(dib);
        if (memoryDc) DeleteDC(memoryDc);
        memoryDc = nullptr; dib = nullptr; oldBitmap = nullptr; dibBits = nullptr;
        capture.Reset(); captureSrv.Reset(); output.Reset(); outputRtv.Reset(); staging.Reset();
        width = 0; height = 0;
    }
    ~SurfaceResources() { Reset(); }
};
}

struct D3DGlassRenderer::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> desktop;
    ComPtr<ID3D11ShaderResourceView> desktopSrv;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> blend;
    std::vector<std::unique_ptr<SurfaceResources>> surfaces;
    RECT outputRect{};
    bool hasDesktop = false;
    bool ready = false;
    ULONGLONG startTick = GetTickCount64();

    bool CreateDesktopTexture(ID3D11Texture2D* source, std::wstring& error) {
        D3D11_TEXTURE2D_DESC src{};
        source->GetDesc(&src);
        if (src.Format != DXGI_FORMAT_B8G8R8A8_UNORM &&
            src.Format != DXGI_FORMAT_R8G8B8A8_UNORM) {
            error = L"Desktop Duplication returned an unsupported pixel format.";
            return false;
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = src.Width; desc.Height = src.Height; desc.MipLevels = 0; desc.ArraySize = 1;
        desc.Format = src.Format; desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        desktop.Reset(); desktopSrv.Reset();
        HRESULT hr = device->CreateTexture2D(&desc, nullptr, &desktop);
        if (FAILED(hr)) { error = L"Could not create the mipmapped desktop texture."; return false; }
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = desc.Format; view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MostDetailedMip = 0; view.Texture2D.MipLevels = UINT(-1);
        hr = device->CreateShaderResourceView(desktop.Get(), &view, &desktopSrv);
        if (FAILED(hr)) { error = L"Could not create the desktop shader-resource view."; return false; }
        return true;
    }

    bool CaptureDesktop(UINT timeoutMs, std::wstring* error = nullptr) {
        if (!duplication) return false;
        DXGI_OUTDUPL_FRAME_INFO frameInfo{};
        ComPtr<IDXGIResource> resource;
        HRESULT hr = duplication->AcquireNextFrame(timeoutMs, &frameInfo, &resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return hasDesktop;
        if (hr == DXGI_ERROR_ACCESS_LOST) { hasDesktop = false; return false; }
        if (FAILED(hr)) {
            if (error) *error = L"Desktop Duplication could not acquire a frame.";
            return hasDesktop;
        }
        ComPtr<ID3D11Texture2D> source;
        hr = resource.As(&source);
        if (SUCCEEDED(hr)) {
            D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc);
            D3D11_TEXTURE2D_DESC current{};
            if (desktop) desktop->GetDesc(&current);
            if (!desktop || current.Width != desc.Width || current.Height != desc.Height ||
                current.Format != desc.Format) {
                std::wstring local;
                if (!CreateDesktopTexture(source.Get(), error ? *error : local)) {
                    duplication->ReleaseFrame(); return false;
                }
            }
            context->CopySubresourceRegion(desktop.Get(), 0, 0, 0, 0, source.Get(), 0, nullptr);
            context->GenerateMips(desktopSrv.Get());
            hasDesktop = true;
        }
        duplication->ReleaseFrame();
        return hasDesktop;
    }

    SurfaceResources* GetSurface(HWND hwnd, int width, int height) {
        for (auto& entry : surfaces) {
            if (entry->hwnd == hwnd && entry->width == width && entry->height == height)
                return entry.get();
            if (entry->hwnd == hwnd) entry->Reset();
        }
        auto created = std::make_unique<SurfaceResources>();
        SurfaceResources* s = created.get();
        s->hwnd = hwnd; s->width = width; s->height = height;
        D3D11_TEXTURE2D_DESC desktopDesc{}; desktop->GetDesc(&desktopDesc);
        D3D11_TEXTURE2D_DESC captureDesc{};
        captureDesc.Width = static_cast<UINT>(width); captureDesc.Height = static_cast<UINT>(height);
        captureDesc.MipLevels = 0; captureDesc.ArraySize = 1; captureDesc.Format = desktopDesc.Format;
        captureDesc.SampleDesc.Count = 1; captureDesc.Usage = D3D11_USAGE_DEFAULT;
        captureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        captureDesc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        HRESULT hr = device->CreateTexture2D(&captureDesc, nullptr, &s->capture);
        if (FAILED(hr)) return nullptr;

        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = captureDesc.Format; view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = UINT(-1);
        hr = device->CreateShaderResourceView(s->capture.Get(), &view, &s->captureSrv);
        if (FAILED(hr)) return nullptr;

        D3D11_TEXTURE2D_DESC outputDesc{};
        outputDesc.Width = static_cast<UINT>(width); outputDesc.Height = static_cast<UINT>(height);
        outputDesc.MipLevels = 1; outputDesc.ArraySize = 1;
        outputDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; outputDesc.SampleDesc.Count = 1;
        outputDesc.Usage = D3D11_USAGE_DEFAULT; outputDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
        hr = device->CreateTexture2D(&outputDesc, nullptr, &s->output);
        if (FAILED(hr)) return nullptr;
        hr = device->CreateRenderTargetView(s->output.Get(), nullptr, &s->outputRtv);
        if (FAILED(hr)) return nullptr;

        D3D11_TEXTURE2D_DESC stagingDesc = outputDesc;
        stagingDesc.Usage = D3D11_USAGE_STAGING; stagingDesc.BindFlags = 0;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        hr = device->CreateTexture2D(&stagingDesc, nullptr, &s->staging);
        if (FAILED(hr)) return nullptr;

        HDC screen = GetDC(nullptr);
        s->memoryDc = CreateCompatibleDC(screen);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width; bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
        s->dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &s->dibBits, nullptr, 0);
        ReleaseDC(nullptr, screen);
        if (!s->memoryDc || !s->dib || !s->dibBits) return nullptr;
        s->oldBitmap = static_cast<HBITMAP>(SelectObject(s->memoryDc, s->dib));
        surfaces.push_back(std::move(created));
        return s;
    }

    bool DrawGlass(const GlassSurface& surface, float seconds) {
        if (!surface.window || !IsWindowVisible(surface.window)) return true;
        const int width = surface.bounds.right - surface.bounds.left;
        const int height = surface.bounds.bottom - surface.bounds.top;
        if (width < 2 || height < 2) return true;
        const int sourceX = surface.bounds.left - outputRect.left;
        const int sourceY = surface.bounds.top - outputRect.top;
        if (sourceX < 0 || sourceY < 0) return true;

        SurfaceResources* resources = GetSurface(surface.window, width, height);
        if (!resources) return false;
        D3D11_TEXTURE2D_DESC desktopDesc{}; desktop->GetDesc(&desktopDesc);
        if (sourceX + width > static_cast<int>(desktopDesc.Width) ||
            sourceY + height > static_cast<int>(desktopDesc.Height)) return true;

        D3D11_BOX box{};
        box.left = static_cast<UINT>(sourceX); box.top = static_cast<UINT>(sourceY);
        box.front = 0; box.right = static_cast<UINT>(sourceX + width);
        box.bottom = static_cast<UINT>(sourceY + height); box.back = 1;
        context->CopySubresourceRegion(resources->capture.Get(), 0, 0, 0, 0, desktop.Get(), 0, &box);
        context->GenerateMips(resources->captureSrv.Get());

        GlassParams params{};
        params.uA = {static_cast<float>(width), static_cast<float>(height), width * 0.5f, height * 0.5f};
        params.uB = {static_cast<float>(width), static_cast<float>(height), 0.0f, 0.0f};
        params.uC = {static_cast<float>(width), static_cast<float>(height), 1.0f, seconds};
        params.uD = {2.15f, 5.0f, 0.02f, 0.015f};
        params.uE = {0.0025f, surface.cornerRadius, 0.22f, 10.0f};
        params.uF = {0.20f, 0.21f, 0.24f, 1.0f};
        params.uG = {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)};
        params.uH = {0.0f, 0.0f, 8.0f, 1.0f};
        params.uI = {0.0f, 1.0f, surface.blurRadius, 0.0f};
        params.uJ = {0.0f, 0.0f, 0.0f, 0.0f};
        params.uK = {surface.layer, 1.0f, 1.0f, 1.0f};

        const float clear[4]{0,0,0,0};
        context->OMSetRenderTargets(1, resources->outputRtv.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(resources->outputRtv.Get(), clear);
        D3D11_VIEWPORT vp{};
        vp.Width = static_cast<float>(width); vp.Height = static_cast<float>(height);
        vp.MinDepth = 0.0f; vp.MaxDepth = 1.0f;
        context->RSSetViewports(1, &vp);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertexShader.Get(), nullptr, 0);
        context->PSSetShader(pixelShader.Get(), nullptr, 0);
        context->UpdateSubresource(constants.Get(), 0, nullptr, &params, 0, 0);
        ID3D11Buffer* cb = constants.Get();
        context->VSSetConstantBuffers(0, 1, &cb); context->PSSetConstantBuffers(0, 1, &cb);
        ID3D11ShaderResourceView* srv = resources->captureSrv.Get();
        context->PSSetShaderResources(0, 1, &srv);
        ID3D11SamplerState* samplerPtr = sampler.Get(); context->PSSetSamplers(0, 1, &samplerPtr);
        ID3D11BlendState* blendPtr = blend.Get();
        const float factor[4]{0,0,0,0};
        context->OMSetBlendState(blendPtr, factor, 0xffffffff);
        context->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        context->PSSetShaderResources(0, 1, &none);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(resources->staging.Get(), resources->output.Get());

        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT hr = context->Map(resources->staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(hr)) return false;
        auto* dst = static_cast<unsigned char*>(resources->dibBits);
        const auto* src = static_cast<const unsigned char*>(mapped.pData);
        for (int y = 0; y < height; ++y)
            std::memcpy(dst + static_cast<size_t>(y) * width * 4,
                        src + static_cast<size_t>(y) * mapped.RowPitch, static_cast<size_t>(width) * 4);
        context->Unmap(resources->staging.Get(), 0);

        POINT destination{surface.bounds.left, surface.bounds.top};
        SIZE size{width, height}; POINT source{0, 0};
        BLENDFUNCTION alpha{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        HDC screen = GetDC(nullptr);
        const BOOL updated = UpdateLayeredWindow(surface.window, screen, &destination, &size,
            resources->memoryDc, &source, 0, &alpha, ULW_ALPHA);
        ReleaseDC(nullptr, screen);
        return updated != FALSE;
    }
};

D3DGlassRenderer::D3DGlassRenderer() : impl_(std::make_unique<Impl>()) {}
D3DGlassRenderer::~D3DGlassRenderer() { Shutdown(); }

bool D3DGlassRenderer::Initialize(HWND owner, std::wstring& error) {
    Shutdown();
    impl_ = std::make_unique<Impl>();
    auto& p = *impl_;
    D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL obtained{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, requested, 1, D3D11_SDK_VERSION,
        &p.device, &obtained, &p.context);
    if (FAILED(hr)) {
        error = L"Direct3D 11 feature level 11.0 is not available on this graphics device.";
        return false;
    }

    ComPtr<IDXGIDevice> dxgiDevice;
    hr = p.device.As(&dxgiDevice);
    if (FAILED(hr)) { error = L"Could not access the DXGI device."; return false; }
    ComPtr<IDXGIAdapter> adapter;
    hr = dxgiDevice->GetAdapter(&adapter);
    if (FAILED(hr)) { error = L"Could not access the graphics adapter."; return false; }

    const HMONITOR primary = MonitorFromPoint(POINT{0,0}, MONITOR_DEFAULTTOPRIMARY);
    bool duplicationCreated = false;
    for (UINT i = 0; ; ++i) {
        ComPtr<IDXGIOutput> output;
        if (adapter->EnumOutputs(i, &output) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_OUTPUT_DESC desc{};
        if (FAILED(output->GetDesc(&desc)) || desc.Monitor != primary) continue;
        p.outputRect = desc.DesktopCoordinates;
        ComPtr<IDXGIOutput1> output1;
        if (FAILED(output.As(&output1))) continue;
        hr = output1->DuplicateOutput(p.device.Get(), &p.duplication);
        if (SUCCEEDED(hr)) { duplicationCreated = true; break; }
    }
    if (!duplicationCreated) {
        error = L"Could not capture the primary monitor with DXGI Desktop Duplication.";
        return false;
    }

    std::vector<char> vsBytes, psBytes;
    const std::wstring base = ExecutableDirectory();
    if (!ReadBytes(base + L"\\glass_vs.cso", vsBytes) ||
        !ReadBytes(base + L"\\glass_ps.cso", psBytes)) {
        error = L"glass_vs.cso or glass_ps.cso is missing. Keep both shader files next to VisualVerse.exe.";
        return false;
    }
    hr = p.device->CreateVertexShader(vsBytes.data(), vsBytes.size(), nullptr, &p.vertexShader);
    if (FAILED(hr)) { error = L"Could not load the BubuOS vertex shader."; return false; }
    hr = p.device->CreatePixelShader(psBytes.data(), psBytes.size(), nullptr, &p.pixelShader);
    if (FAILED(hr)) { error = L"Could not load the BubuOS pixel shader."; return false; }

    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = sizeof(GlassParams); cb.Usage = D3D11_USAGE_DEFAULT; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    hr = p.device->CreateBuffer(&cb, nullptr, &p.constants);
    if (FAILED(hr)) { error = L"Could not create the 176-byte glass parameter buffer."; return false; }

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    hr = p.device->CreateSamplerState(&sampler, &p.sampler);
    if (FAILED(hr)) { error = L"Could not create the linear clamp sampler."; return false; }

    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = D3D11_BLEND_ONE; target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha = D3D11_BLEND_ONE; target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    hr = p.device->CreateBlendState(&blend, &p.blend);
    if (FAILED(hr)) { error = L"Could not create the premultiplied-alpha blend state."; return false; }

    if (!p.CaptureDesktop(100, &error)) {
        if (error.empty()) error = L"Could not obtain the first desktop frame.";
        return false;
    }
    p.ready = true;
    (void)owner;
    return true;
}

void D3DGlassRenderer::Render(const std::vector<GlassSurface>& surfaces) {
    if (!impl_ || !impl_->ready) return;
    auto& p = *impl_;
    if (!p.CaptureDesktop(0, nullptr)) return;
    const float seconds = static_cast<float>(GetTickCount64() - p.startTick) / 1000.0f;
    for (const auto& surface : surfaces) {
        if (!surface.window || !IsWindowVisible(surface.window)) continue;
        p.DrawGlass(surface, seconds);
    }
}

void D3DGlassRenderer::Shutdown() {
    if (!impl_) return;
    auto& p = *impl_;
    p.ready = false;
    p.surfaces.clear();
    p.duplication.Reset(); p.desktopSrv.Reset(); p.desktop.Reset();
    p.vertexShader.Reset(); p.pixelShader.Reset(); p.constants.Reset();
    p.sampler.Reset(); p.blend.Reset(); p.context.Reset(); p.device.Reset();
}

bool D3DGlassRenderer::IsReady() const noexcept {
    return impl_ && impl_->ready;
}

} // namespace visualverse::graphics
