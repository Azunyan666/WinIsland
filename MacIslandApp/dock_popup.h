#pragma once

// Dock 应用文件夹 / Stack 弹层：打开、关闭、点击、拖拽、原地改名与绘制。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <string>
#include <vector>

#include "macisland_types.h"

constexpr UINT_PTR kDockPopupPollTimerId = 7;
constexpr UINT kDockPopupPollMs = 60;

extern HWND g_dockPopup;

void RenderDockPopup(HWND window);
void OpenDockFolderPopup(int folderIndex, int anchorX);
void OpenDockStackPopup();
void CloseDockPopup();
void ShowDockPopupWindow();
void BeginInlineTitleEdit();

// WindowProc 的弹层交互入口（坐标为弹层客户区逻辑像素）
void DockPopupHandleMouseMove(int x, int y);
void DockPopupHandleMouseLeave();
void DockPopupHandleLButtonDown(int x, int y);
void DockPopupHandleLButtonUp(int x, int y);
void DockPopupHandleTimer();
void DockPopupOnDestroy();
