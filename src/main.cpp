#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <filesystem>
#include <string>
#include <vector>
#include <array>
#include <algorithm>
#include <cwchar>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")

namespace fs = std::filesystem;

namespace {
enum class Surface { MenuBar, Dock, Widget, ControlCenter, Spotlight, Launchpad, Mission, Notifications };
struct SurfaceState { Surface type; int hover = -1; };

constexpr wchar_t kSurfaceClass[] = L"VisualVerseSurfaceV03";
constexpr wchar_t kFinderClass[] = L"VisualVerseFinderV03";
constexpr COLORREF kInk = RGB(36, 43, 56);
constexpr COLORREF kMuted = RGB(103, 112, 128);
constexpr COLORREF kLine = RGB(222, 228, 237);
constexpr COLORREF kPanel = RGB(249, 251, 254);
constexpr BYTE kAlpha = 248;

enum : int {
    ID_SEARCH_EDIT = 701, ID_SEARCH_BUTTON = 702,
    ID_MISSION_LIST = 801, ID_NOTIFICATION_BUTTON = 901,
    ID_FINDER_BACK = 201, ID_FINDER_HOME = 202, ID_FINDER_DOCS = 203,
    ID_FINDER_DOWNLOADS = 204, ID_FINDER_PATH = 205, ID_FINDER_GO = 206,
    ID_FINDER_LIST = 207
};

struct AppItem {
    const wchar_t* name;
    const wchar_t* command;
    const wchar_t* mark;
    COLORREF color;
};
constexpr std::array<AppItem, 8> kApps{{
    {L"Finder", L"@finder", L"F", RGB(63, 135, 214)},
    {L"Browser", L"https://www.google.com", L"W", RGB(231, 119, 65)},
    {L"Mail", L"mailto:", L"@", RGB(70, 145, 220)},
    {L"Settings", L"ms-settings:", L"S", RGB(112, 123, 143)},
    {L"Notes", L"notepad.exe", L"N", RGB(226, 190, 72)},
    {L"Calculator", L"calc.exe", L"C", RGB(70, 157, 126)},
    {L"Photos", L"ms-photos:", L"P", RGB(180, 111, 190)},
    {L"Launchpad", L"@launchpad", L"A", RGB(93, 126, 193)}
}};

HWND g_menu = nullptr, g_dock = nullptr, g_widget = nullptr;
HWND g_control = nullptr, g_spotlight = nullptr, g_launchpad = nullptr;
HWND g_mission = nullptr, g_notifications = nullptr;
HWND g_searchEdit = nullptr, g_missionList = nullptr, g_notificationButton = nullptr;
HWND g_finder = nullptr, g_finderList = nullptr, g_finderPathEdit = nullptr;
HFONT g_font = nullptr, g_smallFont = nullptr, g_titleFont = nullptr, g_iconFont = nullptr;

SurfaceState sMenu{Surface::MenuBar}, sDock{Surface::Dock}, sWidget{Surface::Widget};
SurfaceState sControl{Surface::ControlCenter}, sSpotlight{Surface::Spotlight};
SurfaceState sLaunchpad{Surface::Launchpad}, sMission{Surface::Mission}, sNotifications{Surface::Notifications};

fs::path g_finderPath;
std::vector<fs::directory_entry> g_finderEntries;
std::vector<HWND> g_missionWindows;

std::wstring UserProfile() {
    wchar_t value[MAX_PATH]{};
    DWORD len = GetEnvironmentVariableW(L"USERPROFILE", value, MAX_PATH);
    return len > 0 && len < MAX_PATH ? std::wstring(value) : L"C:\\";
}
fs::path ProfilePath(const wchar_t* child) { return fs::path(UserProfile()) / child; }

void DrawTextLine(HDC dc, const wchar_t* value, RECT rect,
                  COLORREF color = kInk, HFONT font = nullptr,
                  UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HGDIOBJ old = SelectObject(dc, font ? font : g_font);
    DrawTextW(dc, value, -1, &rect, flags);
    SelectObject(dc, old);
}

void FillRounded(HDC dc, RECT rect, COLORREF fill, COLORREF border, int radius = 18) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void DrawAppMark(HDC dc, int cx, int cy, int size, int index) {
    const auto& app = kApps[static_cast<size_t>(index)];
    RECT r{cx - size / 2, cy - size / 2, cx + size / 2, cy + size / 2};
    FillRounded(dc, r, app.color, app.color, size / 3);
    RECT mark{r.left, r.top, r.right, r.bottom};
    DrawTextLine(dc, app.mark, mark, RGB(255, 255, 255), g_iconFont, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void OpenTarget(const wchar_t* target) {
    if (target && *target) ShellExecuteW(nullptr, L"open", target, nullptr, nullptr, SW_SHOWNORMAL);
}

void RefreshWindowList();

void HidePopovers() {
    HWND panels[] = {g_control, g_spotlight, g_launchpad, g_mission, g_notifications};
    for (HWND panel : panels) if (panel) ShowWindow(panel, SW_HIDE);
}

void ShowPanel(HWND panel) {
    if (!panel) return;
    const bool shouldShow = !IsWindowVisible(panel);
    HidePopovers();
    if (shouldShow) {
        ShowWindow(panel, SW_SHOWNOACTIVATE);
        SetForegroundWindow(panel);
        if (panel == g_spotlight && g_searchEdit) SetFocus(g_searchEdit);
        if (panel == g_mission) RefreshWindowList();
    }
}

void OpenFinder();
void RefreshWindowList();

void OpenApp(int index) {
    if (index < 0 || index >= static_cast<int>(kApps.size())) return;
    const wchar_t* command = kApps[static_cast<size_t>(index)].command;
    if (index == 0) { OpenFinder(); return; }
    if (index == 7) { ShowPanel(g_launchpad); return; }
    OpenTarget(command);
}

void SearchQuery(const std::wstring& query) {
    if (query.empty()) return;
    for (size_t i = 0; i < kApps.size(); ++i) {
        if (CompareStringOrdinal(query.c_str(), -1, kApps[i].name, -1, TRUE) == CSTR_EQUAL) {
            OpenApp(static_cast<int>(i));
            HidePopovers();
            return;
        }
    }
    std::error_code ec;
    if (fs::exists(fs::path(query), ec)) {
        OpenTarget(fs::path(query).c_str());
        HidePopovers();
        return;
    }
    std::wstring url = L"https://www.google.com/search?q=";
    for (wchar_t ch : query) url += ch == L' ' ? L'+' : ch;
    OpenTarget(url.c_str());
    HidePopovers();
}

std::wstring SearchText() {
    if (!g_searchEdit) return {};
    const int length = GetWindowTextLengthW(g_searchEdit);
    std::wstring value(static_cast<size_t>(length) + 1, L'\0');
    if (length > 0) GetWindowTextW(g_searchEdit, value.data(), length + 1);
    value.resize(static_cast<size_t>(length));
    return value;
}

void DrawMenuBar(HDC dc, RECT rc) {
    FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, RGB(250, 252, 255), kLine, 0);
    DrawTextLine(dc, L"VisualVerse", RECT{18, 0, 142, rc.bottom}, kInk, g_titleFont);
    DrawTextLine(dc, L"File", RECT{150, 0, 194, rc.bottom}, kMuted);
    DrawTextLine(dc, L"Edit", RECT{198, 0, 242, rc.bottom}, kMuted);
    DrawTextLine(dc, L"View", RECT{246, 0, 295, rc.bottom}, kMuted);
    DrawTextLine(dc, L"Window", RECT{300, 0, 373, rc.bottom}, kMuted);
    DrawTextLine(dc, L"Help", RECT{378, 0, 420, rc.bottom}, kMuted);

    SYSTEMTIME now{}; GetLocalTime(&now);
    wchar_t clock[48]{};
    swprintf_s(clock, L"%02u:%02u  %02u/%02u/%04u", now.wHour, now.wMinute, now.wDay, now.wMonth, now.wYear);
    DrawTextLine(dc, L"Search", RECT{rc.right - 355, 0, rc.right - 286, rc.bottom}, RGB(72, 93, 125), g_smallFont, DT_CENTER | DT_VCENTER);
    DrawTextLine(dc, L"Control", RECT{rc.right - 278, 0, rc.right - 204, rc.bottom}, kInk, g_smallFont, DT_CENTER | DT_VCENTER);
    DrawTextLine(dc, L"Notifications", RECT{rc.right - 197, 0, rc.right - 96, rc.bottom}, kInk, g_smallFont, DT_CENTER | DT_VCENTER);
    DrawTextLine(dc, clock, RECT{rc.right - 92, 0, rc.right - 10, rc.bottom}, kMuted, g_smallFont, DT_RIGHT | DT_VCENTER);
}

void DrawDock(HDC dc, RECT rc, int hover) {
    FillRounded(dc, RECT{1, 1, rc.right - 1, rc.bottom - 1}, RGB(250, 252, 255), RGB(220, 227, 237), 27);
    const int cell = 82, gap = 7;
    const int total = static_cast<int>(kApps.size()) * cell + (static_cast<int>(kApps.size()) - 1) * gap;
    const int start = (rc.right - total) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int left = start + i * (cell + gap);
        if (hover == i) FillRounded(dc, RECT{left + 3, 7, left + cell - 3, rc.bottom - 7}, RGB(237, 242, 250), RGB(228, 234, 244), 17);
        DrawAppMark(dc, left + cell / 2, 40, hover == i ? 43 : 38, i);
        DrawTextLine(dc, kApps[static_cast<size_t>(i)].name, RECT{left, 68, left + cell, 100},
                     kMuted, g_smallFont, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

void DrawWidget(HDC dc, RECT rc) {
    FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, RGB(250, 252, 255), kLine, 22);
    SYSTEMTIME now{}; GetLocalTime(&now);
    SYSTEM_POWER_STATUS power{};
    const bool hasPower = GetSystemPowerStatus(&power) != FALSE;
    wchar_t time[24]{}, date[64]{}, battery[40]{};
    swprintf_s(time, L"%02u:%02u", now.wHour, now.wMinute);
    swprintf_s(date, L"%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
    if (hasPower && power.BatteryLifePercent != 255)
        swprintf_s(battery, L"Battery  %u%%", power.BatteryLifePercent);
    else
        wcscpy_s(battery, L"Power status unavailable");
    DrawTextLine(dc, L"DESKTOP  /  TODAY", RECT{18, 12, rc.right - 14, 32}, kMuted, g_smallFont);
    DrawTextLine(dc, time, RECT{18, 32, rc.right - 14, 88}, kInk, g_titleFont);
    DrawTextLine(dc, date, RECT{18, 90, rc.right - 14, 113}, kMuted, g_smallFont);
    DrawTextLine(dc, battery, RECT{18, 117, rc.right - 14, 141}, RGB(75, 110, 155), g_smallFont);
    DrawTextLine(dc, L"Calendar and weather", RECT{18, 145, rc.right - 14, 166}, kMuted, g_smallFont);
}

void DrawControlCenter(HDC dc, RECT rc, int hover) {
    FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, RGB(249, 251, 254), kLine, 24);
    DrawTextLine(dc, L"Control Center", RECT{20, 12, rc.right - 16, 48}, kInk, g_titleFont);
    const wchar_t* titles[] = {L"Wi-Fi / Network", L"Bluetooth", L"Display", L"Sound", L"Personalization", L"Power"};
    const wchar_t* subtitles[] = {L"Connection settings", L"Wireless devices", L"Brightness and scale", L"Volume and output", L"Wallpaper and colors", L"Battery options"};
    for (int i = 0; i < 6; ++i) {
        const int col = i % 2, row = i / 2;
        const int x = 14 + col * 160, y = 58 + row * 100;
        RECT tile{x, y, x + 150, y + 88};
        if (hover == i) FillRounded(dc, tile, RGB(235, 241, 250), RGB(218, 227, 240), 15);
        else FillRounded(dc, tile, RGB(244, 247, 251), RGB(232, 236, 243), 15);
        DrawTextLine(dc, titles[i], RECT{x + 12, y + 12, x + 140, y + 42}, kInk, g_font);
        DrawTextLine(dc, subtitles[i], RECT{x + 12, y + 45, x + 140, y + 72}, kMuted, g_smallFont);
    }
}

void DrawLaunchpad(HDC dc, RECT rc, int hover) {
    FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, RGB(249, 251, 254), kLine, 26);
    DrawTextLine(dc, L"Applications", RECT{26, 14, rc.right - 24, 50}, kInk, g_titleFont);
    const int cols = 4, cellW = 145, cellH = 142, gapX = 12, gapY = 8;
    const int total = cols * cellW + (cols - 1) * gapX;
    const int start = (rc.right - total) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int col = i % cols, row = i / cols;
        const int x = start + col * (cellW + gapX), y = 58 + row * (cellH + gapY);
        if (hover == i) FillRounded(dc, RECT{x, y, x + cellW, y + cellH}, RGB(235, 241, 250), RGB(220, 228, 240), 18);
        DrawAppMark(dc, x + cellW / 2, y + 54, 48, i);
        DrawTextLine(dc, kApps[static_cast<size_t>(i)].name, RECT{x, y + 91, x + cellW, y + 125}, kInk, g_font, DT_CENTER | DT_VCENTER);
    }
}

void DrawMission(HDC dc, RECT rc) {
    FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, RGB(249, 251, 254), kLine, 24);
    DrawTextLine(dc, L"Mission Control", RECT{22, 12, rc.right - 60, 52}, kInk, g_titleFont);
    DrawTextLine(dc, L"Choose an open window below to bring it to the front.", RECT{22, 49, rc.right - 20, 76}, kMuted, g_smallFont);
    DrawTextLine(dc, L"Open windows", RECT{22, 86, rc.right - 20, 112}, kMuted, g_font);
}

