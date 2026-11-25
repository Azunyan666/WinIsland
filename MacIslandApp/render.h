#pragma once

// 三块组件的内容绘制。画布、胶囊路径和分层窗口更新由主文件的 Render 负责。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

void RenderMenuBarContent(Gdiplus::Graphics& graphics, int width, int height);
void RenderDockContent(Gdiplus::Graphics& graphics, int width, int height);
void RenderIslandContent(Gdiplus::Graphics& graphics, int width, int height,
                         const Gdiplus::GraphicsPath& capsule);
