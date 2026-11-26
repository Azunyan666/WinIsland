#pragma once

// 主程序（MacIsland.cpp）与渲染模块（render.cpp）共享的运行时状态。
// 定义都在 MacIsland.cpp；这里只做 extern 声明与 DPI 换算。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cmath>
#include <mutex>
#include <string>
#include <vector>

#include "devices.h"
#include "macisland_types.h"

extern UINT g_uiDpi;
extern Gdiplus::REAL g_uiScale;

inline int ScalePx(int value) {
    return static_cast<int>(std::lround(value * g_uiScale));
}
inline Gdiplus::REAL ScaleF(Gdiplus::REAL value) { return value * g_uiScale; }
inline int UnscalePx(int value) {
    return static_cast<int>(std::lround(value / g_uiScale));
}

// 顶部栏 / 灵动岛
extern int g_menuBarHoverItem;
extern bool g_expanded;
extern bool g_islandAnimating;
extern IslandPage g_islandPage;
extern bool g_hasNetworkAdapter;
extern ULONGLONG g_networkInPerSecond;
extern ULONGLONG g_networkOutPerSecond;
extern MEMORYSTATUSEX g_memory;
extern SYSTEM_POWER_STATUS g_power;
extern int g_cpuPercent;
extern std::mutex g_weatherMutex;
extern std::wstring g_weatherText;
extern std::wstring g_clipboardText;
extern mi::DeviceEntry g_deviceMouse;
extern mi::DeviceEntry g_deviceKeyboard;
extern mi::DeviceEntry g_deviceHeadset;
extern Gdiplus::Bitmap* g_albumArt;
extern std::wstring g_trackTitle;
extern std::wstring g_trackArtist;
extern std::wstring g_trackAlbum;
extern bool g_mediaPlaying;

// Dock
extern HWND g_dock;
extern bool g_dockButtonHeld;   // Dock 拖拽与弹层拖拽共享的左键按下状态
extern std::wstring g_downloadsPath;
extern std::wstring g_picturesPath;
extern std::vector<DockItem> g_dockItems;
extern std::vector<Gdiplus::Bitmap*> g_dockIcons;
extern Gdiplus::Bitmap* g_downloadsIcon;
extern Gdiplus::Bitmap* g_recycleBinIcon;
extern int g_fisheyeLevel;
extern int g_dockHoverX;
extern bool g_dockDragging;
extern int g_dockDragSource;
extern int g_dockDragTarget;
extern int g_dockDragX;
extern int g_dockDragY;
extern bool g_popupDragging;
extern int g_popupDragSource;
extern int g_popupDragTarget;
extern bool g_popupDragOutside;
extern int g_popupDragDockX;
extern bool g_popupDragOverDock;
extern std::vector<DockPopupEntry> g_dockPopupEntries;

// 文本 / 格式化辅助（定义在 MacIsland.cpp）
std::wstring CurrentTime();
std::wstring CurrentDate();
std::wstring BatteryText();
std::wstring FormatNetworkRate(ULONGLONG bytesPerSecond);
std::wstring MemoryDetailText();
Gdiplus::REAL IslandMorphProgress();