void DrawNotifications(HDC dc, RECT rc) {
    FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, RGB(249, 251, 254), kLine, 24);
    SYSTEMTIME now{}; GetLocalTime(&now);
    wchar_t date[64]{};
    swprintf_s(date, L"%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
    DrawTextLine(dc, L"Notification Center", RECT{20, 14, rc.right - 16, 48}, kInk, g_titleFont);
    DrawTextLine(dc, date, RECT{20, 54, rc.right - 16, 82}, kMuted, g_smallFont);
    FillRounded(dc, RECT{14, 92, rc.right - 14, 184}, RGB(241, 245, 250), RGB(231, 236, 244), 16);
    DrawTextLine(dc, L"You're all caught up", RECT{28, 110, rc.right - 26, 140}, kInk, g_font);
    DrawTextLine(dc, L"Windows notifications appear in Action Center.", RECT{28, 143, rc.right - 26, 166}, kMuted, g_smallFont);
}

int HitDock(RECT rc, int x, int y) {
    const int cell = 82, gap = 7;
    const int total = static_cast<int>(kApps.size()) * cell + (static_cast<int>(kApps.size()) - 1) * gap;
    const int start = (rc.right - total) / 2;
    if (y < 3 || y > 105) return -1;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int left = start + i * (cell + gap);
        if (x >= left && x < left + cell) return i;
    }
    return -1;
}
int HitLaunchpad(RECT rc, int x, int y) {
    const int cols = 4, cellW = 145, cellH = 142, gapX = 12, gapY = 8;
    const int start = (rc.right - (cols * cellW + (cols - 1) * gapX)) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int col = i % cols, row = i / cols;
        const int left = start + col * (cellW + gapX), top = 58 + row * (cellH + gapY);
        if (x >= left && x < left + cellW && y >= top && y < top + cellH) return i;
    }
    return -1;
}
int HitControlCenter(int x, int y) {
    if (x < 14 || x >= 334 || y < 58 || y >= 358) return -1;
    const int col = (x - 14) / 160, row = (y - 58) / 100;
    return (row * 2 + col < 6 && col < 2 && row < 3) ? row * 2 + col : -1;
}
void OpenControlItem(int index) {
    const wchar_t* pages[] = {
        L"ms-settings:network", L"ms-settings:bluetooth", L"ms-settings:display",
        L"ms-settings:sound", L"ms-settings:personalization", L"ms-settings:powersleep"
    };
    if (index >= 0 && index < 6) OpenTarget(pages[index]);
}

