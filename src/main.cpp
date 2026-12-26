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
#include <cmath>
#include <cwchar>
#include <utility>
#include "graphics/D3DGlassRenderer.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "dwmapi.lib")

namespace fs = std::filesystem;

namespace {
enum class Surface { MenuBar, Dock, Widget, ControlCenter, Spotlight, Launchpad, Mission, Notifications };
struct SurfaceState { Surface type; int hover = -1; };

constexpr wchar_t kSurfaceClass[] = L"VisualVerseSurfaceV03";
constexpr wchar_t kFinderClass[] = L"VisualVerseFinderV03";
constexpr wchar_t kGlassClass[] = L"VisualVerseGlassLayerV01";
constexpr COLORREF kInk = RGB(36, 43, 56);
constexpr COLORREF kMuted = RGB(103, 112, 128);
constexpr COLORREF kLine = RGB(222, 228, 237);
constexpr COLORREF kPanel = RGB(249, 251, 254);
constexpr BYTE kAlpha = 232; // tuned translucent surfaces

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
bool g_finderMaximized = false;

std::vector<visualverse::graphics::GlassSurface> g_glassSurfaces;
std::vector<std::pair<HWND, HWND>> g_surfacePairs;
visualverse::graphics::D3DGlassRenderer g_glassRenderer;
bool g_glassReady = false;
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
    const auto& app=kApps[static_cast<size_t>(index)];
    const int h=size/2;
    RECT r{cx-h,cy-h,cx+h,cy+h};
    FillRounded(dc,r,app.color,RGB(255,255,255),size/4);
    HPEN white=CreatePen(PS_SOLID,(std::max)(2,size/18),RGB(255,255,255));
    HGDIOBJ oldPen=SelectObject(dc,white);
    HGDIOBJ oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    switch(index){
    case 0: { // Finder-like split face
        MoveToEx(dc,cx,cy-h+5,nullptr);LineTo(dc,cx,cy+h-5);
        Ellipse(dc,cx-h/2,cy-h/3,cx-h/2+4,cy-h/3+4);
        Ellipse(dc,cx+h/4,cy-h/3,cx+h/4+4,cy-h/3+4);
        Arc(dc,cx-h/2,cy-h/4,cx+h/2,cy+h/2,cx-h/2,cy,cx+h/2,cy);
        break;
    }
    case 1: { // Compass
        Ellipse(dc,cx-h/2,cy-h/2,cx+h/2,cy+h/2);
        POINT p[3]{{cx,cy-h/3},{cx+h/3,cy+h/3},{cx+2,cy+2}};
        HBRUSH red=CreateSolidBrush(RGB(245,91,80));
        HGDIOBJ ob=SelectObject(dc,red);Polygon(dc,p,3);SelectObject(dc,ob);DeleteObject(red);
        break;
    }
    case 2: { // Mail envelope
        RECT e{cx-h/2,cy-h/3,cx+h/2,cy+h/3};
        FillRounded(dc,e,RGB(255,255,255),RGB(255,255,255),5);
        MoveToEx(dc,e.left+2,e.top+2,nullptr);LineTo(dc,cx,cy+2);LineTo(dc,e.right-2,e.top+2);
        break;
    }
    case 3: { // Settings gear
        for(int n=0;n<8;n++){
            double a=n*3.141592653589793/4.0;
            MoveToEx(dc,cx+static_cast<int>(std::cos(a)*h/3),cy+static_cast<int>(std::sin(a)*h/3),nullptr);
            LineTo(dc,cx+static_cast<int>(std::cos(a)*(h/2-2)),cy+static_cast<int>(std::sin(a)*(h/2-2)));
        }
        Ellipse(dc,cx-h/3,cy-h/3,cx+h/3,cy+h/3);
        Ellipse(dc,cx-3,cy-3,cx+3,cy+3);
        break;
    }
    case 4: { // Notes
        RECT paper{cx-h/2,cy-h/2,cx+h/2,cy+h/2};
        FillRounded(dc,paper,RGB(255,255,255),RGB(255,255,255),4);
        HPEN line=CreatePen(PS_SOLID,1,RGB(205,173,92));
        SelectObject(dc,line);
        for(int y=cy-h/4;y<cy+h/2-2;y+=5){MoveToEx(dc,cx-h/3,y,nullptr);LineTo(dc,cx+h/3,y);}
        SelectObject(dc,white);DeleteObject(line);
        break;
    }
    case 5: { // Calculator
        RECT body{cx-h/2,cy-h/2,cx+h/2,cy+h/2};
        FillRounded(dc,body,RGB(46,55,68),RGB(255,255,255),6);
        RECT screen{body.left+4,body.top+4,body.right-4,body.top+h/3};
        FillRounded(dc,screen,RGB(190,220,204),RGB(190,220,204),3);
        for(int y=cy+1;y<cy+h/2-2;y+=6)for(int x=cx-h/3;x<cx+h/2-2;x+=6)
            Ellipse(dc,x-1,y-1,x+2,y+2);
        break;
    }
    case 6: { // Photos flower
        const COLORREF colors[6]{RGB(250,82,90),RGB(255,164,61),RGB(242,210,63),RGB(71,183,122),RGB(65,154,230),RGB(153,105,221)};
        for(int n=0;n<6;n++){
            double a=n*3.141592653589793/3.0;
            int x=cx+static_cast<int>(std::cos(a)*h/3),y=cy+static_cast<int>(std::sin(a)*h/3);
            HBRUSH petal=CreateSolidBrush(colors[n]);HGDIOBJ ob=SelectObject(dc,petal);
            Ellipse(dc,x-5,y-7,x+5,y+7);SelectObject(dc,ob);DeleteObject(petal);
        }
        break;
    }
    case 7: // Launchpad grid
        for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)Ellipse(dc,cx+x*7-2,cy+y*7-2,cx+x*7+3,cy+y*7+3);
        break;
    }
    SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(white);
}

