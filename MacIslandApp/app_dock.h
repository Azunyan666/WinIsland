#pragma once

// Dock 数据/图标操作：弹层 / 控制中心需要保存配置、增删应用与重载图标。

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <string>

#include "winisland_types.h"

void SaveDockItems();
void ReloadDockIcons();
Gdiplus::Bitmap* CreateFolderDockIcon(const DockItem& folder);
void StartLaunchTarget(const std::wstring& target);

// 应用管理（定义在 WinIsland.cpp）：Dock 右键菜单与控制中心共用。
// AppendDockItem 在 Dock 已满（cfg::kMaxDockItems）时返回 false。
bool AppendDockItem(const std::wstring& name, const std::wstring& command,
                    const std::wstring& iconFile);
void AddDockItemFromPath(const std::wstring& path);
void AddDockApplication(HWND owner);
std::wstring PickApplicationFile(HWND owner);
void RemoveDockApplication(int index);
void ReorderDockItem(int source, int target);
void DissolveDockFolder(int index);
