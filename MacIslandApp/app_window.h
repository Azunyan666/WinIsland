#pragma once

// 窗口种类与主画布更新接口（定义在 WinIsland.cpp）。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

enum class WindowKind : LONG_PTR { Island = 1, MenuBar = 2, Dock = 3, DockPopup = 4 };

void Render(HWND window, WindowKind kind);
void UpdateWindowPosition(HWND window, WindowKind kind);
