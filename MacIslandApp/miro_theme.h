#pragma once

// Miro 设计令牌：使用说明（help.cpp）与控制中心（control_center.cpp）共用。
// 版式取自 designs/miro/DESIGN.md（白底、黑色胶囊），点缀色改为应用图标的海蓝 / 青 / 紫。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

namespace miro {

inline Gdiplus::Color Canvas() { return Gdiplus::Color(255, 255, 255, 255); }
inline Gdiplus::Color Surface() { return Gdiplus::Color(255, 247, 248, 250); }
inline Gdiplus::Color SurfaceSoft() { return Gdiplus::Color(255, 250, 251, 252); }
inline Gdiplus::Color Hairline() { return Gdiplus::Color(255, 224, 226, 232); }
inline Gdiplus::Color HairlineSoft() { return Gdiplus::Color(255, 238, 240, 243); }
inline Gdiplus::Color HairlineStrong() { return Gdiplus::Color(255, 199, 202, 213); }
inline Gdiplus::Color Ink() { return Gdiplus::Color(255, 28, 28, 30); }
inline Gdiplus::Color Charcoal() { return Gdiplus::Color(255, 44, 44, 52); }
inline Gdiplus::Color Slate() { return Gdiplus::Color(255, 85, 90, 106); }
inline Gdiplus::Color Steel() { return Gdiplus::Color(255, 107, 111, 126); }
inline Gdiplus::Color Stone() { return Gdiplus::Color(255, 142, 145, 160); }
// 点缀色取自应用图标的底板：#3D7BFF → #0FBBD8 的海蓝渐变，深一档做浅底文字。
inline Gdiplus::Color Accent() { return Gdiplus::Color(255, 61, 123, 255); }
inline Gdiplus::Color AccentCyan() { return Gdiplus::Color(255, 15, 187, 216); }
inline Gdiplus::Color AccentDeep() { return Gdiplus::Color(255, 31, 79, 216); }
inline Gdiplus::Color AccentSoft() { return Gdiplus::Color(255, 233, 241, 255); }

}  // namespace miro
