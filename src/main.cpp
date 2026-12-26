#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <string>
#include <array>
#include <cwchar>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

namespace {
enum class Surface { MenuBar, Dock, Widgets, ControlCenter, Spotlight, Launchpad };
struct WindowState { Surface surface; int hovered = -1; };

constexpr wchar_t kWindowClass[] = L"VisualVerseShellSurface";
constexpr COLORREF kInk = RGB(37, 43, 54);
constexpr COLORREF kMuted = RGB(105, 112, 126);
constexpr COLORREF kBorder = RGB(222, 228, 237);
constexpr BYTE kSurfaceAlpha = 246;

struct AppItem { const wchar_t* name; const wchar_t* command; const wchar_t* glyph; };
constexpr std::array<AppItem, 6> kApps{{
    {L"Finder", L"explorer.exe", L"F"},
    {L"Browser", L"https://www.google.com", L"◎"},
    {L"Settings", L"ms-settings:", L"⚙"},
    {L"Notes", L"notepad.exe", L"N"},
    {L"Calculator", L"calc.exe", L"÷"},
    {L"Launchpad", L"@launchpad", L"▦"}
}};

HWND g_menuBar = nullptr, g_dock = nullptr, g_widgets = nullptr;
HWND g_control = nullptr, g_spotlight = nullptr, g_launchpad = nullptr;
HWND g_searchEdit = nullptr;
HFONT g_font = nullptr, g_smallFont = nullptr, g_titleFont = nullptr;
WindowState g_menuState{Surface::MenuBar}, g_dockState{Surface::Dock};
WindowState g_widgetState{Surface::Widgets}, g_controlState{Surface::ControlCenter};
WindowState g_spotlightState{Surface::Spotlight}, g_launchpadState{Surface::Launchpad};

void Text(HDC dc, const wchar_t* value, RECT rect, UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE,
          COLORREF color = kInk, HFONT font = nullptr) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HGDIOBJ old = SelectObject(dc, font ? font : g_font);
    DrawTextW(dc, value, -1, &rect, flags);
    SelectObject(dc, old);
}

void Rounded(HDC dc, RECT r, COLORREF fill, COLORREF outline, int radius = 20) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, outline);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void OpenTarget(const wchar_t* command) {
    if (!command || !*command) return;
    ShellExecuteW(nullptr, L"open", command, nullptr, nullptr, SW_SHOWNORMAL);
}

void OpenApp(int index) {
    if (index < 0 || index >= static_cast<int>(kApps.size())) return;
    if (index == 5) {
        if (g_launchpad && IsWindowVisible(g_launchpad)) ShowWindow(g_launchpad, SW_HIDE);
        else if (g_launchpad) ShowWindow(g_launchpad, SW_SHOWNOACTIVATE);
        return;
    }
    OpenTarget(kApps[static_cast<size_t>(index)].command);
}

void HidePanels() {
    if (g_control) ShowWindow(g_control, SW_HIDE);
    if (g_spotlight) ShowWindow(g_spotlight, SW_HIDE);
    if (g_launchpad) ShowWindow(g_launchpad, SW_HIDE);
}

void TogglePanel(HWND panel) {
    if (!panel) return;
    const bool show = !IsWindowVisible(panel);
    HidePanels();
    if (show) {
        ShowWindow(panel, SW_SHOWNOACTIVATE);
        SetForegroundWindow(panel);
        if (panel == g_spotlight && g_searchEdit) SetFocus(g_searchEdit);
    }
}

void SearchFor(const std::wstring& query) {
    if (query.empty()) return;
    for (size_t i = 0; i < kApps.size(); ++i) {
        if (query == kApps[i].name) { OpenApp(static_cast<int>(i)); HidePanels(); return; }
    }
    std::wstring url = L"https://www.google.com/search?q=";
    for (wchar_t c : query) url += (c == L' ') ? L'+' : c;
    OpenTarget(url.c_str());
    HidePanels();
}

std::wstring ReadSearchText() {
    if (!g_searchEdit) return {};
    const int len = GetWindowTextLengthW(g_searchEdit);
    std::wstring value(static_cast<size_t>(len) + 1, L'\0');
    if (len > 0) GetWindowTextW(g_searchEdit, value.data(), len + 1);
    value.resize(static_cast<size_t>(len));
    return value;
}

