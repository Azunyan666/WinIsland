#include "render.h"

#include "dock_layout.h"
#include "drawing.h"
#include "render_state.h"
#include "ui_theme.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>

using namespace Gdiplus;

namespace {

// 顶部栏文字与图标默认白色加粗；用户在控制中心打开「深色文字」后换成深墨，
// 便于浅色壁纸下看清。g_menuBarDark 是持久化的设置项。
Color MenuInk() {
    return g_menuBarDark ? Color(238, 24, 26, 32) : ui::TextPrimary();
}
Color MenuInkMuted() {
    return g_menuBarDark ? Color(208, 52, 58, 70) : ui::TextSecondary();
}
Color MenuHoverHighlight() {
    return g_menuBarDark ? Color(38, 0, 0, 0) : Color(42, 255, 255, 255);
}

}  // namespace

// 顶部栏内容：只负责绘制，画布与胶囊路径由 Render 提供
void RenderMenuBarContent(Graphics& graphics, int width, int height) {
    DrawWindowsLogo(graphics, 15.0f, 9.0f, 16.0f, Color(238, 36, 126, 245));
    const Color ink = MenuInk();
    const Color muted = MenuInkMuted();
    for (int i = 0; i < kMenuBarItemCount; ++i) {
        const MenuBarItem& item = kMenuBarItems[i];
        if (i == g_menuBarHoverItem) {
            GraphicsPath highlight;
            AddRoundRect(highlight, static_cast<REAL>(item.start), 4.0f,
                         static_cast<REAL>(item.width) - 3.0f, 26.0f, 9.0f);
            SolidBrush highlightBrush(MenuHoverHighlight());
            graphics.FillPath(&highlightBrush, &highlight);
        }
        DrawText(graphics, item.label, static_cast<REAL>(item.start) + 7.0f, 1.0f,
                 static_cast<REAL>(item.width) - 14.0f, 30.0f, ui::TextBody,
                 ink, StringAlignmentCenter, true);
    }
    // 右侧状态：电池图标（数字画在电池内，充电时右侧是绿色闪电）+ 日期时间。
    // 窄屏只留时间，避免和菜单文字挤在一起。
    const REAL rightEdge = static_cast<REAL>(width) - 16.0f;
    std::wstring tail = CurrentDate() + L"   ·   " + CurrentTime();
    if (width < 1200) tail = CurrentTime();
    const REAL tailWidth = MeasureTextWidth(graphics, tail, ui::TextBody, true);
    // 测量值比实际排版盒略窄，宽度多留一点，否则最后一个数字会被省略号截掉
    DrawText(graphics, tail, rightEdge - tailWidth - 16.0f, 1.0f, tailWidth + 16.0f, 30.0f,
             ui::TextBody, muted, StringAlignmentFar, true);

    const bool hasBattery =
        g_power.BatteryFlag != 128 && g_power.BatteryLifePercent != 255;
    const int percent = hasBattery ? static_cast<int>(g_power.BatteryLifePercent) : 0;
    // BatteryFlag 的 8 位表示"正在充电"；充满后该位会清掉，
    // 所以 100% 接电时显示纯电池，98% 充电时才出现绿色闪电
    const bool charging =
        (g_power.BatteryFlag & 8) != 0 || (!hasBattery && g_power.ACLineStatus == 1);
    // 电池图标按文字的光学中心对齐：汉字/数字的墨迹中心比排版盒中心略高
    const REAL batteryRight = rightEdge - tailWidth - 16.0f;
    DrawBatteryStatus(graphics, batteryRight, 15.5f, percent, charging, hasBattery, ink);

    // 设备电量：耳机 / 鼠标 / 键盘从电脑电量往左排，读不到电量或没连接的不占位。
    // 窗口不够宽时整组隐藏，避免和左侧菜单文字挤在一起。
    if (width >= 1280) {
        struct MenuDeviceBattery {
            int kind;  // 0 鼠标 / 1 键盘 / 2 耳机
            const mi::DeviceEntry* device;
        };
        const MenuDeviceBattery devices[] = {
            {1, &g_deviceKeyboard}, {0, &g_deviceMouse}, {2, &g_deviceHeadset}};
        constexpr REAL iconSize = 14.0f;
        constexpr REAL iconGap = 4.0f;
        constexpr REAL chipGap = 14.0f;
        REAL cursor = batteryRight - BatteryStatusWidth(charging) - chipGap;
        for (const MenuDeviceBattery& item : devices) {
            if (!item.device->present || item.device->battery < 0) continue;
            const std::wstring text = std::to_wstring(item.device->battery) + L"%";
            const REAL textWidth = MeasureTextWidth(graphics, text, ui::TextBody, true);
            const REAL x = cursor - (iconSize + iconGap + textWidth);
            DrawDeviceGlyph(graphics, item.kind, x + iconSize / 2.0f, 15.5f, iconSize,
                            muted);
            DrawText(graphics, text, x + iconSize + iconGap, 1.0f, textWidth + 6.0f, 30.0f,
                     ui::TextBody, muted, StringAlignmentNear, true);
            cursor = x - chipGap;
        }
    }
}

