#pragma once

// Dock 数据/图标操作：弹层模块需要保存配置、重载图标与生成文件夹图标。

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <string>

#include "macisland_types.h"

void SaveDockItems();
void ReloadDockIcons();
Gdiplus::Bitmap* CreateFolderDockIcon(const DockItem& folder);
void StartLaunchTarget(const std::wstring& target);
