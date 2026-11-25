#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "dock_layout.h"

#include "ui_theme.h"

#include <algorithm>
#include <cmath>

using namespace Gdiplus;

int DockLeftSectionWidth(size_t itemCount) {
    return std::max(320, static_cast<int>(itemCount) * kDockEntrySpacing + 40);
}

int DockWidth(size_t itemCount) {
    return std::max(kDefaultDockW, DockLeftSectionWidth(itemCount) + kDockSpecialWidth);
}

REAL DockItemCenter(size_t itemCount, int index) {
    const REAL span = itemCount > 1
        ? static_cast<REAL>(itemCount - 1) * kDockEntrySpacing : 0.0f;
    return (static_cast<REAL>(DockLeftSectionWidth(itemCount)) - span) / 2.0f +
           static_cast<REAL>(index) * kDockEntrySpacing;
}

REAL DockItemScale(int fisheyeLevel, int hoverX, size_t itemCount, int index) {
    if (fisheyeLevel == 0 || hoverX < 0) return 1.0f;
    const REAL center = DockItemCenter(itemCount, index);
    const REAL distance = std::abs(static_cast<REAL>(hoverX) - center) / 64.0f;
    const REAL influence = std::max(0.0f, 1.0f - distance /
                                   (fisheyeLevel == 1 ? 2.8f : 2.1f));
    return 1.0f + influence * (fisheyeLevel == 1 ? 0.28f : 0.55f);
}

REAL DockSpecialCenter(size_t itemCount, DockSpecial special) {
    return static_cast<REAL>(DockLeftSectionWidth(itemCount)) + 34.0f +
           static_cast<int>(special) * kDockSpecialSpacing;
}

DockSpecial DockSpecialAtX(size_t itemCount, int x) {
    for (int index = 0; index < kDockSpecialCount; ++index) {
        const auto special = static_cast<DockSpecial>(index);
        if (std::abs(static_cast<REAL>(x) - DockSpecialCenter(itemCount, special)) <= 26.0f) {
            return special;
        }
    }
    return DockSpecial::None;
}

int DockEntryAtX(size_t itemCount, int x) {
    if (itemCount == 0 || x >= DockLeftSectionWidth(itemCount)) return -1;
    const int index = static_cast<int>(std::round(
        (static_cast<REAL>(x) - DockItemCenter(itemCount, 0)) / kDockEntrySpacing));
    if (index < 0 || index >= static_cast<int>(itemCount)) return -1;
    return std::abs(static_cast<REAL>(x) - DockItemCenter(itemCount, index)) <= 34.0f
        ? index : -1;
}

int HoveredDockIndex(size_t itemCount, int hoverX) {
    if (hoverX < 0) return -1;
    return DockEntryAtX(itemCount, hoverX);
}

int DockPopupBodyHeight(DockPopupType type) {
    return type == DockPopupType::Stack ? 342 : 330;
}

int DockPopupPageSize(DockPopupType type) {
    return type == DockPopupType::Stack ? 6 : 9;
}
