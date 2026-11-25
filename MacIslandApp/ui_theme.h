#pragma once

// 三块组件（顶部栏 / 灵动岛 / Dock）共用的视觉规范、布局常量与菜单栏表。
// 只放编译期常量，不持有任何运行时状态。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

namespace ui {
constexpr Gdiplus::REAL TextTitle = 15.0f;
constexpr Gdiplus::REAL TextBody = 12.5f;
constexpr Gdiplus::REAL TextSmall = 11.0f;
constexpr Gdiplus::REAL TextTiny = 10.0f;
constexpr Gdiplus::REAL RadiusCard = 14.0f;
constexpr Gdiplus::REAL RadiusChip = 10.0f;

inline Gdiplus::Color TextPrimary() { return Gdiplus::Color(248, 250, 252, 255); }
inline Gdiplus::Color TextSecondary() { return Gdiplus::Color(204, 232, 238, 246); }
inline Gdiplus::Color TextTertiary() { return Gdiplus::Color(142, 198, 206, 218); }
inline Gdiplus::Color Accent() { return Gdiplus::Color(220, 137, 170, 255); }
inline Gdiplus::Color Glass(BYTE alpha) { return Gdiplus::Color(alpha, 72, 83, 101); }
}  // namespace ui

// 灵动岛 / 顶部栏尺寸（逻辑像素）
constexpr int kCollapsedW = 232;
constexpr int kCollapsedH = 34;  // 与顶部栏 kMenuBarH 等高，收起时读作"刘海"
constexpr int kExpandedW = 460;
constexpr int kExpandedH = 290;
constexpr int kMenuBarH = 34;

// Dock 尺寸
constexpr int kDefaultDockW = 530;
constexpr int kDockH = 102;
constexpr int kDockIconSize = 44;
constexpr int kDockBackgroundY = 30;
constexpr int kDockBackgroundH = 58;
constexpr int kDockBaseY =
    kDockBackgroundY + (kDockBackgroundH + kDockIconSize) / 2;
constexpr int kDockEntrySpacing = 64;
constexpr int kDockFolderDropRadius = 22;
constexpr int kDockSpecialSpacing = 58;
constexpr int kDockSpecialCount = 3;
constexpr int kDockSpecialWidth = 194;

// Dock 弹层尺寸
constexpr int kDockPopupFolderWidth = 316;
constexpr int kDockPopupStackWidth = 550;
constexpr int kDockPopupArrowHeight = 18;

// 顶部栏菜单项：命中测试与绘制共用同一张表，避免两处常量漂移
struct MenuBarItem {
    const wchar_t* label;
    int start;
    int width;
};
constexpr MenuBarItem kMenuBarItems[] = {
    { L"文件", 42, 52 }, { L"编辑", 94, 52 }, { L"查看", 146, 52 },
    { L"前往", 198, 52 }, { L"窗口", 250, 62 }, { L"帮助", 312, 52 },
};
constexpr int kMenuBarItemCount =
    static_cast<int>(sizeof(kMenuBarItems) / sizeof(kMenuBarItems[0]));
