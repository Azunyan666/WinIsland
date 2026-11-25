#pragma once

// 内置「使用说明」窗口：读取程序目录下的 README.md，
// 解析成带层级的文档，用 Miro 风格的自绘界面展示。

#include <windows.h>

#include <string>

void ShowHelpWindow(HWND owner);

// 命令行 / 环境变量强制打开说明窗口（用于验证查看器）
bool HelpRequested(int argc, wchar_t** argv);
