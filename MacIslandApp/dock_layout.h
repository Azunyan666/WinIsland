#pragma once

// Dock 布局计算：图标中心、鱼眼缩放、右侧固定项命中、弹层分页。
// 全部通过参数传入条目数量/鼠标位置，不直接读 UI 全局状态。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cstddef>

#include "macisland_types.h"

int DockLeftSectionWidth(size_t itemCount);
int DockWidth(size_t itemCount);

Gdiplus::REAL DockItemCenter(size_t itemCount, int index);
Gdiplus::REAL DockItemScale(int fisheyeLevel, int hoverX, size_t itemCount, int index);

Gdiplus::REAL DockSpecialCenter(size_t itemCount, DockSpecial special);
DockSpecial DockSpecialAtX(size_t itemCount, int x);
int DockEntryAtX(size_t itemCount, int x);
int HoveredDockIndex(size_t itemCount, int hoverX);

int DockPopupBodyHeight(DockPopupType type);
int DockPopupPageSize(DockPopupType type);