BOOL CALLBACK EnumTopWindows(HWND hwnd, LPARAM) {
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
    if (hwnd == g_menu || hwnd == g_dock || hwnd == g_widget || hwnd == g_control ||
        hwnd == g_spotlight || hwnd == g_launchpad || hwnd == g_mission ||
        hwnd == g_notifications || hwnd == g_finder) return TRUE;
    wchar_t title[300]{};
    if (GetWindowTextW(hwnd, title, 300) <= 0) return TRUE;
    g_missionWindows.push_back(hwnd);
    SendMessageW(g_missionList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(title));
    return TRUE;
}
void RefreshWindowList() {
    if (!g_missionList) return;
    g_missionWindows.clear();
    SendMessageW(g_missionList, LB_RESETCONTENT, 0, 0);
    EnumWindows(EnumTopWindows, 0);
    if (g_missionWindows.empty()) SendMessageW(g_missionList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"No other open windows"));
}

void AddFinderColumn(HWND list, int index, const wchar_t* title, int width) {
    LVCOLUMNW col{};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = const_cast<LPWSTR>(title);
    col.cx = width;
    col.iSubItem = index;
    ListView_InsertColumn(list, index, &col);
}
void PopulateFinder() {
    if (!g_finderList) return;
    ListView_DeleteAllItems(g_finderList);
    g_finderEntries.clear();
    std::error_code ec;
    if (!fs::exists(g_finderPath, ec) || !fs::is_directory(g_finderPath, ec)) {
        g_finderPath = ProfilePath(L"");
    }
    SetWindowTextW(g_finderPathEdit, g_finderPath.c_str());
    for (fs::directory_iterator it(g_finderPath, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        g_finderEntries.push_back(*it);
    }
    std::sort(g_finderEntries.begin(), g_finderEntries.end(), [](const auto& a, const auto& b) {
        std::error_code ea, eb;
        const bool ad = a.is_directory(ea), bd = b.is_directory(eb);
        if (ad != bd) return ad > bd;
        return CompareStringOrdinal(a.path().filename().c_str(), -1,
                                    b.path().filename().c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    for (int i = 0; i < static_cast<int>(g_finderEntries.size()); ++i) {
        const auto& entry = g_finderEntries[static_cast<size_t>(i)];
        std::wstring name = entry.path().filename().wstring();
        std::error_code typeError;
        const bool dir = entry.is_directory(typeError);
        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = i;
        item.pszText = name.data();
        item.lParam = static_cast<LPARAM>(i);
        const int row = ListView_InsertItem(g_finderList, &item);
        ListView_SetItemText(g_finderList, row, 1, const_cast<LPWSTR>(dir ? L"Folder" : L"File"));
    }
}
void NavigateFinder(const fs::path& path) {
    std::error_code ec;
    if (fs::exists(path, ec) && fs::is_directory(path, ec)) {
        g_finderPath = path;
        PopulateFinder();
    } else {
        MessageBoxW(g_finder, L"That folder could not be opened.", L"VisualVerse Finder", MB_OK | MB_ICONINFORMATION);
    }
}
void OpenFinderEntry(int index) {
    if (index < 0 || index >= static_cast<int>(g_finderEntries.size())) return;
    const auto path = g_finderEntries[static_cast<size_t>(index)].path();
    std::error_code ec;
    if (fs::is_directory(path, ec)) NavigateFinder(path);
    else OpenTarget(path.c_str());
}

LRESULT CALLBACK FinderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        CreateWindowExW(0, L"BUTTON", L"Back", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            12, 12, 68, 28, hwnd, reinterpret_cast<HMENU>(ID_FINDER_BACK), nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"Home", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            86, 12, 68, 28, hwnd, reinterpret_cast<HMENU>(ID_FINDER_HOME), nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"Documents", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            160, 12, 92, 28, hwnd, reinterpret_cast<HMENU>(ID_FINDER_DOCS), nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"Downloads", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            258, 12, 92, 28, hwnd, reinterpret_cast<HMENU>(ID_FINDER_DOWNLOADS), nullptr, nullptr);
        g_finderPathEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            360, 12, 500, 28, hwnd, reinterpret_cast<HMENU>(ID_FINDER_PATH), nullptr, nullptr);
        CreateWindowExW(0, L"BUTTON", L"Go", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            868, 12, 58, 28, hwnd, reinterpret_cast<HMENU>(ID_FINDER_GO), nullptr, nullptr);
        g_finderList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
            12, 52, 914, 560, hwnd, reinterpret_cast<HMENU>(ID_FINDER_LIST), nullptr, nullptr);
        ListView_SetExtendedListViewStyle(g_finderList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        AddFinderColumn(g_finderList, 0, L"Name", 610);
        AddFinderColumn(g_finderList, 1, L"Kind", 170);
        PopulateFinder();
        return 0;
    }
    case WM_SIZE:
        if (g_finderPathEdit && g_finderList) {
            const int width = LOWORD(lp), height = HIWORD(lp);
            MoveWindow(g_finderPathEdit, 360, 12, (std::max)(240, width - 432), 28, TRUE);
            MoveWindow(GetDlgItem(hwnd, ID_FINDER_GO), width - 64, 12, 52, 28, TRUE);
            MoveWindow(g_finderList, 12, 52, width - 24, height - 64, TRUE);
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_FINDER_BACK: NavigateFinder(g_finderPath.parent_path()); return 0;
        case ID_FINDER_HOME: NavigateFinder(ProfilePath(L"")); return 0;
        case ID_FINDER_DOCS: NavigateFinder(ProfilePath(L"Documents")); return 0;
        case ID_FINDER_DOWNLOADS: NavigateFinder(ProfilePath(L"Downloads")); return 0;
        case ID_FINDER_GO: {
            wchar_t value[32768]{};
            GetWindowTextW(g_finderPathEdit, value, 32768);
            NavigateFinder(fs::path(value));
            return 0;
        }
        }
        return 0;
    case WM_NOTIFY:
        if (reinterpret_cast<NMHDR*>(lp)->idFrom == ID_FINDER_LIST &&
            reinterpret_cast<NMHDR*>(lp)->code == NM_DBLCLK) {
            const int selected = ListView_GetNextItem(g_finderList, -1, LVNI_SELECTED);
            OpenFinderEntry(selected);
            return 0;
        }
        return 0;
    case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
    case WM_DESTROY:
        g_finder = nullptr; g_finderList = nullptr; g_finderPathEdit = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
void OpenFinder() {
    if (!g_finder) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = FinderProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = kFinderClass;
        RegisterClassExW(&wc);
        g_finderPath = ProfilePath(L"");
        g_finder = CreateWindowExW(WS_EX_APPWINDOW, kFinderClass, L"VisualVerse Finder",
            WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 940, 660,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    }
    if (g_finder) { ShowWindow(g_finder, SW_RESTORE); SetForegroundWindow(g_finder); }
}

LRESULT CALLBACK SurfaceProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<SurfaceState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        state = static_cast<SurfaceState*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
    case WM_CREATE:
        if (state->type == Surface::Widget || state->type == Surface::MenuBar) SetTimer(hwnd, 1, 1000, nullptr);
        if (state->type == Surface::Spotlight) {
            g_searchEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                24, 61, 430, 34, hwnd, reinterpret_cast<HMENU>(ID_SEARCH_EDIT), nullptr, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Search", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                468, 61, 112, 34, hwnd, reinterpret_cast<HMENU>(ID_SEARCH_BUTTON), nullptr, nullptr);
        }
        if (state->type == Surface::Mission) {
            g_missionList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                20, 118, 740, 330, hwnd, reinterpret_cast<HMENU>(ID_MISSION_LIST), nullptr, nullptr);
        }
        if (state->type == Surface::Notifications) {
            g_notificationButton = CreateWindowExW(0, L"BUTTON", L"Open Windows notification settings",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                18, 205, 304, 32, hwnd, reinterpret_cast<HMENU>(ID_NOTIFICATION_BUTTON), nullptr, nullptr);
        }
        return 0;
    case WM_TIMER: InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        switch (state->type) {
        case Surface::MenuBar: DrawMenuBar(dc, rc); break;
        case Surface::Dock: DrawDock(dc, rc, state->hover); break;
        case Surface::Widget: DrawWidget(dc, rc); break;
        case Surface::ControlCenter: DrawControlCenter(dc, rc, state->hover); break;
        case Surface::Launchpad: DrawLaunchpad(dc, rc, state->hover); break;
        case Surface::Mission: DrawMission(dc, rc); break;
        case Surface::Notifications: DrawNotifications(dc, rc); break;
        case Surface::Spotlight:
            FillRounded(dc, RECT{0, 0, rc.right, rc.bottom}, kPanel, kLine, 23);
            DrawTextLine(dc, L"Spotlight Search", RECT{24, 14, rc.right - 20, 48}, kInk, g_titleFont);
            DrawTextLine(dc, L"Search an app or file path, or search the web.", RECT{24, 99, rc.right - 20, 122}, kMuted, g_smallFont);
            break;
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&track);
        RECT rc{}; GetClientRect(hwnd, &rc);
        int hover = -1, x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        if (state->type == Surface::Dock) hover = HitDock(rc, x, y);
        else if (state->type == Surface::Launchpad) hover = HitLaunchpad(rc, x, y);
        else if (state->type == Surface::ControlCenter) hover = HitControlCenter(x, y);
        if (hover != state->hover) { state->hover = hover; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        state->hover = -1; InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_LBUTTONUP: {
        const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        RECT rc{}; GetClientRect(hwnd, &rc);
        if (x > rc.right - 34 && y < 38 && state->type != Surface::MenuBar && state->type != Surface::Dock && state->type != Surface::Widget) {
            ShowWindow(hwnd, SW_HIDE); return 0;
        }
        if (state->type == Surface::Dock) {
            OpenApp(HitDock(rc, x, y));
        } else if (state->type == Surface::MenuBar) {
            if (x < 145) ShowPanel(g_launchpad);
            else if (x < 210) OpenFinder();
            else if (x >= rc.right - 360 && x < rc.right - 282) ShowPanel(g_spotlight);
            else if (x >= rc.right - 282 && x < rc.right - 200) ShowPanel(g_control);
            else if (x >= rc.right - 200 && x < rc.right - 95) ShowPanel(g_notifications);
            else if (x >= 300 && x < 380) ShowPanel(g_mission);
        } else if (state->type == Surface::Widget) {
            if (y > 142) ShowPanel(g_notifications);
        } else if (state->type == Surface::ControlCenter) {
            OpenControlItem(HitControlCenter(x, y));
        } else if (state->type == Surface::Launchpad) {
            OpenApp(HitLaunchpad(rc, x, y));
        } else if (state->type == Surface::Mission) {
            if (g_missionList && x > 18 && y > 112) {
                const int selected = static_cast<int>(SendMessageW(g_missionList, LB_GETCURSEL, 0, 0));
                if (selected >= 0 && selected < static_cast<int>(g_missionWindows.size())) {
                    HWND target = g_missionWindows[static_cast<size_t>(selected)];
                    ShowWindow(target, SW_RESTORE);
                    SetForegroundWindow(target);
                    ShowWindow(g_mission, SW_HIDE);
                }
            }
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_SEARCH_BUTTON ||
            (LOWORD(wp) == ID_SEARCH_EDIT && HIWORD(wp) == EN_SETFOCUS + 1000)) {
            SearchQuery(SearchText()); return 0;
        }
        if (LOWORD(wp) == ID_NOTIFICATION_BUTTON) {
            OpenTarget(L"ms-settings:notifications"); return 0;
        }
        if (LOWORD(wp) == ID_MISSION_LIST && HIWORD(wp) == LBN_DBLCLK) {
            const int selected = static_cast<int>(SendMessageW(g_missionList, LB_GETCURSEL, 0, 0));
            if (selected >= 0 && selected < static_cast<int>(g_missionWindows.size())) {
                HWND target = g_missionWindows[static_cast<size_t>(selected)];
                ShowWindow(target, SW_RESTORE); SetForegroundWindow(target); ShowWindow(g_mission, SW_HIDE);
            }
            return 0;
        }
        return 0;
    case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
    case WM_DESTROY:
        if (state->type == Surface::Widget || state->type == Surface::MenuBar) KillTimer(hwnd, 1);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND CreateSurface(HINSTANCE instance, SurfaceState* state, int x, int y, int width, int height, bool visible) {
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED,
        kSurfaceClass, L"VisualVerse", WS_POPUP, x, y, width, height,
        nullptr, nullptr, instance, state);
    if (!hwnd) return nullptr;
    SetLayeredWindowAttributes(hwnd, 0, kAlpha, LWA_ALPHA);
    HRGN region = CreateRoundRectRgn(0, 0, width + 1, height + 1, 23, 23);
    if (!SetWindowRgn(hwnd, region, TRUE)) DeleteObject(region);
    if (visible) { ShowWindow(hwnd, SW_SHOWNOACTIVATE); UpdateWindow(hwnd); }
    return hwnd;
}

void CreateFonts() {
    g_font = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_smallFont = CreateFontW(12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_titleFont = CreateFontW(21, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_iconFont = CreateFontW(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    CreateFonts();

    WNDCLASSEXW surfaceClass{sizeof(surfaceClass)};
    surfaceClass.lpfnWndProc = SurfaceProc;
    surfaceClass.hInstance = instance;
    surfaceClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    surfaceClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    surfaceClass.lpszClassName = kSurfaceClass;
    surfaceClass.style = CS_HREDRAW | CS_VREDRAW;
    if (!RegisterClassExW(&surfaceClass)) return 1;

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    g_menu = CreateSurface(instance, &sMenu, 0, 6, sw, 46, true);
    g_dock = CreateSurface(instance, &sDock, (sw - 730) / 2, sh - 136, 730, 116, true);
    g_widget = CreateSurface(instance, &sWidget, sw - 278, 64, 260, 174, true);
    g_control = CreateSurface(instance, &sControl, sw - 354, 58, 338, 376, false);
    g_spotlight = CreateSurface(instance, &sSpotlight, (sw - 610) / 2, 92, 610, 138, false);
    g_launchpad = CreateSurface(instance, &sLaunchpad, (sw - 680) / 2, (sh - 370) / 2, 680, 370, false);
    g_mission = CreateSurface(instance, &sMission, (sw - 800) / 2, (sh - 500) / 2, 800, 500, false);
    g_notifications = CreateSurface(instance, &sNotifications, sw - 352, 58, 336, 252, false);
    if (!g_menu || !g_dock || !g_widget || !g_control || !g_spotlight ||
        !g_launchpad || !g_mission || !g_notifications) return 2;

    RegisterHotKey(nullptr, 1, MOD_CONTROL | MOD_SHIFT, VK_SPACE);
    RegisterHotKey(nullptr, 2, MOD_CONTROL | MOD_ALT, 'C');
    RegisterHotKey(nullptr, 3, MOD_CONTROL | MOD_ALT, 'M');
    RegisterHotKey(nullptr, 4, MOD_CONTROL | MOD_ALT, 'N');
    RegisterHotKey(nullptr, 5, MOD_CONTROL | MOD_ALT | MOD_SHIFT, 'Q');

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_HOTKEY) {
            switch (msg.wParam) {
            case 1: ShowPanel(g_spotlight); break;
            case 2: ShowPanel(g_control); break;
            case 3: ShowPanel(g_mission); break;
            case 4: ShowPanel(g_notifications); break;
            case 5: PostQuitMessage(0); break;
            }
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { HidePopovers(); continue; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    for (int id = 1; id <= 5; ++id) UnregisterHotKey(nullptr, id);
    if (g_font) DeleteObject(g_font);
    if (g_smallFont) DeleteObject(g_smallFont);
    if (g_titleFont) DeleteObject(g_titleFont);
    if (g_iconFont) DeleteObject(g_iconFont);
    return static_cast<int>(msg.wParam);
}
