#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <iterator>
#include <cmath>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

namespace {
constexpr wchar_t kClassName[] = L"GlassDeskNativeWindow";
constexpr int kWindowWidth = 600;
constexpr int kWindowHeight = 116;
constexpr int kButtonWidth = 92;
constexpr int kButtonGap = 7;
constexpr BYTE kWindowAlpha = 238; // translucent white surface

struct AppItem { const wchar_t* label; const wchar_t* command; };
const AppItem kApps[] = {
    { L"Files", L"explorer.exe" },
    { L"Browser", L"https://www.google.com" },
    { L"Settings", L"ms-settings:" },
    { L"Notepad", L"notepad.exe" },
    { L"Calculator", L"calc.exe" }
};
int g_hovered = -1;
HFONT g_font = nullptr;
HFONT g_hoverFont = nullptr;

HPEN MakePen(HDC hdc, COLORREF color, int width = 2) {
    return CreatePen(PS_SOLID, width, color);
}

void DrawFolder(HDC dc, int cx, int cy, int s, COLORREF color) {
    HPEN pen = MakePen(dc, color, 3);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    MoveToEx(dc, cx-s, cy-s/3, nullptr);
    LineTo(dc, cx-s/2, cy-s/3);
    LineTo(dc, cx-s/3, cy-s/2);
    LineTo(dc, cx+s, cy-s/2);
    RoundRect(dc, cx-s, cy-s/3, cx+s, cy+s/2, 7, 7);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawGlobe(HDC dc, int cx, int cy, int s, COLORREF color) {
    HPEN pen = MakePen(dc, color, 2);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx-s, cy-s, cx+s, cy+s);
    Arc(dc, cx-s/2, cy-s, cx+s/2, cy+s, cx, cy-s, cx, cy+s);
    Arc(dc, cx-s/2, cy-s, cx+s/2, cy+s, cx, cy+s, cx, cy-s);
    MoveToEx(dc, cx-s+2, cy, nullptr); LineTo(dc, cx+s-2, cy);
    Arc(dc, cx-s, cy-s/2, cx+s, cy+s/2, cx-s, cy, cx+s, cy);
    Arc(dc, cx-s, cy-s/2, cx+s, cy+s/2, cx+s, cy, cx-s, cy);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawGear(HDC dc, int cx, int cy, int s, COLORREF color) {
    HPEN pen = MakePen(dc, color, 3);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx-s/2, cy-s/2, cx+s/2, cy+s/2);
    Ellipse(dc, cx-s/5, cy-s/5, cx+s/5, cy+s/5);
    for (int i=0; i<8; ++i) {
        const double a = i * 3.141592653589793 / 4.0;
        const int x1 = cx + static_cast<int>(std::cos(a) * (s/2-1));
        const int y1 = cy + static_cast<int>(std::sin(a) * (s/2-1));
        const int x2 = cx + static_cast<int>(std::cos(a) * (s/2+6));
        const int y2 = cy + static_cast<int>(std::sin(a) * (s/2+6));
        MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawNotepad(HDC dc, int cx, int cy, int s, COLORREF color) {
    HPEN pen = MakePen(dc, color, 2);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, cx-s/2, cy-s/2-5, cx+s/2-2, cy+s/2+5);
    MoveToEx(dc, cx-s/2+7, cy-s/4, nullptr); LineTo(dc, cx+s/4, cy-s/4);
    MoveToEx(dc, cx-s/2+7, cy, nullptr); LineTo(dc, cx+s/4, cy);
    MoveToEx(dc, cx-s/2+7, cy+s/4, nullptr); LineTo(dc, cx+s/8, cy+s/4);
    MoveToEx(dc, cx+s/8, cy+s/2+1, nullptr);
    LineTo(dc, cx+s/2+8, cy-s/2-7);
    LineTo(dc, cx+s/2+13, cy-s/2-2);
    LineTo(dc, cx+s/4, cy+s/2+7);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawCalculator(HDC dc, int cx, int cy, int s, COLORREF color) {
    HPEN pen = MakePen(dc, color, 2);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, cx-s/2, cy-s/2-6, cx+s/2, cy+s/2+6, 7, 7);
    Rectangle(dc, cx-s/2+7, cy-s/2+2, cx+s/2-7, cy-s/5);
    const int startX = cx-s/4, startY = cy+2, gap=12;
    for(int row=0; row<3; ++row)
        for(int col=0; col<3; ++col)
            Rectangle(dc, startX+col*gap-3, startY+row*gap-3,
                      startX+col*gap+3, startY+row*gap+3);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawAppIcon(HDC dc, int index, int cx, int cy, int size, COLORREF color) {
    switch(index) {
    case 0: DrawFolder(dc,cx,cy,size,color); break;
    case 1: DrawGlobe(dc,cx,cy,size,color); break;
    case 2: DrawGear(dc,cx,cy,size,color); break;
    case 3: DrawNotepad(dc,cx,cy,size,color); break;
    case 4: DrawCalculator(dc,cx,cy,size,color); break;
    }
}

int HitTestButton(HWND hwnd, int x, int y) {
    RECT client{};
    GetClientRect(hwnd, &client);
    const int count = static_cast<int>(std::size(kApps));
    const int totalWidth = count*kButtonWidth + (count-1)*kButtonGap;
    const int startX = (client.right-totalWidth)/2;
    if (y < 12 || y > 102) return -1;
    for(int i=0;i<count;++i) {
        const int left = startX+i*(kButtonWidth+kButtonGap);
        if(x>=left && x<left+kButtonWidth) return i;
    }
    return -1;
}

void LaunchItem(int index) {
    if(index<0 || index>=static_cast<int>(std::size(kApps))) return;
    ShellExecuteW(nullptr,L"open",kApps[index].command,nullptr,nullptr,SW_SHOWNORMAL);
}

void DrawDock(HWND hwnd, HDC hdc) {
    RECT client{};
    GetClientRect(hwnd,&client);

    // Soft white translucent dock surface, matching the selected light theme.
    HBRUSH fill = CreateSolidBrush(RGB(250,251,253));
    HPEN border = CreatePen(PS_SOLID,1,RGB(222,226,233));
    HGDIOBJ oldBrush=SelectObject(hdc,fill);
    HGDIOBJ oldPen=SelectObject(hdc,border);
    RoundRect(hdc,1,1,client.right-1,client.bottom-1,26,26);
    SelectObject(hdc,oldBrush);
    SelectObject(hdc,oldPen);
    DeleteObject(fill);
    DeleteObject(border);

    SetBkMode(hdc,TRANSPARENT);
    const int count=static_cast<int>(std::size(kApps));
    const int totalWidth=count*kButtonWidth+(count-1)*kButtonGap;
    const int startX=(client.right-totalWidth)/2;

    for(int i=0;i<count;++i) {
        const int left=startX+i*(kButtonWidth+kButtonGap);
        const int centerX=left+kButtonWidth/2;
        const bool hover=(i==g_hovered);
        if(hover) {
            HBRUSH hoverBrush=CreateSolidBrush(RGB(237,242,250));
            HPEN hoverPen=CreatePen(PS_SOLID,1,RGB(229,234,243));
            HGDIOBJ ob=SelectObject(hdc,hoverBrush);
            HGDIOBJ op=SelectObject(hdc,hoverPen);
            RoundRect(hdc,left+4,8,left+kButtonWidth-4,client.bottom-8,17,17);
            SelectObject(hdc,ob); SelectObject(hdc,op);
            DeleteObject(hoverBrush); DeleteObject(hoverPen);
        }

        const COLORREF ink=RGB(43,49,59);
        const int iconSize=hover?22:19;
        const int iconY=hover?39:37;
        DrawAppIcon(hdc,i,centerX,iconY,iconSize,ink);

        HFONT oldFont=static_cast<HFONT>(SelectObject(hdc,hover?g_hoverFont:g_font));
        SetTextColor(hdc,RGB(83,88,99));
        RECT label{left,74,left+kButtonWidth,104};
        DrawTextW(hdc,kApps[i].label,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        SelectObject(hdc,oldFont);
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd,UINT message,WPARAM wParam,LPARAM lParam) {
    switch(message) {
    case WM_CREATE:
        g_font=CreateFontW(14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
            DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
        g_hoverFont=CreateFontW(14,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
            DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(hwnd,&ps);
        DrawDock(hwnd,dc);
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&track);
        const int hit=HitTestButton(hwnd,GET_X_LPARAM(lParam),GET_Y_LPARAM(lParam));
        if(hit!=g_hovered) { g_hovered=hit; InvalidateRect(hwnd,nullptr,TRUE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_hovered=-1;
        InvalidateRect(hwnd,nullptr,TRUE);
        return 0;
    case WM_LBUTTONUP:
        LaunchItem(HitTestButton(hwnd,GET_X_LPARAM(lParam),GET_Y_LPARAM(lParam)));
        return 0;
    case WM_DESTROY:
        if(g_font) DeleteObject(g_font);
        if(g_hoverFont) DeleteObject(g_hoverFont);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd,message,wParam,lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int) {
    SetProcessDPIAware();
    WNDCLASSEXW wc{sizeof(wc)};
    wc.style=CS_HREDRAW|CS_VREDRAW;
    wc.lpfnWndProc=WindowProc;
    wc.hInstance=instance;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground=nullptr;
    wc.lpszClassName=kClassName;
    if(!RegisterClassExW(&wc)) return 1;

    const int screenWidth=GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight=GetSystemMetrics(SM_CYSCREEN);
    const int x=(screenWidth-kWindowWidth)/2;
    const int y=screenHeight-kWindowHeight-48;

    HWND hwnd=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED,
        kClassName,L"GlassDesk",WS_POPUP,x,y,kWindowWidth,kWindowHeight,
        nullptr,nullptr,instance,nullptr);
    if(!hwnd) return 2;

    SetLayeredWindowAttributes(hwnd,0,kWindowAlpha,LWA_ALPHA);
    HRGN region=CreateRoundRectRgn(0,0,kWindowWidth+1,kWindowHeight+1,28,28);
    SetWindowRgn(hwnd,region,TRUE);

    ShowWindow(hwnd,SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);

    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