void OpenTarget(const wchar_t* target) {
    if (target && *target) ShellExecuteW(nullptr, L"open", target, nullptr, nullptr, SW_SHOWNORMAL);
}

void RefreshWindowList();

void SetSurfaceVisible(HWND contentWindow, bool visible) {
    for (const auto& pair : g_surfacePairs) {
        if (pair.first != contentWindow) continue;
        if (visible) {
            SetWindowPos(pair.second, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            ShowWindow(pair.second, SW_SHOWNOACTIVATE);
            SetWindowPos(pair.first, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            ShowWindow(pair.first, SW_SHOWNOACTIVATE);
        } else {
            ShowWindow(pair.first, SW_HIDE);
            ShowWindow(pair.second, SW_HIDE);
        }
        return;
    }
    if (contentWindow) ShowWindow(contentWindow, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void HidePopovers() {
    HWND panels[] = {g_control, g_spotlight, g_launchpad, g_mission, g_notifications};
    for (HWND panel : panels) if (panel) SetSurfaceVisible(panel, false);
}

void ShowPanel(HWND panel) {
    if (!panel) return;
    const bool shouldShow = !IsWindowVisible(panel);
    HidePopovers();
    if (shouldShow) {
        SetSurfaceVisible(panel, true);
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
    DrawTextLine(dc,L"◈  VisualVerse",RECT{18,0,145,rc.bottom},kInk,g_titleFont);
    DrawTextLine(dc,L"File",RECT{150,0,192,rc.bottom},kMuted,g_smallFont,DT_CENTER|DT_VCENTER);
    DrawTextLine(dc,L"Edit",RECT{196,0,238,rc.bottom},kMuted,g_smallFont,DT_CENTER|DT_VCENTER);
    DrawTextLine(dc,L"View",RECT{242,0,291,rc.bottom},kMuted,g_smallFont,DT_CENTER|DT_VCENTER);
    DrawTextLine(dc,L"Window",RECT{296,0,362,rc.bottom},kMuted,g_smallFont,DT_CENTER|DT_VCENTER);
    DrawTextLine(dc,L"Help",RECT{367,0,410,rc.bottom},kMuted,g_smallFont,DT_CENTER|DT_VCENTER);

    const int cy=rc.bottom/2,wifiX=rc.right-338;
    HPEN pen=CreatePen(PS_SOLID,2,RGB(75,84,101));HGDIOBJ old=SelectObject(dc,pen);
    Arc(dc,wifiX-10,cy-12,wifiX+10,cy+8,wifiX-10,cy+3,wifiX+10,cy+3);
    Arc(dc,wifiX-6,cy-7,wifiX+6,cy+5,wifiX-6,cy+2,wifiX+6,cy+2);
    Ellipse(dc,wifiX-2,cy+5,wifiX+2,cy+9);SelectObject(dc,old);DeleteObject(pen);
    int bx=rc.right-310;Rectangle(dc,bx,cy-7,bx+20,cy+7);Rectangle(dc,bx+20,cy-3,bx+23,cy+3);
    HBRUSH green=CreateSolidBrush(RGB(91,164,112));RECT fill{bx+2,cy-5,bx+15,cy+5};FillRect(dc,&fill,green);DeleteObject(green);
    DrawTextLine(dc,L"Search",RECT{rc.right-278,0,rc.right-224,rc.bottom},RGB(72,91,120),g_smallFont,DT_CENTER|DT_VCENTER);
    DrawTextLine(dc,L"Control",RECT{rc.right-218,0,rc.right-158,rc.bottom},kInk,g_smallFont,DT_CENTER|DT_VCENTER);
    DrawTextLine(dc,L"Notifications",RECT{rc.right-151,0,rc.right-75,rc.bottom},kInk,g_smallFont,DT_CENTER|DT_VCENTER);
    SYSTEMTIME now{};GetLocalTime(&now);wchar_t clock[40]{};
    swprintf_s(clock,L"%02u:%02u  %02u/%02u",now.wHour,now.wMinute,now.wDay,now.wMonth);
    DrawTextLine(dc,clock,RECT{rc.right-72,0,rc.right-10,rc.bottom},kMuted,g_smallFont,DT_RIGHT|DT_VCENTER);
}

void DrawDock(HDC dc, RECT rc, int hover) {
    HPEN highlight=CreatePen(PS_SOLID,1,RGB(255,255,255));HGDIOBJ old=SelectObject(dc,highlight);
    MoveToEx(dc,24,3,nullptr);LineTo(dc,rc.right-24,3);SelectObject(dc,old);DeleteObject(highlight);
    const int cell=78,gap=4,total=static_cast<int>(kApps.size())*cell+(static_cast<int>(kApps.size())-1)*gap;
    const int start=(rc.right-total)/2;
    for(int i=0;i<static_cast<int>(kApps.size());i++){
        int left=start+i*(cell+gap),center=left+cell/2;
        if(hover==i){
            RECT tip{center-42,4,center+42,25};
            FillRounded(dc,tip,RGB(255,255,255),RGB(224,229,237),9);
            DrawTextLine(dc,kApps[static_cast<size_t>(i)].name,RECT{tip.left+3,tip.top,tip.right-3,tip.bottom},kInk,g_smallFont,DT_CENTER|DT_VCENTER);
        }
        DrawAppMark(dc,center,hover==i?59:56,hover==i?55:47,i);
        if(i==0||i==1||i==3){
            HBRUSH dot=CreateSolidBrush(RGB(82,91,106));HGDIOBJ ob=SelectObject(dc,dot);
            HGDIOBJ op=SelectObject(dc,GetStockObject(NULL_PEN));
            Ellipse(dc,center-2,rc.bottom-13,center+2,rc.bottom-9);
            SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(dot);
        }
    }
}

void DrawWidget(HDC dc, RECT rc) {
    SYSTEMTIME now{};GetLocalTime(&now);SYSTEM_POWER_STATUS power{};
    bool hasPower=GetSystemPowerStatus(&power)!=FALSE;
    wchar_t time[24]{},date[64]{},battery[48]{};
    swprintf_s(time,L"%02u:%02u",now.wHour,now.wMinute);
    swprintf_s(date,L"%04u-%02u-%02u",now.wYear,now.wMonth,now.wDay);
    if(hasPower&&power.BatteryLifePercent!=255)swprintf_s(battery,L"Battery  %u%%",power.BatteryLifePercent);
    else wcscpy_s(battery,L"Power status unavailable");
    DrawTextLine(dc,L"DESKTOP  /  TODAY",RECT{18,12,rc.right-14,31},kMuted,g_smallFont);
    DrawTextLine(dc,time,RECT{17,29,rc.right-12,92},kInk,g_titleFont);
    DrawTextLine(dc,date,RECT{18,92,rc.right-14,114},kMuted,g_smallFont);
    FillRounded(dc,RECT{14,122,rc.right-14,160},RGB(232,240,249),RGB(232,240,249),12);
    DrawTextLine(dc,L"Weather",RECT{26,124,rc.right-22,142},RGB(57,102,153),g_font);
    DrawTextLine(dc,L"Open forecast  ↗",RECT{26,141,rc.right-22,157},kMuted,g_smallFont);
    DrawTextLine(dc,battery,RECT{18,164,rc.right-14,rc.bottom-5},kMuted,g_smallFont);
}

void DrawControlCenter(HDC dc, RECT rc, int hover) {
    DrawTextLine(dc,L"Control Center",RECT{20,12,rc.right-18,46},kInk,g_titleFont);
    const wchar_t* titles[]={L"Wi-Fi",L"Bluetooth",L"Display",L"Sound",L"Personalization",L"Power"};
    const wchar_t* subtitles[]={L"Network status",L"Wireless devices",L"Brightness and scale",L"Volume and output",L"Wallpaper and colors",L"Battery options"};
    const COLORREF accents[]={RGB(67,137,215),RGB(105,128,197),RGB(91,153,208),RGB(105,135,188),RGB(154,117,194),RGB(88,157,119)};
    for(int i=0;i<6;i++){
        int col=i%2,row=i/2,x=13+col*170,y=54+row*94;
        RECT tile{x,y,x+159,y+84};
        FillRounded(dc,tile,hover==i?RGB(233,240,250):RGB(241,245,250),hover==i?RGB(205,218,237):RGB(230,235,243),15);
        HBRUSH accent=CreateSolidBrush(accents[i]);HGDIOBJ ob=SelectObject(dc,accent);
        HGDIOBJ op=SelectObject(dc,GetStockObject(NULL_PEN));Ellipse(dc,x+12,y+11,x+43,y+42);
        SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(accent);
        const wchar_t* mark=i==0?L"W":i==1?L"B":i==2?L"D":i==3?L"S":i==4?L"A":L"P";
        DrawTextLine(dc,mark,RECT{x+12,y+11,x+43,y+42},RGB(255,255,255),g_smallFont,DT_CENTER|DT_VCENTER);
        DrawTextLine(dc,titles[i],RECT{x+51,y+8,x+151,y+34},kInk,g_font);
        DrawTextLine(dc,subtitles[i],RECT{x+51,y+34,x+153,y+69},kMuted,g_smallFont);
    }
    DrawTextLine(dc,L"QUICK SETTINGS",RECT{17,343,rc.right-16,365},kMuted,g_smallFont);
}

void DrawLaunchpad(HDC dc, RECT rc, int hover) {
    DrawTextLine(dc,L"Applications",RECT{28,14,rc.right-28,52},kInk,g_titleFont);
    const int cols=4,cellW=150,cellH=142,gapX=12,gapY=7,total=cols*cellW+(cols-1)*gapX,start=(rc.right-total)/2;
    for(int i=0;i<static_cast<int>(kApps.size());i++){
        int col=i%cols,row=i/cols,x=start+col*(cellW+gapX),y=57+row*(cellH+gapY);
        if(hover==i)FillRounded(dc,RECT{x,y,x+cellW,y+cellH},RGB(233,240,250),RGB(220,228,240),18);
        DrawAppMark(dc,x+cellW/2,y+55,56,i);
        DrawTextLine(dc,kApps[static_cast<size_t>(i)].name,RECT{x,y+91,x+cellW,y+124},kInk,g_font,DT_CENTER|DT_VCENTER);
    }
}

void DrawMission(HDC dc, RECT rc) {
    DrawTextLine(dc,L"Mission Control",RECT{24,13,rc.right-24,49},kInk,g_titleFont);
    DrawTextLine(dc,L"Select a window to bring it forward",RECT{25,48,rc.right-24,73},kMuted,g_smallFont);
    DrawTextLine(dc,L"OPEN WINDOWS",RECT{24,86,rc.right-24,110},kMuted,g_smallFont);
}

void DrawNotifications(HDC dc, RECT rc) {
    SYSTEMTIME now{};GetLocalTime(&now);wchar_t date[64]{};
    swprintf_s(date,L"%04u-%02u-%02u",now.wYear,now.wMonth,now.wDay);
    DrawTextLine(dc,L"Notification Center",RECT{20,14,rc.right-16,48},kInk,g_titleFont);
    DrawTextLine(dc,date,RECT{20,53,rc.right-16,78},kMuted,g_smallFont);
    FillRounded(dc,RECT{14,91,rc.right-14,189},RGB(240,244,249),RGB(230,235,243),16);
    DrawTextLine(dc,L"You're all caught up",RECT{28,109,rc.right-25,139},kInk,g_font);
    DrawTextLine(dc,L"New notifications will appear here.",RECT{28,143,rc.right-25,169},kMuted,g_smallFont);
}

int HitDock(RECT rc, int x, int y) {
    const int cell = 78, gap = 4;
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
    const int cols = 4, cellW = 150, cellH = 142, gapX = 12, gapY = 7;
    const int start = (rc.right - (cols * cellW + (cols - 1) * gapX)) / 2;
    for (int i = 0; i < static_cast<int>(kApps.size()); ++i) {
        const int col = i % cols, row = i / cols;
        const int left = start + col * (cellW + gapX), top = 58 + row * (cellH + gapY);
        if (x >= left && x < left + cellW && y >= top && y < top + cellH) return i;
    }
    return -1;
}
int HitControlCenter(int x,int y) {
    if(x<13||x>=343||y<54||y>=336)return -1;
    const int col=(x-13)/170,row=(y-54)/94;
    return (col<2&&row<3)?row*2+col:-1;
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
    case WM_CLOSE: SetSurfaceVisible(hwnd,false); return 0;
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

void DrawFallbackBackground(HDC dc, RECT rc, Surface type) {
    switch(type) {
    case Surface::MenuBar: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(247,249,252),RGB(224,229,237),0); break;
    case Surface::Dock: FillRounded(dc,RECT{2,2,rc.right-2,rc.bottom-2},RGB(247,249,253),RGB(216,224,235),30); break;
    case Surface::Widget: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(247,249,253),RGB(221,228,238),22); break;
    case Surface::ControlCenter: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(247,249,253),RGB(219,226,237),24); break;
    case Surface::Launchpad: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(246,249,253),RGB(217,225,237),28); break;
    case Surface::Mission: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(246,249,253),RGB(218,226,237),25); break;
    case Surface::Notifications: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(247,249,253),RGB(219,226,237),24); break;
    case Surface::Spotlight: FillRounded(dc,RECT{0,0,rc.right,rc.bottom},RGB(39,45,57),RGB(69,79,96),25); break;
    }
}