void DrawMenuBar(HDC dc, RECT client) {
    Rounded(dc, RECT{0, 0, client.right, client.bottom}, RGB(250, 252, 255), kBorder, 0);
    Text(dc, L"◈  VisualVerse", RECT{22, 0, 150, client.bottom}, DT_LEFT | DT_VCENTER, kInk, g_titleFont);
    Text(dc, L"File", RECT{160, 0, 205, client.bottom}, DT_CENTER | DT_VCENTER, kMuted);
    Text(dc, L"Edit", RECT{207, 0, 253, client.bottom}, DT_CENTER | DT_VCENTER, kMuted);
    Text(dc, L"View", RECT{255, 0, 310, client.bottom}, DT_CENTER | DT_VCENTER, kMuted);
    Text(dc, L"Window", RECT{312, 0, 385, client.bottom}, DT_CENTER | DT_VCENTER, kMuted);

    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t clock[80]{};
    swprintf_s(clock, L"%02u:%02u   %02u/%02u/%04u", st.wHour, st.wMinute, st.wDay, st.wMonth, st.wYear);
    Text(dc, L"⌕  Search", RECT{client.right - 270, 0, client.right - 178, client.bottom}, DT_CENTER | DT_VCENTER, kMuted);
    Text(dc, L"◉  Control Center", RECT{client.right - 175, 0, client.right - 70, client.bottom}, DT_CENTER | DT_VCENTER, kInk);
    Text(dc, clock, RECT{client.right - 68, 0, client.right - 12, client.bottom}, DT_RIGHT | DT_VCENTER, kMuted, g_smallFont);
}

void DrawDock(HDC dc, RECT client, int hovered) {
    Rounded(dc, RECT{1, 1, client.right - 1, client.bottom - 1}, RGB(250, 252, 255), RGB(218, 225, 236), 28);
    const int cell = 88, gap = 5;
    const int total = static_cast<int>(kApps.size()) * cell + (static_cast<int>(kApps.size()) - 1) * gap;
    const int start = (client.right - total) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int left = start + i * (cell + gap);
        if (hovered == i) Rounded(dc, RECT{left + 5, 8, left + cell - 5, client.bottom - 8}, RGB(237, 242, 250), RGB(226, 232, 242), 18);
        RECT glyph{left, 12, left + cell, 66};
        Text(dc, kApps[static_cast<size_t>(i)].glyph, glyph, DT_CENTER | DT_VCENTER | DT_SINGLELINE, RGB(40, 49, 65), g_titleFont);
        RECT label{left, 67, left + cell, 100};
        Text(dc, kApps[static_cast<size_t>(i)].name, label, DT_CENTER | DT_VCENTER | DT_SINGLELINE, kMuted, g_smallFont);
    }
}

void DrawWidgets(HDC dc, RECT client) {
    Rounded(dc, RECT{0, 0, client.right, client.bottom}, RGB(250, 252, 255), kBorder, 22);
    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t timeText[24]{}, dateText[64]{};
    swprintf_s(timeText, L"%02u:%02u", st.wHour, st.wMinute);
    const wchar_t* day = st.wDayOfWeek == 0 ? L"Sunday" : st.wDayOfWeek == 1 ? L"Monday" :
        st.wDayOfWeek == 2 ? L"Tuesday" : st.wDayOfWeek == 3 ? L"Wednesday" :
        st.wDayOfWeek == 4 ? L"Thursday" : st.wDayOfWeek == 5 ? L"Friday" : L"Saturday";
    swprintf_s(dateText, L"%04u-%02u-%02u  •  %s", st.wYear, st.wMonth, st.wDay, day);
    Text(dc, L"DESKTOP  /  TODAY", RECT{18, 12, client.right - 16, 32}, DT_LEFT | DT_VCENTER, kMuted, g_smallFont);
    Text(dc, timeText, RECT{18, 30, client.right - 16, 82}, DT_LEFT | DT_VCENTER, kInk, g_titleFont);
    Text(dc, dateText, RECT{18, 84, client.right - 16, 108}, DT_LEFT | DT_VCENTER, kMuted, g_smallFont);
    Text(dc, L"Open weather  ↗", RECT{18, 112, client.right - 16, 136}, DT_LEFT | DT_VCENTER, RGB(64, 112, 180), g_smallFont);
}

void DrawControlCenter(HDC dc, RECT client, int hovered) {
    Rounded(dc, RECT{0, 0, client.right, client.bottom}, RGB(250, 252, 255), kBorder, 24);
    Text(dc, L"Control Center", RECT{22, 16, client.right - 20, 52}, DT_LEFT | DT_VCENTER, kInk, g_titleFont);
    const wchar_t* labels[] = {L"Wi-Fi and Network", L"Bluetooth", L"Display and Brightness", L"Sound", L"Personalization", L"Battery and Power"};
    const wchar_t* hints[] = {L"Manage connections", L"Wireless devices", L"Screen settings", L"Output and volume", L"Wallpaper and colors", L"Power options"};
    for (int i = 0; i < 6; ++i) {
        const int y = 66 + i * 52;
        RECT row{14, y, client.right - 14, y + 44};
        if (hovered == i) Rounded(dc, row, RGB(237, 242, 250), RGB(237, 242, 250), 12);
        Text(dc, labels[i], RECT{28, y + 2, client.right - 24, y + 24}, DT_LEFT | DT_VCENTER, kInk, g_font);
        Text(dc, hints[i], RECT{28, y + 23, client.right - 24, y + 40}, DT_LEFT | DT_VCENTER, kMuted, g_smallFont);
    }
}

