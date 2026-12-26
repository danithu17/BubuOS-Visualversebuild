#pragma once
#include <windows.h>
#include <memory>
#include <vector>
#include <string>

namespace visualverse::graphics {

struct GlassSurface {
    HWND window = nullptr;
    RECT bounds{};
    float layer = 2.0f;
    float cornerRadius = 20.0f;
    float blurRadius = 8.0f;
};

class D3DGlassRenderer {
public:
    D3DGlassRenderer();
    ~D3DGlassRenderer();
    D3DGlassRenderer(const D3DGlassRenderer&) = delete;
    D3DGlassRenderer& operator=(const D3DGlassRenderer&) = delete;

    bool Initialize(HWND owner, std::wstring& error);
    void Render(const std::vector<GlassSurface>& surfaces);
    void Shutdown();
    bool IsReady() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace visualverse::graphics
