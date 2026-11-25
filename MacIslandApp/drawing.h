#pragma once

// 通用绘图基元：圆角矩形、文本、卡片、按钮、播放控件、Dock 气泡。
// 只依赖传入的参数，不读写 UI 运行时状态。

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

void AddRoundRect(Gdiplus::GraphicsPath& path, Gdiplus::REAL x, Gdiplus::REAL y,
                  Gdiplus::REAL width, Gdiplus::REAL height, Gdiplus::REAL radius);

void DrawText(Gdiplus::Graphics& graphics, const std::wstring& text,
              Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL width,
              Gdiplus::REAL height, Gdiplus::REAL size, Gdiplus::Color color,
              Gdiplus::StringAlignment alignment, bool bold = false, bool wrap = false);

void DrawWindowsLogo(Gdiplus::Graphics& graphics, Gdiplus::REAL x, Gdiplus::REAL y,
                     Gdiplus::REAL size, Gdiplus::Color color);

void DrawMediaControl(Gdiplus::Graphics& graphics, Gdiplus::REAL centerX,
                      Gdiplus::REAL centerY, int kind, bool playing);

void DrawPillButton(Gdiplus::Graphics& graphics, Gdiplus::REAL x, Gdiplus::REAL y,
                    Gdiplus::REAL width, Gdiplus::REAL height, const std::wstring& label);

void DrawIslandCard(Gdiplus::Graphics& graphics, Gdiplus::REAL x, Gdiplus::REAL y,
                    Gdiplus::REAL width, Gdiplus::REAL height,
                    const std::wstring& title, const std::wstring& value,
                    const std::wstring& detail, int progress);

void DrawDockTooltip(Gdiplus::Graphics& graphics, Gdiplus::REAL centerX,
                     const std::wstring& text);

void DrawPopupBitmapFit(Gdiplus::Graphics& graphics, Gdiplus::Bitmap* bitmap,
                        const Gdiplus::RectF& bounds);

// GDI+ 对象必须在 GdiplusShutdown 之前释放
void ClearTextCache();
