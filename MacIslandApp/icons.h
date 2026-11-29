#pragma once

// 图标 / 缩略图加载：从 Windows Shell 取原生图标并缓存为 GDI+ 位图。
// 这些函数只依赖路径参数，不读写 UI 全局状态。

#include <windows.h>
#include <objidl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <gdiplus.h>

#include <string>
#include <vector>

#include "winisland_types.h"

std::wstring FindPackagedIcon(const wchar_t* filename);
std::wstring ResolveExecutable(const wchar_t* filename);
std::wstring ResolveShortcutTarget(const std::wstring& shortcutPath);

Gdiplus::Bitmap* CacheDockIcon(Gdiplus::Bitmap* source);
Gdiplus::Bitmap* BitmapFromHICONAlpha(HICON icon);
Gdiplus::Bitmap* BitmapFromBytes(const std::vector<uint8_t>& bytes);

Gdiplus::Bitmap* LoadShellIconBitmap(const std::wstring& path, bool parsingName = false);
Gdiplus::Bitmap* LoadDockItemIcon(const DockItem& item);
Gdiplus::Bitmap* LoadStackPreview(const std::wstring& path, bool isDirectory);
