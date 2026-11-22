#include <windows.h>
#include <cstdio>

#pragma comment(lib, "user32.lib")

// Posts a mouse message to a MacIsland window using client coordinates.
// usage: poke <window title> <message hex> <x> <y> [repeat] [delayMs]
int wmain(int argc, wchar_t** argv) {
    if (argc < 5) {
        wprintf(L"usage: poke <title> <msg> <x> <y> [repeat] [delay]\n");
        return 1;
    }
    const wchar_t* title = argv[1];
    const UINT message = static_cast<UINT>(wcstoul(argv[2], nullptr, 16));
    const int x = _wtoi(argv[3]);
    const int y = _wtoi(argv[4]);
    const int repeat = argc > 5 ? _wtoi(argv[5]) : 1;
    const int delay = argc > 6 ? _wtoi(argv[6]) : 40;

    HWND window = FindWindowW(nullptr, title);
    if (!window) {
        wprintf(L"window not found: %s\n", title);
        return 2;
    }
    RECT rect{};
    GetWindowRect(window, &rect);
    wprintf(L"hwnd=%p rect=%ld,%ld %ldx%ld\n", window, rect.left, rect.top,
            rect.right - rect.left, rect.bottom - rect.top);

    const LPARAM point = MAKELPARAM(x, y);
    for (int i = 0; i < repeat; ++i) {
        PostMessageW(window, message, 0, point);
        if (repeat > 1) Sleep(delay);
    }
    return 0;
}