void DrawSpotlight(HDC dc, RECT client) {
    Rounded(dc, RECT{0, 0, client.right, client.bottom}, RGB(250, 252, 255), kBorder, 24);
    Text(dc, L"⌕", RECT{24, 15, 58, 65}, DT_CENTER | DT_VCENTER, RGB(95, 110, 130), g_titleFont);
    Text(dc, L"Search apps, files and the web", RECT{70, 15, client.right - 20, 65}, DT_LEFT | DT_VCENTER, kMuted);
    Text(dc, L"Type a query and press Search", RECT{24, 78, client.right - 20, 104}, DT_LEFT | DT_VCENTER, kMuted, g_smallFont);
}

void DrawLaunchpad(HDC dc, RECT client, int hovered) {
    Rounded(dc, RECT{0, 0, client.right, client.bottom}, RGB(249, 251, 254), RGB(218, 225, 236), 28);
    Text(dc, L"Applications", RECT{28, 18, client.right - 28, 58}, DT_LEFT | DT_VCENTER, kInk, g_titleFont);
    const int cols = 3, cellW = 170, cellH = 118, gapX = 18, gapY = 12;
    const int startX = (client.right - (cols * cellW + (cols - 1) * gapX)) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int col = i % cols, row = i / cols;
        const int x = startX + col * (cellW + gapX), y = 72 + row * (cellH + gapY);
        RECT tile{x, y, x + cellW, y + cellH};
        if (hovered == i) Rounded(dc, tile, RGB(235, 241, 250), RGB(221, 229, 241), 18);
        Text(dc, kApps[static_cast<size_t>(i)].glyph, RECT{x, y + 8, x + cellW, y + 69}, DT_CENTER | DT_VCENTER, RGB(46, 58, 76), g_titleFont);
        Text(dc, kApps[static_cast<size_t>(i)].name, RECT{x, y + 70, x + cellW, y + 104}, DT_CENTER | DT_VCENTER, kInk);
    }
}

int HitDock(RECT client, int x, int y) {
    const int cell = 88, gap = 5;
    const int total = static_cast<int>(kApps.size()) * cell + (static_cast<int>(kApps.size()) - 1) * gap;
    const int start = (client.right - total) / 2;
    if (y < 5 || y > 104) return -1;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int left = start + i * (cell + gap);
        if (x >= left && x < left + cell) return i;
    }
    return -1;
}
int HitControl(RECT, int x, int y) {
    if (x < 12 || x > 340 || y < 66 || y >= 66 + 6 * 52) return -1;
    return (y - 66) / 52;
}
int HitLaunchpad(RECT client, int x, int y) {
    const int cols = 3, cellW = 170, cellH = 118, gapX = 18, gapY = 12;
    const int startX = (client.right - (cols * cellW + (cols - 1) * gapX)) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int col = i % cols, row = i / cols;
        RECT r{startX + col * (cellW + gapX), 72 + row * (cellH + gapY),
               startX + col * (cellW + gapX) + cellW, 72 + row * (cellH + gapY) + cellH};
        if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) return i;
    }
    return -1;
}