// Dock 内容
void RenderDockContent(Graphics& graphics, int width, int height) {
    const size_t count = g_dockItems.size();
    const REAL separatorX = static_cast<REAL>(DockLeftSectionWidth(count));
    Pen separator(Color(92, 255, 255, 255), 1.0f);
    graphics.DrawLine(&separator, separatorX, 42.0f,
                      separatorX, static_cast<REAL>(kDockBackgroundY + kDockBackgroundH - 8));

    for (int i = 0; i < static_cast<int>(count); ++i) {
        if (g_dockDragging && i == g_dockDragSource) continue;
        const REAL scale = DockItemScale(g_fisheyeLevel, g_dockHoverX, count, i);
        const REAL size = static_cast<REAL>(kDockIconSize) * scale;
        const REAL center = DockItemCenter(count, i);
        const REAL x = center - size / 2.0f;
        const REAL y = static_cast<REAL>(kDockBaseY) - size;
        if (g_dockIcons[i]) {
            graphics.DrawImage(g_dockIcons[i],
                               RectF(x + size * 0.02f, y + size * 0.02f,
                                     size * 0.96f, size * 0.96f));
        } else {
            GraphicsPath iconPath;
            AddRoundRect(iconPath, x, y, size, size, 10.0f * scale);
            SolidBrush fallback(g_dockItems[i].color);
            graphics.FillPath(&fallback, &iconPath);
            DrawText(graphics, std::wstring(1, g_dockItems[i].glyph), x, y + 2,
                     size, size - 4, 20.0f * scale,
                     Color(245, 255, 255, 255), StringAlignmentCenter, true);
        }
    }

    if (g_dockDragging && g_dockDragSource >= 0 &&
        g_dockDragSource < static_cast<int>(count)) {
        const REAL size = static_cast<REAL>(kDockIconSize);
        const REAL x = static_cast<REAL>(g_dockDragX) - size / 2.0f;
        const REAL y = static_cast<REAL>(g_dockDragY) - size / 2.0f;
        if (g_dockIcons[g_dockDragSource]) {
            graphics.DrawImage(g_dockIcons[g_dockDragSource],
                RectF(x, y, size, size), 0, 0,
                static_cast<REAL>(g_dockIcons[g_dockDragSource]->GetWidth()),
                static_cast<REAL>(g_dockIcons[g_dockDragSource]->GetHeight()),
                UnitPixel, nullptr);
        }
    }

    const REAL iconY = static_cast<REAL>(kDockBaseY) - kDockIconSize;
    const REAL stackCenter = DockSpecialCenter(count, DockSpecial::Stack);
    for (int layer = 2; layer >= 0; --layer) {
        GraphicsPath stack;
        AddRoundRect(stack, stackCenter - 18.0f + layer * 4.0f,
                     iconY + 5.0f + layer * 5.0f, 32.0f, 28.0f, 6.0f);
        SolidBrush stackFill(Color(static_cast<BYTE>(226 - layer * 24),
                                   static_cast<BYTE>(117 + layer * 28),
                                   static_cast<BYTE>(158 + layer * 20),
                                   static_cast<BYTE>(220 + layer * 10)));
        graphics.FillPath(&stackFill, &stack);
        Pen stackEdge(Color(132, 255, 255, 255), 1.0f);
        graphics.DrawPath(&stackEdge, &stack);
    }
    if (g_dockHoverX >= DockLeftSectionWidth(count) &&
        DockSpecialAtX(count, g_dockHoverX) == DockSpecial::Stack) {
        const RECT iconRect{ static_cast<LONG>(stackCenter - 25),
            static_cast<LONG>(iconY), static_cast<LONG>(stackCenter + 25),
            static_cast<LONG>(iconY + kDockIconSize) };
        GraphicsPath selected;
        AddRoundRect(selected, static_cast<REAL>(iconRect.left),
                     static_cast<REAL>(iconRect.top), 50, 50, 12);
        Pen selectedEdge(Color(84, 255, 255, 255), 1.0f);
        graphics.DrawPath(&selectedEdge, &selected);
    }

    // WinIsland 入口：与 exe / 托盘 / 控制中心同款的品牌图标
    const REAL brandCenter = DockSpecialCenter(count, DockSpecial::WinIsland);
    const REAL brandX = brandCenter - 23.0f;
    const REAL brandY = iconY - 1.0f;
    DrawBrandIcon(graphics, brandX, brandY, 46.0f);
    if (g_dockHoverX >= DockLeftSectionWidth(count) &&
        DockSpecialAtX(count, g_dockHoverX) == DockSpecial::WinIsland) {
        Pen selectedEdge(Color(84, 255, 255, 255), 1.0f);
        GraphicsPath selected;
        AddRoundRect(selected, brandCenter - 25, iconY - 2, 50, 50, 12);
        graphics.DrawPath(&selectedEdge, &selected);
    }

    const REAL recycleCenter = DockSpecialCenter(count, DockSpecial::RecycleBin);
    if (g_recycleBinIcon) {
        graphics.DrawImage(g_recycleBinIcon,
            RectF(recycleCenter - 23.0f, iconY - 1.0f, 46.0f, 46.0f));
    } else {
        GraphicsPath bin;
        AddRoundRect(bin, recycleCenter - 16.0f, iconY + 4.0f, 32.0f, 37.0f, 6.0f);
        SolidBrush binFill(Color(205, 208, 222, 238));
        Pen binEdge(Color(160, 255, 255, 255), 1.0f);
        graphics.FillPath(&binFill, &bin);
        graphics.DrawPath(&binEdge, &bin);
    }

    const int hovered = HoveredDockIndex(count, g_dockHoverX);
    if (hovered >= 0) {
        DrawDockTooltip(graphics, DockItemCenter(count, hovered),
                        g_dockItems[hovered].name);
    }
    const DockSpecial hoveredSpecial = DockSpecialAtX(count, g_dockHoverX);
    if (hoveredSpecial != DockSpecial::None) {
        std::wstring name = hoveredSpecial == DockSpecial::Stack ? L"图片" :
            (hoveredSpecial == DockSpecial::WinIsland ? L"WinIsland" : L"回收站");
        DrawDockTooltip(graphics, DockSpecialCenter(count, hoveredSpecial), name);
    }
    if (g_dockDragging && g_dockDragTarget >= 0) {
        const REAL center = DockItemCenter(count, g_dockDragTarget);
        GraphicsPath target;
        AddRoundRect(target, center - 25.0f, 4.0f, 50.0f, 50.0f, 12.0f);
        Pen targetBorder(Color(210, 128, 205, 255), 2.0f);
        graphics.DrawPath(&targetBorder, &target);
    }
    if (g_dockDragging && g_dockDragTarget < 0 &&
        g_dockDragX >= 0 && g_dockDragX < DockLeftSectionWidth(count)) {
        const REAL slotCenter = DockItemCenter(count, 0) +
            std::round((static_cast<REAL>(g_dockDragX) - DockItemCenter(count, 0)) /
                       kDockEntrySpacing) * kDockEntrySpacing;
        Pen insertMark(Color(220, 159, 220, 255), 3.0f);
        graphics.DrawLine(&insertMark, slotCenter, 34.0f, slotCenter, 86.0f);
    }
    // 从应用文件夹里往外拖时，在 Dock 上标出松手后的插入位置
    if (g_popupDragging && g_popupDragOutside) {
        const int itemCount = static_cast<int>(count);
        int slot = itemCount;
        for (int i = 0; i < itemCount; ++i) {
            if (static_cast<REAL>(g_popupDragDockX) < DockItemCenter(count, i)) {
                slot = i;
                break;
            }
        }
        // 插入线画在两个图标之间，边界处夹进应用区内部
        const REAL rawX = slot >= itemCount
            ? DockItemCenter(count, itemCount - 1) + kDockEntrySpacing
            : DockItemCenter(count, slot) - kDockEntrySpacing / 2.0f;
        const REAL x = std::clamp(rawX, 12.0f,
                                  static_cast<REAL>(DockLeftSectionWidth(count)) - 12.0f);
        Pen dropMark(Color(235, 128, 205, 255), 3.0f);
        graphics.DrawLine(&dropMark, x, 32.0f, x, 88.0f);
        GraphicsPath dot;
        AddRoundRect(dot, x - 4.0f, 26.0f, 8.0f, 8.0f, 4.0f);
        SolidBrush dotFill(Color(235, 128, 205, 255));
        graphics.FillPath(&dotFill, &dot);
    }
    // 拖动图标经过 Dock 时，由 Dock 自己把它画在最上面
    // （此时 Dock 已提到弹层之上，弹层那边不会再画这个图标）
    if (g_popupDragging && g_popupDragOverDock && g_popupDragSource >= 0 &&
        g_popupDragSource < static_cast<int>(g_dockPopupEntries.size())) {
        Bitmap* dragged = g_dockPopupEntries[g_popupDragSource].icon;
        if (dragged && g_popupDragDockX >= 0) {
            // g_popupDragDockX 是 Dock 客户区里的逻辑 x，这里按 Dock 客户区定位
            POINT cursor{};
            GetCursorPos(&cursor);
            POINT local = cursor;
            ScreenToClient(g_dock, &local);
            const REAL logicalX = static_cast<REAL>(UnscalePx(local.x));
            const REAL logicalY = static_cast<REAL>(UnscalePx(local.y));
            constexpr REAL dragSize = 64.0f;
            graphics.DrawImage(dragged,
                               RectF(logicalX - dragSize / 2.0f, logicalY - dragSize / 2.0f,
                                     dragSize, dragSize));
        }
    }
}

