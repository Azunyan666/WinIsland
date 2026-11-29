#include <windows.h>

#pragma comment(lib, "user32.lib")

// Posts WM_MOUSEMOVE to the island window for a while so the morph animation
// starts without real mouse input (the sandbox cannot move the cursor).
int wmain(int argc, wchar_t** argv) {
    const int durationMs = argc > 1 ? _wtoi(argv[1]) : 700;
    const int stepMs = argc > 2 ? _wtoi(argv[2]) : 40;
    HWND island = FindWindowW(L"WinIslandNativeWindow", L"WinIsland Island");
    if (!island) return 1;
    const LPARAM point = MAKELPARAM(116, 16);
    for (int elapsed = 0; elapsed < durationMs; elapsed += stepMs) {
        PostMessageW(island, WM_MOUSEMOVE, 0, point);
        Sleep(stepMs);
    }
    return 0;
}
