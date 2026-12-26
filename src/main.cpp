#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <string>
#include <vector>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

namespace {
constexpr wchar_t kClassName[] = L"GlassDeskNativeWindow";
constexpr int kWindowWidth = 560;
constexpr int kWindowHeight = 104;
constexpr int kButtonWidth = 76;
constexpr int kButtonGap = 8;

struct AppItem {
    const wchar_t* label;
    const wchar_t* command;
};

const AppItem kApps[] = {
    { L"Files", L"explorer.exe" },
    { L"Browser", L"https://www.google.com" },
    { L"Settings", L"ms-settings:" },
    { L"Notepad", L"notepad.exe" },
    { L"Calculator", L"calc.exe" }
};

int g_hovered = -1;
HFONT g_font = nullptr;

void ApplyWindowEffects(HWND hwnd) {
    // Use the Windows 11 system backdrop when available. Older versions
    // simply keep the same native dock with a solid dark surface.
    const int backdrop = 2; // DWMSBT_MAINWINDOW
    DwmSetWindowAttribute(hwnd, 38, &backdrop, sizeof(backdrop)); // DWMWA_SYSTEMBACKDROP_TYPE

    const int corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner)); // DWMWA_WINDOW_CORNER_PREFERENCE

    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)); // DWMWA_USE_IMMERSIVE_DARK_MODE
}

void LaunchItem(int index) {
    if (index < 0 || index >= static_cast<int>(std::size(kApps))) return;
    ShellExecuteW(nullptr, L"open", kApps[index].command, nullptr, nullptr, SW_SHOWNORMAL);
}

void DrawDock(HWND hwnd, HDC hdc) {
    RECT client{};
    GetClientRect(hwnd, &client);

    HBRUSH background = CreateSolidBrush(RGB(35, 37, 42));
    FillRect(hdc, &client, background);
    DeleteObject(background);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(248, 248, 250));
    HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_font));

    const int totalWidth = static_cast<int>(std::size(kApps)) * kButtonWidth
                         + (static_cast<int>(std::size(kApps)) - 1) * kButtonGap;
    const int startX = (client.right - totalWidth) / 2;

    for (int i = 0; i < static_cast<int>(std::size(kApps)); ++i) {
        RECT button{
            startX + i * (kButtonWidth + kButtonGap),
            12,
            startX + i * (kButtonWidth + kButtonGap) + kButtonWidth,
            88
        };

        if (i == g_hovered) {
            HBRUSH hover = CreateSolidBrush(RGB(78, 81, 90));
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(112, 116, 128));
            HGDIOBJ oldBrush = SelectObject(hdc, hover);
            HGDIOBJ oldPen = SelectObject(hdc, pen);
            RoundRect(hdc, button.left, button.top, button.right, button.bottom, 18, 18);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(hover);
            DeleteObject(pen);
        }

        RECT glyph = button;
        glyph.top += 5;
        glyph.bottom = glyph.top + 42;
        SetTextColor(hdc, RGB(238, 240, 245));
        DrawTextW(hdc, L"●", -1, &glyph, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        RECT label = button;
        label.top += 49;
        label.bottom -= 3;
        SetTextColor(hdc, RGB(235, 235, 240));
        DrawTextW(hdc, kApps[i].label, -1, &label, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(hdc, oldFont);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        ApplyWindowEffects(hwnd);
        g_font = CreateFontW(15, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        DrawDock(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&track);
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        RECT client{};
        GetClientRect(hwnd, &client);
        const int totalWidth = static_cast<int>(std::size(kApps)) * kButtonWidth
                             + (static_cast<int>(std::size(kApps)) - 1) * kButtonGap;
        const int startX = (client.right - totalWidth) / 2;
        int hit = -1;
        if (y >= 12 && y <= 88) {
            for (int i = 0; i < static_cast<int>(std::size(kApps)); ++i) {
                const int left = startX + i * (kButtonWidth + kButtonGap);
                if (x >= left && x < left + kButtonWidth) { hit = i; break; }
            }
        }
        if (hit != g_hovered) {
            g_hovered = hit;
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        g_hovered = -1;
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;

    case WM_LBUTTONUP:
        LaunchItem(g_hovered);
        return 0;

    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcW(hwnd, message, wParam, lParam);
        return hit == HTCLIENT ? HTCAPTION : hit; // drag the dock window by its surface
    }

    case WM_DESTROY:
        if (g_font) DeleteObject(g_font);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    const wchar_t* className = kClassName;
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = className;

    if (!RegisterClassExW(&wc)) return 1;

    const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    const int x = (screenWidth - kWindowWidth) / 2;
    const int y = screenHeight - kWindowHeight - 48;

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        className,
        L"GlassDesk",
        WS_POPUP,
        x, y, kWindowWidth, kWindowHeight,
        nullptr, nullptr, instance, nullptr
    );

    if (!hwnd) return 2;
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