namespace {

std::wstring DeviceStatusText(const mi::DeviceEntry& device) {
    return mi::DescribeDevice(device);
}

// 一行设备：图标 + 名称 + 连接状态 + 电量（读不到时显示「—」）
void DrawDeviceRow(Graphics& graphics, REAL top, int kind, const wchar_t* label,
                   const mi::DeviceEntry& device) {
    const REAL centerY = top + 15.0f;
    DrawDeviceGlyph(graphics, kind, 35.0f, centerY, 18.0f, Color(238, 244, 248, 255));
    DrawText(graphics, label, 52.0f, top + 7.0f, 36.0f, 18.0f, 11.5f, ui::TextPrimary(),
             StringAlignmentNear);
    DrawText(graphics, device.name.empty() ? L"—" : device.name, 92.0f, top + 8.0f, 156.0f,
             16.0f, 9.5f, ui::TextTertiary(), StringAlignmentNear);
    DrawText(graphics, DeviceStatusText(device), 258.0f, top + 8.0f, 122.0f, 16.0f, 9.5f,
             ui::TextSecondary(), StringAlignmentFar);
    if (device.present && device.battery >= 0) {
        DrawBatteryStatus(graphics, 424.0f, centerY, device.battery, device.charging, true,
                          ui::TextPrimary());
    } else {
        DrawText(graphics, L"—", 396.0f, top + 8.0f, 28.0f, 16.0f, 10.5f,
                 ui::TextTertiary(), StringAlignmentFar);
    }
}

}  // namespace

