#pragma once

// 内置「使用说明」窗口：读取程序目录下的 README.md，
// 解析成带层级的文档，用 Miro 风格的自绘界面展示。

#include <windows.h>

#include <string>

void ShowHelpWindow(HWND owner);

// 界面缩放变化后重建字体、重新排版并按新缩放调整窗口大小
void RefreshHelpWindowForScale();
// 程序退出前显式销毁（字体必须在 GdiplusShutdown 之前释放）
void CloseHelpWindow();

// 命令行 / 环境变量强制打开说明窗口（用于验证查看器）
bool HelpRequested(int argc, wchar_t** argv);
