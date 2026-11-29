#pragma once

// 分层窗口复用的 DIB：Render 与 RenderDockPopup 共用同一块画布。
// 实例定义在 WinIsland.cpp，释放时机由主循环控制。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <algorithm>

struct LayeredSurface {
    HDC screen = nullptr;
    HDC memory = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ previous = nullptr;
    void* bits = nullptr;
    int width = 0;
    int height = 0;

    bool Ensure(int w, int h) {
        // 只增不减：岛的 Morph 动画每帧尺寸都在变，按当前尺寸重建等于没复用。
        if (memory && dib && bits && width >= w && height >= h) return true;
        Release();
        const int allocWidth = std::max(w, width);
        const int allocHeight = std::max(h, height);
        screen = GetDC(nullptr);
        if (!screen) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = allocWidth;
        info.bmiHeader.biHeight = -allocHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        memory = CreateCompatibleDC(screen);
        dib = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!memory || !dib || !bits) {
            Release();
            return false;
        }
        previous = SelectObject(memory, dib);
        width = allocWidth;
        height = allocHeight;
        return true;
    }

    void Release() {
        if (memory && previous) SelectObject(memory, previous);
        if (dib) DeleteObject(dib);
        if (memory) DeleteDC(memory);
        if (screen) ReleaseDC(nullptr, screen);
        screen = nullptr;
        memory = nullptr;
        dib = nullptr;
        previous = nullptr;
        bits = nullptr;
        width = 0;
        height = 0;
    }
};

extern LayeredSurface g_layeredSurface;
