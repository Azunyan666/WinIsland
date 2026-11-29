#pragma once

// Miro 设计令牌：使用说明（help.cpp）与控制中心（control_center.cpp）共用。
// 颜色取自 designs/miro/DESIGN.md：白底、亮黄点缀、黑色胶囊与蓝色强调。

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
inline Gdiplus::Color BrandYellow() { return Gdiplus::Color(255, 255, 208, 47); }
inline Gdiplus::Color SurfaceYellow() { return Gdiplus::Color(255, 255, 244, 196); }
inline Gdiplus::Color YellowDark() { return Gdiplus::Color(255, 116, 96, 25); }
inline Gdiplus::Color BrandBlue() { return Gdiplus::Color(255, 66, 98, 255); }

}  // namespace miro
