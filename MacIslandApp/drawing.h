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

// 品牌图标：海蓝渐变圆角方块 + 青紫山丘与落日（与 exe 图标同款）。
// 托盘、控制中心标题栏、使用说明和 Dock 入口都调用它，避免各处画得不一样。
void DrawBrandIcon(Gdiplus::Graphics& graphics, Gdiplus::REAL x, Gdiplus::REAL y,
                   Gdiplus::REAL size);

// 用现有字体缓存测量单行文本宽度（顶部栏排右侧状态用）
Gdiplus::REAL MeasureTextWidth(Gdiplus::Graphics& graphics, const std::wstring& text,
                               Gdiplus::REAL size, bool bold = false);

// 顶部栏电池：电量数字画在电池内部；充电时右侧画绿色闪电。
// right 为整组图标右边缘，centerY 为垂直中心；hasBattery 为 false 时只画闪电。
// ink 是电池壳描边、触点和数字的颜色，供顶部栏在浅色壁纸上切换成深色。
void DrawBatteryStatus(Gdiplus::Graphics& graphics, Gdiplus::REAL right,
                       Gdiplus::REAL centerY, int percent, bool charging,
                       bool hasBattery, Gdiplus::Color ink);

// 顶部栏电池整组的宽度（含充电闪电），用来在它左边排设备电量。
Gdiplus::REAL BatteryStatusWidth(bool charging);

void DrawMediaControl(Gdiplus::Graphics& graphics, Gdiplus::REAL centerX,
                      Gdiplus::REAL centerY, int kind, bool playing);

// 灵动岛「设备」页的小图标：0 鼠标 / 1 键盘 / 2 耳机，以 (centerX, centerY) 为中心。
void DrawDeviceGlyph(Gdiplus::Graphics& graphics, int kind, Gdiplus::REAL centerX,
                     Gdiplus::REAL centerY, Gdiplus::REAL size, Gdiplus::Color color);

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
