#include <windows.h>
#include <cstdio>

#pragma comment(lib, "user32.lib")

// Opens the Dock folder popup, then drags inside it - all in one process so the
// 60ms auto-close poll never gets a chance to fire between the steps.
// usage: dragpopup <dockX> <dockY> <x1> <y1> <x2> <y2> [outside]
static LPARAM Pt(int x, int y) { return MAKELPARAM(x, y); }

int wmain(int argc, wchar_t** argv) {
    if (argc < 7) {
        wprintf(L"usage: dragpopup dockX dockY x1 y1 x2 y2 [outside]\n");
        return 1;
    }
    const int dockX = _wtoi(argv[1]);
    const int dockY = _wtoi(argv[2]);
    const int x1 = _wtoi(argv[3]);
    const int y1 = _wtoi(argv[4]);
    const int x2 = _wtoi(argv[5]);
    const int y2 = _wtoi(argv[6]);
    const bool outside = argc > 7;

    HWND dock = FindWindowW(L"WinIslandNativeWindow", L"WinIsland Dock");
    if (!dock) {
        wprintf(L"dock not found\n");
        return 2;
    }
    // 打开文件夹弹层
    PostMessageW(dock, WM_LBUTTONDOWN, 1, Pt(dockX, dockY));
    Sleep(50);
    PostMessageW(dock, WM_LBUTTONUP, 0, Pt(dockX, dockY));

    HWND popup = nullptr;
    for (int i = 0; i < 30 && !popup; ++i) {
        popup = FindWindowW(L"WinIslandNativeWindow", L"WinIsland Dock Popup");
        if (!popup) Sleep(5);
    }
    if (!popup) {
        wprintf(L"popup not found\n");
        return 3;
    }
    wprintf(L"popup ok, dragging %d,%d -> %d,%d%s\n", x1, y1, x2, y2,
            outside ? L" (outside)" : L"");

    PostMessageW(popup, WM_LBUTTONDOWN, 1, Pt(x1, y1));
    for (int step = 1; step <= 8; ++step) {
        const int x = x1 + (x2 - x1) * step / 8;
        const int y = y1 + (y2 - y1) * step / 8;
        PostMessageW(popup, WM_MOUSEMOVE, 0, Pt(x, y));
        Sleep(30);
    }
    PostMessageW(popup, WM_LBUTTONUP, 0, Pt(x2, y2));
    Sleep(200);
    return 0;
}
