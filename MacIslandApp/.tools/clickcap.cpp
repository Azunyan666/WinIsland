#include <windows.h>
#include <gdiplus.h>
#include <cstdio>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")

using namespace Gdiplus;

// Clicks the Dock (client coordinates), then immediately captures the popup
// window that should appear - done in one process to avoid the 60ms auto-close.
int wmain(int argc, wchar_t** argv) {
    if (argc < 5) {
        wprintf(L"usage: clickcap <dockTitle> <x> <y> <out.png> [delayMs]\n");
        return 1;
    }
    const int x = _wtoi(argv[2]);
    const int y = _wtoi(argv[3]);
    const wchar_t* out = argv[4];
    const int waitMs = argc > 5 ? _wtoi(argv[5]) : 40;

    HWND dock = FindWindowW(nullptr, argv[1]);
    if (!dock) {
        wprintf(L"dock not found\n");
        return 2;
    }
    const LPARAM point = MAKELPARAM(x, y);
    PostMessageW(dock, WM_LBUTTONDOWN, 1, point);
    Sleep(70);
    PostMessageW(dock, WM_LBUTTONUP, 0, point);

    HWND popup = nullptr;
    for (int attempt = 0; attempt < 40 && !popup; ++attempt) {
        popup = FindWindowW(L"MacIslandNativeWindow", L"MacIsland Dock Popup");
        if (!popup) Sleep(2);
    }
    if (!popup) {
        wprintf(L"popup not found\n");
        return 3;
    }
    RECT rect{};
    GetWindowRect(popup, &rect);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    wprintf(L"popup rect=%ld,%ld %dx%d\n", rect.left, rect.top, width, height);

    GdiplusStartupInput input;
    ULONG_PTR token = 0;
    GdiplusStartup(&token, &input, nullptr);
    {
        Bitmap bitmap(width, height, PixelFormat32bppARGB);
        Graphics graphics(&bitmap);
        HDC targetDc = graphics.GetHDC();
        HDC screen = GetDC(nullptr);
        BitBlt(targetDc, 0, 0, width, height, screen, rect.left, rect.top, SRCCOPY | CAPTUREBLT);
        ReleaseDC(nullptr, screen);
        graphics.ReleaseHDC(targetDc);
        CLSID png{};
        CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
        bitmap.Save(out, &png, nullptr);
    }
    GdiplusShutdown(token);
    (void)waitMs;
    return 0;
}