LRESULT CALLBACK SurfaceProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<WindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        state = static_cast<WindowState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
    case WM_CREATE:
        if (state->surface == Surface::Widgets) SetTimer(hwnd, 1, 1000, nullptr);
        if (state->surface == Surface::MenuBar) SetTimer(hwnd, 2, 1000, nullptr);
        return 0;
    case WM_TIMER: InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(hwnd, &ps);
        RECT client{}; GetClientRect(hwnd, &client);
        switch (state->surface) {
        case Surface::MenuBar: DrawMenuBar(dc, client); break;
        case Surface::Dock: DrawDock(dc, client, state->hovered); break;
        case Surface::Widgets: DrawWidgets(dc, client); break;
        case Surface::ControlCenter: DrawControlCenter(dc, client, state->hovered); break;
        case Surface::Spotlight: DrawSpotlight(dc, client); break;
        case Surface::Launchpad: DrawLaunchpad(dc, client, state->hovered); break;
        }
        EndPaint(hwnd, &ps); return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
        RECT client{}; GetClientRect(hwnd, &client);
        const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int hit = -1;
        if (state->surface == Surface::Dock) hit = HitDock(client, x, y);
        else if (state->surface == Surface::ControlCenter) hit = HitControl(client, x, y);
        else if (state->surface == Surface::Launchpad) hit = HitLaunchpad(client, x, y);
        if (hit != state->hovered) { state->hovered = hit; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE: state->hovered = -1; InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_LBUTTONUP: {
        const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        RECT client{}; GetClientRect(hwnd, &client);
        if (state->surface == Surface::Dock) OpenApp(HitDock(client, x, y));
        else if (state->surface == Surface::MenuBar) {
            if (x > client.right - 275 && x < client.right - 175) TogglePanel(g_spotlight);
            else if (x >= client.right - 180 && x < client.right - 65) TogglePanel(g_control);
            else if (x < 150) TogglePanel(g_launchpad);
        } else if (state->surface == Surface::Widgets) {
            if (y > 108) OpenTarget(L"https://open-meteo.com/");
        } else if (state->surface == Surface::ControlCenter) {
            const int item = HitControl(client, x, y);
            const wchar_t* targets[] = {L"ms-settings:network", L"ms-settings:bluetooth", L"ms-settings:display",
                L"ms-settings:sound", L"ms-settings:personalization", L"ms-settings:powersleep"};
            if (item >= 0 && item < 6) OpenTarget(targets[item]);
        } else if (state->surface == Surface::Spotlight) {
            if (x > client.right - 125) SearchFor(ReadSearchText());
        } else if (state->surface == Surface::Launchpad) {
            OpenApp(HitLaunchpad(client, x, y));
            if (g_launchpad) ShowWindow(g_launchpad, SW_HIDE);
        }
        return 0;
    }
    case WM_DESTROY:
        if (state->surface == Surface::Widgets || state->surface == Surface::MenuBar)
            KillTimer(hwnd, state->surface == Surface::Widgets ? 1 : 2);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND CreateSurface(HINSTANCE instance, WindowState* state, int x, int y, int width, int height,
                   bool visible = true) {
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED;
    HWND hwnd = CreateWindowExW(ex, kWindowClass, L"VisualVerse", WS_POPUP,
        x, y, width, height, nullptr, nullptr, instance, state);
    if (!hwnd) return nullptr;
    SetLayeredWindowAttributes(hwnd, 0, kSurfaceAlpha, LWA_ALPHA);
    HRGN region = CreateRoundRectRgn(0, 0, width + 1, height + 1, 24, 24);
    if (!SetWindowRgn(hwnd, region, TRUE)) DeleteObject(region);
    if (visible) { ShowWindow(hwnd, SW_SHOWNOACTIVATE); UpdateWindow(hwnd); }
    return hwnd;
}

void CreateFonts() {
    g_font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_smallFont = CreateFontW(12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_titleFont = CreateFontW(22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    CreateFonts();

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = SurfaceProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kWindowClass;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    if (!RegisterClassExW(&wc)) return 1;

    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    g_menuBar = CreateSurface(instance, &g_menuState, 0, 8, sw, 48);
    g_dock = CreateSurface(instance, &g_dockState, (sw - 610) / 2, sh - 132, 610, 116);
    g_widgets = CreateSurface(instance, &g_widgetState, sw - 270, 78, 248, 154);
    g_control = CreateSurface(instance, &g_controlState, sw - 370, 62, 350, 392, false);
    g_spotlight = CreateSurface(instance, &g_spotlightState, (sw - 620) / 2, 105, 620, 124, false);
    g_launchpad = CreateSurface(instance, &g_launchpadState, (sw - 590) / 2, (sh - 360) / 2, 590, 360, false);
    if (!g_menuBar || !g_dock || !g_widgets || !g_control || !g_spotlight || !g_launchpad) return 2;

    g_searchEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        72, 22, 390, 34, g_spotlight, reinterpret_cast<HMENU>(101), instance, nullptr);
    CreateWindowExW(0, L"BUTTON", L"Search", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        480, 22, 110, 34, g_spotlight, reinterpret_cast<HMENU>(102), instance, nullptr);
    ShowWindow(g_spotlight, SW_HIDE);

    // Global emergency quit shortcut; the app does not replace Windows Explorer.
    RegisterHotKey(nullptr, 1, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'Q');

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_HOTKEY && msg.wParam == 1) { PostQuitMessage(0); continue; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { HidePanels(); continue; }
        if (msg.message == WM_COMMAND && LOWORD(msg.wParam) == 102) { SearchFor(ReadSearchText()); continue; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnregisterHotKey(nullptr, 1);
    if (g_font) DeleteObject(g_font);
    if (g_smallFont) DeleteObject(g_smallFont);
    if (g_titleFont) DeleteObject(g_titleFont);
    return static_cast<int>(msg.wParam);
}
