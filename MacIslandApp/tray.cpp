// 系统托盘：隐藏宿主窗口 + 运行时绘制的品牌图标。
// 托盘菜单与控制中心、使用说明、Dock 显隐和退出共用同一套操作接口。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include "tray.h"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>

#include "app_settings.h"
#include "control_center.h"
#include "drawing.h"
#include "help.h"
#include "miro_theme.h"

#pragma comment(lib, "shell32.lib")

using namespace Gdiplus;

namespace {

constexpr UINT kTrayMessage = WM_APP + 5;
constexpr UINT kTrayIconId = 1;
constexpr UINT kTrayOpenCenter = 1801;
constexpr UINT kTrayHelp = 1802;
constexpr UINT kTrayToggleDock = 1803;
constexpr UINT kTrayExit = 1804;

HWND g_trayHost = nullptr;
HICON g_trayIcon = nullptr;
bool g_trayAdded = false;
UINT g_taskbarCreatedMessage = 0;

void TrayAdd() {
    if (!g_trayHost || !g_trayIcon) return;
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = g_trayHost;
    data.uID = kTrayIconId;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = kTrayMessage;
    data.hIcon = g_trayIcon;
    wcscpy_s(data.szTip, L"WinIsland");
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    if (g_trayAdded) {
        data.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &data);
    }
}

void ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kTrayOpenCenter, L"打开控制中心");
    AppendMenuW(menu, MF_STRING, kTrayHelp, L"使用说明");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayToggleDock,
                DockVisible() ? L"隐藏 Dock" : L"显示 Dock");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayExit, L"退出 WinIsland");

    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(g_trayHost);
    const UINT command = TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        cursor.x, cursor.y, 0, g_trayHost, nullptr);
    DestroyMenu(menu);
    // 托盘菜单的固定收尾：让菜单在点击空白处时能正常消失
    PostMessageW(g_trayHost, WM_NULL, 0, 0);

    switch (command) {
    case kTrayOpenCenter: ShowControlCenter(nullptr, ControlCenterTab::Dock); break;
    case kTrayHelp: ShowHelpWindow(nullptr); break;
    case kTrayToggleDock: SetDockVisible(!DockVisible()); break;
    case kTrayExit: RequestAppExit(); break;
    }
}

void HandleTrayCallback(WPARAM wParam, LPARAM lParam) {
    const UINT event = LOWORD(lParam);
    if (event == WM_CONTEXTMENU || event == WM_RBUTTONUP) {
        ShowTrayMenu();
        return;
    }
    if (event == NIN_BALLOONUSERCLICK) {
        ShowControlCenter(nullptr, ControlCenterTab::About);
        return;
    }
    // 单击 / 双击都打开控制中心，和常见桌面工具一致
    if (event == NIN_SELECT || event == NIN_KEYSELECT ||
        event == WM_LBUTTONUP || event == WM_LBUTTONDBLCLK) {
        ShowControlCenter(nullptr, ControlCenterTab::Dock);
    }
    (void)wParam;
}

LRESULT CALLBACK TrayHostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (g_taskbarCreatedMessage && message == g_taskbarCreatedMessage) {
        TrayAdd();
        return 0;
    }
    if (message == kTrayMessage) {
        HandleTrayCallback(wParam, lParam);
        return 0;
    }
    if (message == WM_DESTROY) return 0;
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

HICON CreateBrandTrayIcon(int px) {
    if (px <= 0) px = 32;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = px;
    info.bmiHeader.biHeight = -px;  // 自上而下的 DIB，和 GDI+ 的行序一致
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color || !bits) {
        if (color) DeleteObject(color);
        return nullptr;
    }

    {
        Bitmap bitmap(px, px, px * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Graphics graphics(&bitmap);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.Clear(Color(0, 0, 0, 0));

        // 与 exe 图标、控制中心徽标同款：海蓝底 + 青紫山丘
        const REAL inset = px * 0.052f;
        DrawBrandIcon(graphics, inset, inset, px - inset * 2.0f);
    }

    HBITMAP mask = CreateBitmap(px, px, 1, 1, nullptr);
    ICONINFO iconInfo{};
    iconInfo.fIcon = TRUE;
    iconInfo.hbmMask = mask;
    iconInfo.hbmColor = color;
    HICON icon = CreateIconIndirect(&iconInfo);
    DeleteObject(mask);
    DeleteObject(color);
    return icon;
}

bool InitTrayIcon(HINSTANCE instance) {
    if (g_trayHost) return g_trayAdded;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = TrayHostProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"WinIslandTrayHost";
    if (!RegisterClassExW(&windowClass)) return false;

    g_trayHost = CreateWindowExW(0, L"WinIslandTrayHost", L"WinIsland Tray", WS_POPUP,
                                 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!g_trayHost) return false;

    g_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");
    g_trayIcon = CreateBrandTrayIcon(32);
    if (!g_trayIcon) g_trayIcon = LoadIconW(nullptr, IDI_APPLICATION);
    TrayAdd();
    return g_trayAdded;
}

void ShutdownTrayIcon() {
    if (g_trayAdded && g_trayHost) {
        NOTIFYICONDATAW data{};
        data.cbSize = sizeof(data);
        data.hWnd = g_trayHost;
        data.uID = kTrayIconId;
        Shell_NotifyIconW(NIM_DELETE, &data);
        g_trayAdded = false;
    }
    if (g_trayIcon) {
        DestroyIcon(g_trayIcon);
        g_trayIcon = nullptr;
    }
    if (g_trayHost) {
        DestroyWindow(g_trayHost);
        g_trayHost = nullptr;
    }
    g_taskbarCreatedMessage = 0;
}

void TrayShowNotification(const std::wstring& title, const std::wstring& text) {
    if (!g_trayHost || !g_trayAdded) return;
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = g_trayHost;
    data.uID = kTrayIconId;
    data.uFlags = NIF_INFO;
    wcsncpy_s(data.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(data.szInfo, text.c_str(), _TRUNCATE);
    data.dwInfoFlags = NIIF_INFO;
    data.uTimeout = 10000;
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void TrayReAdd() {
    if (g_trayHost && g_trayIcon) TrayAdd();
}