// 灵动岛内容：收起态 / 展开态，以及 Morph 期间的错峰合成
void RenderIslandContent(Graphics& graphics, int width, int height, const GraphicsPath& capsule) {
    if ((!g_expanded && !g_islandAnimating) || IslandMorphProgress() < 0.08f) {
        // 收起态只留网络上下行：箭头固定在单元格左端，数值右对齐在等宽单元格里，
        // 速率位数变化时整行不会左右抖动；未连接网络时退化为单行居中提示。
        if (!g_hasNetworkAdapter) {
            DrawText(graphics, L"网络未连接", 16.0f, 0.0f,
                     static_cast<REAL>(width - 32), static_cast<REAL>(height), 12.5f,
                     Color(236, 214, 219, 228), StringAlignmentCenter);
        } else {
            constexpr REAL cellWidth = 96.0f;
            constexpr REAL cellGap = 8.0f;
            const REAL contentLeft =
                (static_cast<REAL>(width) - (cellWidth * 2.0f + cellGap)) / 2.0f;
            const REAL cellHeight = static_cast<REAL>(height);
            // 每列把"箭头+数值"当成一个整体居中，箭头和数字不会被拉开
            DrawText(graphics, L"↓ " + FormatNetworkRate(g_networkInPerSecond),
                     contentLeft, 0.0f, cellWidth, cellHeight, 12.5f,
                     Color(238, 228, 233, 241), StringAlignmentCenter);
            DrawText(graphics, L"↑ " + FormatNetworkRate(g_networkOutPerSecond),
                     contentLeft + cellWidth + cellGap, 0.0f, cellWidth, cellHeight, 12.5f,
                     Color(238, 228, 233, 241), StringAlignmentCenter);
        }
    } else {
        const REAL morphProgress = IslandMorphProgress();
        // 把展开态内容包成一个可绘制到任意目标（主画布或离屏层）的函数，
        // 动画期间先画到离屏层再带 alpha 合成，做出"盒子先张开、内容随后浮现"的错峰。
        auto drawIslandContent = [&](Graphics& canvasTarget) {
            Graphics& graphics = canvasTarget;
            DrawText(graphics, L"WinIsland", 16, 3, 170, 30, 15,
                     ui::TextPrimary(), StringAlignmentNear, true);
            DrawText(graphics, CurrentDate() + L"  " + CurrentTime(), 240, 3, 208, 30, 11.5f,
                     ui::TextSecondary(), StringAlignmentFar);

            // 分段控件：三等分铺满内容宽度，消除右侧空白；选中段只提亮，不再用蓝色药丸
            static constexpr wchar_t* tabs[] = { L"总览", L"剪贴板", L"设备" };
            constexpr REAL tabTrackX = 12.0f;
            constexpr REAL tabTrackY = 38.0f;
            constexpr REAL tabTrackW = 436.0f;
            constexpr REAL tabTrackH = 27.0f;
            constexpr REAL tabSegmentW = tabTrackW / 3.0f;
            GraphicsPath tabTrack;
            AddRoundRect(tabTrack, tabTrackX, tabTrackY, tabTrackW, tabTrackH, tabTrackH / 2.0f);
            SolidBrush tabTrackBrush(Color(22, 255, 255, 255));
            graphics.FillPath(&tabTrackBrush, &tabTrack);
            for (int i = 0; i < 3; ++i) {
                const REAL segmentX = tabTrackX + tabSegmentW * i;
                const bool selected = static_cast<int>(g_islandPage) == i;
                if (selected) {
                    GraphicsPath pill;
                    AddRoundRect(pill, segmentX + 3.0f, tabTrackY + 3.0f,
                                 tabSegmentW - 6.0f, tabTrackH - 6.0f, (tabTrackH - 6.0f) / 2.0f);
                    SolidBrush pillBrush(Color(48, 255, 255, 255));
                    graphics.FillPath(&pillBrush, &pill);
                }
                DrawText(graphics, tabs[i], segmentX, tabTrackY, tabSegmentW, tabTrackH, 11.5f,
                         selected ? ui::TextPrimary() : ui::TextTertiary(),
                         StringAlignmentCenter);
            }

            GraphicsPath playerCard;
            AddRoundRect(playerCard, 12.0f, 70.0f, 436.0f, 84.0f, 15.0f);
            SolidBrush playerBackground(Color(24, 255, 255, 255));
            graphics.FillPath(&playerBackground, &playerCard);
            GraphicsPath coverFrame;
            AddRoundRect(coverFrame, 22.0f, 80.0f, 64.0f, 64.0f, 11.0f);
            SolidBrush coverBackground(Color(40, 255, 255, 255));
            graphics.FillPath(&coverBackground, &coverFrame);
            if (g_albumArt) {
                graphics.DrawImage(g_albumArt, RectF(22.0f, 80.0f, 64.0f, 64.0f));
            } else {
                DrawText(graphics, L"♪", 22, 80, 64, 64, 26,
                         Color(190, 255, 255, 255), StringAlignmentCenter);
            }
            DrawText(graphics, g_trackTitle.empty() ? L"暂无正在播放的歌曲" : g_trackTitle,
                     98, 80, 248, 22, 13.5f, ui::TextPrimary(),
                     StringAlignmentNear, true);
            DrawText(graphics, !g_trackArtist.empty() ? g_trackArtist
                             : (g_trackTitle.empty() ? L"播放音乐后会自动显示播放器信息"
                                                     : L"播放器未提供歌手信息"),
                     98, 103, 248, 18, 11, Color(176, 240, 244, 250), StringAlignmentNear);
            DrawText(graphics, !g_trackAlbum.empty() ? g_trackAlbum
                             : (g_trackTitle.empty() ? L"等待播放器提供信息"
                                                     : (g_mediaPlaying ? L"正在播放" : L"已暂停")),
                     98, 122, 248, 16, 9.5f, Color(132, 232, 238, 246), StringAlignmentNear);
            DrawMediaControl(graphics, 360.0f, 112.0f, 0, false);
            DrawMediaControl(graphics, 395.0f, 112.0f, 1, g_mediaPlaying);
            DrawMediaControl(graphics, 430.0f, 112.0f, 2, false);

            if (g_islandPage == IslandPage::Player) {
                static const int logicalCores = [] {
                    SYSTEM_INFO info{};
                    GetSystemInfo(&info);
                    return static_cast<int>(info.dwNumberOfProcessors);
                }();
                DrawIslandCard(graphics, 12, 164, 138, 106, L"内存占用",
                               std::to_wstring(g_memory.dwMemoryLoad) + L"%",
                               MemoryDetailText(), static_cast<int>(g_memory.dwMemoryLoad));
                DrawIslandCard(graphics, 161, 164, 138, 106, L"CPU 占用",
                               std::to_wstring(g_cpuPercent) + L"%",
                               std::to_wstring(logicalCores) + L" 逻辑核", g_cpuPercent);
                std::wstring weatherText;
                {
                    std::lock_guard<std::mutex> lock(g_weatherMutex);
                    weatherText = g_weatherText;
                }
                // 天气串格式为 "城市  温度°  描述"，拆成主值和补充两行分别排版
                std::wstring city, temperature, description;
                size_t first = weatherText.find(L"  ");
                if (first != std::wstring::npos) {
                    size_t second = weatherText.find(L"  ", first + 2);
                    if (second != std::wstring::npos) {
                        city = weatherText.substr(0, first);
                        temperature = weatherText.substr(first + 2, second - first - 2);
                        description = weatherText.substr(second + 2);
                    }
                }
                std::wstring weatherDetail = description;
                if (!city.empty()) weatherDetail += L" · " + city;
                DrawIslandCard(graphics, 310, 164, 138, 106, L"天气",
                               temperature.empty() ? L"待更新" : temperature,
                               weatherDetail.empty() ? weatherText : weatherDetail, -1);
            } else if (g_islandPage == IslandPage::Clipboard) {
                GraphicsPath card;
                AddRoundRect(card, 12.0f, 164.0f, 436.0f, 106.0f, 14.0f);
                SolidBrush cardFill(Color(26, 255, 255, 255));
                graphics.FillPath(&cardFill, &card);
                DrawText(graphics, L"剪贴板（仅本机临时显示）", 25, 173, 300, 16, 10.5f,
                         Color(148, 255, 255, 255), StringAlignmentNear);
                DrawText(graphics, g_clipboardText.empty() ? L"剪贴板为空" : g_clipboardText,
                         25, 191, 298, 40, 12.5f, Color(238, 242, 246, 252), StringAlignmentNear,
                         false, true);
                DrawPillButton(graphics, 330.0f, 234.0f, 105.0f, 26.0f, L"复制当前内容");
            } else {
                GraphicsPath card;
                AddRoundRect(card, 12.0f, 164.0f, 436.0f, 106.0f, 14.0f);
                SolidBrush cardFill(Color(26, 255, 255, 255));
                graphics.FillPath(&cardFill, &card);
                for (int i = 0; i < 2; ++i) {
                    Pen separator(Color(20, 255, 255, 255), 1.0f);
                    const REAL y = 201.0f + static_cast<REAL>(i) * 30.0f;
                    graphics.DrawLine(&separator, 26.0f, y, 424.0f, y);
                }
                DrawDeviceRow(graphics, 171.0f, 0, L"鼠标", g_deviceMouse);
                DrawDeviceRow(graphics, 201.0f, 1, L"键盘", g_deviceKeyboard);
                DrawDeviceRow(graphics, 231.0f, 2, L"耳机", g_deviceHeadset);
            }
        };
        if (!g_islandAnimating) {
            drawIslandContent(graphics);
        } else {
            // 错峰：进度 45% 之前胶囊单独长大，之后内容淡入并上移 6px 归位
            const REAL alpha = std::clamp((morphProgress - 0.45f) / 0.55f, 0.0f, 1.0f);
            if (alpha > 0.02f) {
                Bitmap layer(width, height, PixelFormat32bppPARGB);
                {
                    Graphics layerGraphics(&layer);
                    layerGraphics.SetSmoothingMode(SmoothingModeAntiAlias);
                    layerGraphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                    layerGraphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                    layerGraphics.Clear(Color(0, 0, 0, 0));
                    drawIslandContent(layerGraphics);
                }
                ImageAttributes attributes;
                ColorMatrix matrix = {
                    alpha, 0.0f, 0.0f, 0.0f, 0.0f,
                    0.0f, alpha, 0.0f, 0.0f, 0.0f,
                    0.0f, 0.0f, alpha, 0.0f, 0.0f,
                    0.0f, 0.0f, 0.0f, alpha, 0.0f,
                    0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
                attributes.SetColorMatrix(&matrix, ColorMatrixFlagsDefault, ColorAdjustTypeBitmap);
                const REAL offsetY = (1.0f - alpha) * 6.0f;
                graphics.SetClip(&capsule, CombineModeIntersect);
                graphics.DrawImage(&layer, RectF(0.0f, offsetY, static_cast<REAL>(width),
                                                 static_cast<REAL>(height)),
                                   0.0f, 0.0f, static_cast<REAL>(width),
                                   static_cast<REAL>(height), UnitPixel, &attributes);
            }
        }
    }
}
