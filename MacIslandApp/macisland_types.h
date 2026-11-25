#pragma once

// 主程序与拆分出的模块（icons / media）共享的类型定义。
// 这里只放纯数据，不放任何 UI 状态，避免模块之间通过全局变量耦合。
//
// 注意：GDI+ 头文件依赖 OLE 的 IStream 等声明，必须按 windows → objidl → gdiplus
// 的顺序引入，且调用方应在包含本文件前定义 WIN32_LEAN_AND_MEAN / NOMINMAX。

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cstdint>
#include <string>
#include <vector>

enum class DockEntryType { Application, Folder };
enum class IslandPage { Player, Clipboard, TempFiles };
enum class DockSpecial { None = -1, Stack = 0, Downloads = 1, RecycleBin = 2 };
enum class DockPopupType { None, Folder, Stack };

struct DockItem {
    std::wstring name;
    std::wstring command;
    std::wstring iconFile;
    Gdiplus::Color color;
    wchar_t glyph;
    DockEntryType type = DockEntryType::Application;
    std::vector<DockItem> children;
};

struct DockPopupEntry {
    std::wstring name;
    std::wstring path;
    Gdiplus::Bitmap* icon = nullptr;
    bool isFolder = false;
    bool isDirectory = false;
    std::vector<DockItem> children;
};

struct MediaSnapshot {
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::wstring source;
    std::vector<uint8_t> artwork;
    bool trackChanged = false;
    bool playing = false;
};

// 图标缓存位图的边长（逻辑像素）
constexpr int kDockIconCacheSize = 72;