LRESULT CALLBACK GlassLayerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if(msg==WM_NCHITTEST) return HTTRANSPARENT;
    if(msg==WM_ERASEBKGND) return 1;
    if(msg==WM_PAINT) { PAINTSTRUCT ps{}; BeginPaint(hwnd,&ps); EndPaint(hwnd,&ps); return 0; }
    return DefWindowProcW(hwnd,msg,wp,lp);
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
    case WM_TIMER:
        if (state->type == Surface::MenuBar && wp == 2 && g_glassReady) {
            g_glassRenderer.Render(g_glassSurfaces);
            return 0;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND: {
        RECT area{}; GetClientRect(hwnd,&area);
        HBRUSH black=CreateSolidBrush(RGB(0,0,0));
        FillRect(reinterpret_cast<HDC>(wp),&area,black);
        DeleteObject(black);
        return 1;
    }
    case WM_CTLCOLOREDIT:
        if(state->type==Surface::Spotlight){
            HDC editDc=reinterpret_cast<HDC>(wp);SetTextColor(editDc,RGB(248,250,255));SetBkColor(editDc,RGB(52,60,74));
            static HBRUSH searchBrush=CreateSolidBrush(RGB(52,60,74));return reinterpret_cast<LRESULT>(searchBrush);
        }
        break;
    case WM_CTLCOLORBTN:
        if(state->type==Surface::Spotlight){
            HDC buttonDc=reinterpret_cast<HDC>(wp);SetTextColor(buttonDc,RGB(250,252,255));SetBkColor(buttonDc,RGB(71,91,122));
            static HBRUSH buttonBrush=CreateSolidBrush(RGB(71,91,122));return reinterpret_cast<LRESULT>(buttonBrush);
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HBRUSH black=CreateSolidBrush(RGB(0,0,0));
        FillRect(dc,&rc,black);
        DeleteObject(black);
        if(!g_glassReady) DrawFallbackBackground(dc,rc,state->type);
        switch (state->type) {
        case Surface::MenuBar: DrawMenuBar(dc, rc); break;
        case Surface::Dock: DrawDock(dc, rc, state->hover); break;
        case Surface::Widget: DrawWidget(dc, rc); break;
        case Surface::ControlCenter: DrawControlCenter(dc, rc, state->hover); break;
        case Surface::Launchpad: DrawLaunchpad(dc, rc, state->hover); break;
        case Surface::Mission: DrawMission(dc, rc); break;
        case Surface::Notifications: DrawNotifications(dc, rc); break;
        case Surface::Spotlight:
            DrawTextLine(dc,L"Search or Ask",RECT{24,13,rc.right-22,48},RGB(250,252,255),g_titleFont);
            DrawTextLine(dc,L"Apps  •  Files  •  Web",RECT{24,103,rc.right-22,127},RGB(197,205,218),g_smallFont);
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
            SetSurfaceVisible(hwnd,false); return 0;
        }
        if (state->type == Surface::Dock) {
            OpenApp(HitDock(rc, x, y));
        } else if (state->type == Surface::MenuBar) {
            if (x < 145) ShowPanel(g_launchpad);
            else if (x >= 150 && x < 195) OpenFinder();
            else if (x >= 300 && x < 365) ShowPanel(g_mission);
            else if (x >= rc.right - 278 && x < rc.right - 224) ShowPanel(g_spotlight);
            else if (x >= rc.right - 218 && x < rc.right - 158) ShowPanel(g_control);
            else if (x >= rc.right - 151 && x < rc.right - 75) ShowPanel(g_notifications);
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
    DWORD glassEx = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED |
                    WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    HWND glassWindow = CreateWindowExW(glassEx,kGlassClass,L"VisualVerse Glass",
        WS_POPUP,x,y,width,height,nullptr,nullptr,instance,nullptr);
    if(!glassWindow) return nullptr;
    SetWindowDisplayAffinity(glassWindow,WDA_EXCLUDEFROMCAPTURE);
    HRGN glassRegion = state->type==Surface::MenuBar ? CreateRectRgn(0,0,width+1,height+1) :
        CreateRoundRectRgn(0,0,width+1,height+1,state->type==Surface::Dock?30:23,state->type==Surface::Dock?30:23);
    if(!SetWindowRgn(glassWindow,glassRegion,TRUE)) DeleteObject(glassRegion);

    float layer = state->type==Surface::Dock ? 1.3f :
                  state->type==Surface::Spotlight ? 3.0f : 2.0f;
    float radius = state->type==Surface::MenuBar ? 0.0f :
                   state->type==Surface::Dock ? 22.0f : 20.0f;
    float blur = state->type==Surface::Dock ? 4.0f :
                 state->type==Surface::MenuBar ? 2.0f :
                 state->type==Surface::Spotlight ? 18.0f : 10.0f;
    g_glassSurfaces.push_back(visualverse::graphics::GlassSurface{
        glassWindow,RECT{x,y,x+width,y+height},layer,radius,blur
    });

    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED,
        kSurfaceClass, L"VisualVerse", WS_POPUP, x, y, width, height,
        nullptr, nullptr, instance, state);
    if (!hwnd) { DestroyWindow(glassWindow); return nullptr; }
    SetLayeredWindowAttributes(hwnd,RGB(0,0,0),255,LWA_COLORKEY);
    SetWindowDisplayAffinity(hwnd,WDA_EXCLUDEFROMCAPTURE);
    HRGN region = state->type==Surface::MenuBar ? CreateRectRgn(0,0,width+1,height+1) :
        CreateRoundRectRgn(0,0,width+1,height+1,state->type==Surface::Dock?30:23,state->type==Surface::Dock?30:23);
    if (!SetWindowRgn(hwnd,region,TRUE)) DeleteObject(region);
    g_surfacePairs.emplace_back(hwnd,glassWindow);
    if(visible) {
        ShowWindow(glassWindow,SW_SHOWNOACTIVATE);
        ShowWindow(hwnd,SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
    } else {
        ShowWindow(glassWindow,SW_HIDE);
        ShowWindow(hwnd,SW_HIDE);
    }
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
    surfaceClass.hbrBackground = CreateSolidBrush(RGB(0,0,0));
    surfaceClass.lpszClassName = kSurfaceClass;
    surfaceClass.style = CS_HREDRAW | CS_VREDRAW;
    if (!RegisterClassExW(&surfaceClass)) return 1;

    WNDCLASSEXW glassClass{sizeof(glassClass)};
    glassClass.lpfnWndProc = GlassLayerProc;
    glassClass.hInstance = instance;
    glassClass.hbrBackground = nullptr;
    glassClass.lpszClassName = kGlassClass;
    if (!RegisterClassExW(&glassClass)) return 1;

    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    g_menu = CreateSurface(instance,&sMenu,0,0,sw,38,true);
    g_dock = CreateSurface(instance,&sDock,(sw-700)/2,sh-112,700,104,true);
    g_widget = CreateSurface(instance,&sWidget,24,56,276,196,true);
    g_control = CreateSurface(instance,&sControl,sw-366,52,352,392,false);
    g_spotlight = CreateSurface(instance,&sSpotlight,(sw-620)/2,84,620,148,false);
    g_launchpad = CreateSurface(instance,&sLaunchpad,(sw-690)/2,(sh-380)/2,690,380,false);
    g_mission = CreateSurface(instance,&sMission,(sw-820)/2,(sh-520)/2,820,520,false);
    g_notifications = CreateSurface(instance,&sNotifications,sw-354,52,338,270,false);
    if (!g_menu || !g_dock || !g_widget || !g_control || !g_spotlight ||
        !g_launchpad || !g_mission || !g_notifications) return 2;

    std::wstring glassError;
    g_glassReady = g_glassRenderer.Initialize(g_menu,glassError);
    if(g_glassReady) {
        g_glassRenderer.Render(g_glassSurfaces);
        SetTimer(g_menu,2,33,nullptr);
    } else {
        std::wstring message=L"VisualVerse could not start the real-time glass renderer.\n\n";
        message+=glassError;
        message+=L"\n\nThe shell will continue in fallback mode.";
        MessageBoxW(nullptr,message.c_str(),L"VisualVerse graphics fallback",MB_OK|MB_ICONWARNING);
    }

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
    KillTimer(g_menu,2);
    g_glassRenderer.Shutdown();
    if (g_font) DeleteObject(g_font);
    if (g_smallFont) DeleteObject(g_smallFont);
    if (g_titleFont) DeleteObject(g_titleFont);
    if (g_iconFont) DeleteObject(g_iconFont);
    return static_cast<int>(msg.wParam);
}
