#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "drawing.h"

#include "ui_theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

using namespace Gdiplus;

namespace {

// ---- 字体/格式缓存：DrawText 每帧被调用几十次，原来每次都要新建
// FontFamily/Font/SolidBrush/StringFormat，动画期间每秒上千次 GDI+ 对象创建。
// 字体只有少数几档字号+粗细，格式只有 alignment×wrap 四种组合，全部缓存起来。
struct TextStyleCache {
    std::map<int, std::unique_ptr<Font>> fonts;            // key = 字号*4 + 粗体位
    std::map<int, std::unique_ptr<StringFormat>> formats;  // key = alignment*2 + wrap
    std::unique_ptr<FontFamily> family;

    FontFamily* GetFamily() {
        if (!family) family = std::make_unique<FontFamily>(L"Segoe UI");
        return family.get();
    }

    Font* GetFont(REAL size, bool bold) {
        const int key = static_cast<int>(std::lround(size * 4.0f)) * 2 + (bold ? 1 : 0);
        auto found = fonts.find(key);
        if (found != fonts.end()) return found->second.get();
        auto font = std::make_unique<Font>(GetFamily(), size,
                                           bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        Font* raw = font.get();
        fonts.emplace(key, std::move(font));
        return raw;
    }

    StringFormat* GetFormat(StringAlignment alignment, bool wrap) {
        const int key = static_cast<int>(alignment) * 2 + (wrap ? 1 : 0);
        auto found = formats.find(key);
        if (found != formats.end()) return found->second.get();
        auto format = std::make_unique<StringFormat>();
        format->SetAlignment(alignment);
        format->SetLineAlignment(StringAlignmentCenter);
        format->SetTrimming(StringTrimmingEllipsisCharacter);
        // 默认单行：不关换行的话，长标题会折成第二行并压出边框
        if (!wrap) format->SetFormatFlags(StringFormatFlagsNoWrap);
        StringFormat* raw = format.get();
        formats.emplace(key, std::move(format));
        return raw;
    }

    void Clear() {
        fonts.clear();
        formats.clear();
        family.reset();
    }
};

TextStyleCache g_textCache;

// 山丘轮廓：两段贝塞尔从山脚升到峰顶再落回山脚，底部封口。
void AddHillPath(GraphicsPath& path, REAL left, REAL right, REAL baseY, REAL peakX,
                 REAL peakY) {
    const REAL width = right - left;
    path.AddBezier(PointF(left, baseY), PointF(left + width * 0.20f, baseY),
                   PointF(peakX - width * 0.22f, peakY), PointF(peakX, peakY));
    path.AddBezier(PointF(peakX, peakY), PointF(peakX + width * 0.22f, peakY),
                   PointF(right - width * 0.20f, baseY), PointF(right, baseY));
    path.AddLine(PointF(right, baseY), PointF(left, baseY));
    path.CloseFigure();
}

}  // namespace

void AddRoundRect(GraphicsPath& path, REAL x, REAL y, REAL width, REAL height, REAL radius) {
    const REAL d = radius * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + width - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + width - d, y + height - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

// 海蓝渐变圆角方块 + 青蓝前山、紫蓝后山与黄色落日（与 exe 图标同款）。
// 托盘、控制中心标题栏、使用说明和 Dock 入口都调用它，避免各处画得不一样。
void DrawBrandIcon(Graphics& graphics, REAL x, REAL y, REAL size) {
    if (size <= 0.5f) return;
    const GraphicsState state = graphics.Save();
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);

    GraphicsPath tile;
    AddRoundRect(tile, x, y, size, size, size * 0.225f);
    LinearGradientBrush background(RectF(x, y, size, size), Color(255, 61, 123, 255),
                                   Color(255, 15, 187, 216), LinearGradientModeVertical);
    background.SetGammaCorrection(TRUE);
    graphics.FillPath(&background, &tile);

    graphics.SetClip(&tile);
    LinearGradientBrush gloss(RectF(x, y, size, size * 0.55f), Color(40, 255, 255, 255),
                              Color(0, 255, 255, 255), LinearGradientModeVertical);
    graphics.FillRectangle(&gloss, RectF(x, y, size, size * 0.55f));
    LinearGradientBrush shade(RectF(x, y + size * 0.62f, size, size * 0.38f),
                              Color(0, 0, 0, 0), Color(30, 0, 0, 0),
                              LinearGradientModeVertical);
    graphics.FillRectangle(&shade, RectF(x, y + size * 0.62f, size, size * 0.38f));
    graphics.ResetClip();

    Pen edge(Color(26, 255, 255, 255), std::max(1.0f, size * 0.006f));
    graphics.DrawPath(&edge, &tile);

    const REAL cx = x + size * 0.5f;
    const REAL cy = y + size * 0.5f;

    // 落日：小尺寸下光晕会糊成一圈，只在 24px 以上铺一层柔光
    const REAL sunD = size * 0.085f;
    const REAL sunX = cx + size * 0.19f;
    const REAL sunY = cy - size * 0.16f;
    if (size >= 24.0f) {
        const REAL haloD = sunD * 1.9f;
        SolidBrush halo(Color(40, 255, 208, 47));
        graphics.FillEllipse(&halo, sunX - haloD / 2.0f, sunY - haloD / 2.0f, haloD, haloD);
    }
    SolidBrush sun(Color(255, 255, 208, 47));
    graphics.FillEllipse(&sun, sunX - sunD / 2.0f, sunY - sunD / 2.0f, sunD, sunD);

    const REAL ground = cy + size * 0.10f;

    GraphicsPath back;
    AddHillPath(back, cx - size * 0.0244f, cx + size * 0.3294f, ground,
                cx + size * 0.1586f, ground - size * 0.1159f);
    LinearGradientBrush backFill(RectF(cx - size * 0.0244f, ground - size * 0.1159f,
                                       size * 0.3904f, size * 0.1159f),
                                 Color(255, 106, 76, 255), Color(255, 58, 43, 184),
                                 LinearGradientModeVertical);
    backFill.SetGammaCorrection(TRUE);
    graphics.FillPath(&backFill, &back);

    GraphicsPath front;
    AddHillPath(front, cx - size * 0.3294f, cx + size * 0.061f, ground,
                cx - size * 0.1342f, ground - size * 0.2318f);
    LinearGradientBrush frontFill(RectF(cx - size * 0.3294f, ground - size * 0.2318f,
                                        size * 0.3904f, size * 0.2318f),
                                  Color(255, 0, 196, 255), Color(255, 42, 107, 255),
                                  LinearGradientModeVertical);
    frontFill.SetGammaCorrection(TRUE);
    graphics.FillPath(&frontFill, &front);

    Pen water(Color(110, 255, 255, 255), std::max(1.0f, size * 0.011f));
    water.SetStartCap(LineCapRound);
    water.SetEndCap(LineCapRound);
    graphics.DrawLine(&water, cx - size * 0.355f, ground + size * 0.065f,
                      cx + size * 0.355f, ground + size * 0.065f);

    Pen ripples(Color(60, 255, 255, 255), std::max(1.0f, size * 0.008f));
    ripples.SetStartCap(LineCapRound);
    ripples.SetEndCap(LineCapRound);
    graphics.DrawLine(&ripples, cx - size * 0.235f, ground + size * 0.105f,
                      cx + size * 0.235f, ground + size * 0.105f);

    graphics.Restore(state);
}

void DrawText(Graphics& graphics, const std::wstring& text, REAL x, REAL y, REAL width,
              REAL height, REAL size, Color color, StringAlignment alignment,
              bool bold, bool wrap) {
    Font* font = g_textCache.GetFont(size, bold);
    StringFormat* format = g_textCache.GetFormat(alignment, wrap);
    if (!font || !format) return;
    SolidBrush brush(color);
    RectF bounds(x, y, width, height);
    graphics.DrawString(text.c_str(), static_cast<INT>(text.size()), font, bounds, format, &brush);
}

void ClearTextCache() {
    g_textCache.Clear();
}

REAL MeasureTextWidth(Graphics& graphics, const std::wstring& text, REAL size, bool bold) {
    Font* font = g_textCache.GetFont(size, bold);
    if (!font || text.empty()) return 0;
    StringFormat format{StringFormat::GenericTypographic()};
    format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsNoWrap |
                          StringFormatFlagsMeasureTrailingSpaces);
    RectF bounds;
    graphics.MeasureString(text.c_str(), static_cast<INT>(text.size()), font,
                           PointF(0, 0), &format, &bounds);
    return bounds.Width;
}

// 按文字轮廓的墨迹包围盒居中。数字 1 位 / 2 位 / 3 位的字宽和左右边距不同，
// 数字“1”还有很宽的左侧留白，按字宽居中会让整体看起来偏右；用墨迹包围盒
// 才能真正居中，且对任意位数都适用。
void DrawTextInkCentered(Graphics& graphics, const std::wstring& text, REAL size,
                         bool bold, Color color, REAL centerX, REAL centerY) {
    Font* font = g_textCache.GetFont(size, bold);
    if (!font || text.empty()) return;
    FontFamily family;
    if (font->GetFamily(&family) != Ok) return;
    StringFormat format{StringFormat::GenericTypographic()};
    GraphicsPath probe;
    if (probe.AddString(text.c_str(), static_cast<INT>(text.size()), &family,
                        font->GetStyle(), font->GetSize(), PointF(0, 0),
                        &format) != Ok) {
        return;
    }
    RectF bounds;
    if (probe.GetBounds(&bounds) != Ok || bounds.Width <= 0) return;
    const REAL x = centerX - (bounds.X + bounds.Width / 2.0f);
    const REAL y = centerY - (bounds.Y + bounds.Height / 2.0f);
    GraphicsPath placed;
    if (placed.AddString(text.c_str(), static_cast<INT>(text.size()), &family,
                         font->GetStyle(), font->GetSize(), PointF(x, y),
                         &format) != Ok) {
        return;
    }
    SolidBrush brush(color);
    graphics.FillPath(&brush, &placed);
}

REAL BatteryStatusWidth(bool charging) {
    constexpr REAL bodyW = 34.0f;
    constexpr REAL nubW = 2.6f;
    constexpr REAL boltGap = 3.0f;
    constexpr REAL boltW = 8.0f;
    return bodyW + 1.0f + nubW + (charging ? boltGap + boltW : 0.0f);
}

void DrawBatteryStatus(Graphics& graphics, REAL right, REAL centerY, int percent,
                       bool charging, bool hasBattery) {
    const REAL bodyW = 34.0f;
    const REAL bodyH = 16.0f;
    const REAL nubW = 2.6f;
    const REAL nubH = 6.5f;
    const REAL boltGap = 3.0f;
    const REAL boltW = 8.0f;
    const REAL boltH = 17.0f;
    const REAL totalW = BatteryStatusWidth(charging);
    const REAL bodyX = right - totalW;
    const REAL bodyY = centerY - bodyH / 2.0f;

    if (percent > 100) percent = 100;
    if (percent < 0) percent = 0;

    // 电池壳：内部整块浅色填充，数字直接画在电池里（对齐参考图）
    GraphicsPath body;
    AddRoundRect(body, bodyX, bodyY, bodyW, bodyH, 4.0f);
    const Color fill = charging ? Color(52, 120, 226, 160)
                                : Color(hasBattery ? 46 : 30, 255, 255, 255);
    SolidBrush fillBrush(fill);
    graphics.FillPath(&fillBrush, &body);
    Pen outline(ui::TextPrimary(), 1.6f);
    graphics.DrawPath(&outline, &body);

    // 正极触点
    GraphicsPath nub;
    AddRoundRect(nub, bodyX + bodyW + 0.8f, centerY - nubH / 2.0f, nubW, nubH, 1.2f);
    SolidBrush nubBrush(Color(232, 248, 250, 252));
    graphics.FillPath(&nubBrush, &nub);

    if (hasBattery) {
        wchar_t digits[8]{};
        swprintf_s(digits, L"%d", percent);
        Color digitColor = ui::TextPrimary();
        if (!charging) {
            if (percent <= 10) digitColor = Color(255, 255, 118, 104);
            else if (percent <= 20) digitColor = Color(255, 255, 192, 92);
        }
        // 按墨迹居中：1、2、3 位数都落在电池壳的正中
        DrawTextInkCentered(graphics, digits, 12.0f, true, digitColor,
                            bodyX + bodyW / 2.0f, centerY);
    }

    if (charging) {
        const REAL boltX = bodyX + bodyW + 1.0f + nubW + boltGap;
        const REAL boltY = centerY - boltH / 2.0f;
        const PointF shape[] = {
            PointF(boltX + boltW * 0.52f, boltY),
            PointF(boltX + boltW * 0.03f, boltY + boltH * 0.58f),
            PointF(boltX + boltW * 0.40f, boltY + boltH * 0.58f),
            PointF(boltX + boltW * 0.30f, boltY + boltH),
            PointF(boltX + boltW * 0.97f, boltY + boltH * 0.40f),
            PointF(boltX + boltW * 0.58f, boltY + boltH * 0.40f),
        };
        GraphicsPath bolt;
        bolt.AddPolygon(shape, 6);
        SolidBrush boltBrush(Color(255, 76, 217, 100));
        graphics.FillPath(&boltBrush, &bolt);
    }
}

// 设备页的小图标：用线条画，和电池、播放控件保持同一套视觉语言。
// kind: 0 鼠标 / 1 键盘 / 2 耳机
void DrawDeviceGlyph(Graphics& graphics, int kind, REAL centerX, REAL centerY, REAL size,
                     Color color) {
    const REAL scale = size / 18.0f;
    const REAL left = centerX - size / 2.0f;
    const REAL top = centerY - size / 2.0f;
    Pen pen(color, 1.4f * scale);
    pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    SolidBrush brush(color);
    if (kind == 0) {
        GraphicsPath body;
        AddRoundRect(body, left + 4.0f * scale, top + 1.0f * scale, 10.0f * scale,
                     16.0f * scale, 5.0f * scale);
        graphics.DrawPath(&pen, &body);
        graphics.DrawLine(&pen, centerX, top + 1.6f * scale, centerX, top + 6.2f * scale);
    } else if (kind == 1) {
        GraphicsPath body;
        AddRoundRect(body, left, top + 3.5f * scale, size, 11.0f * scale, 2.6f * scale);
        graphics.DrawPath(&pen, &body);
        for (int i = 0; i < 4; ++i) {
            const REAL x = left + 3.2f * scale + static_cast<REAL>(i) * 3.7f * scale;
            graphics.FillRectangle(&brush, RectF(x, top + 6.6f * scale, 1.8f * scale,
                                                1.8f * scale));
        }
        graphics.FillRectangle(&brush, RectF(left + 4.4f * scale, top + 10.8f * scale,
                                             9.2f * scale, 1.7f * scale));
    } else {
        GraphicsPath band;
        band.AddArc(left + 1.0f * scale, top + 0.6f * scale, 16.0f * scale, 16.0f * scale,
                    180.0f, 180.0f);
        graphics.DrawPath(&pen, &band);
        GraphicsPath leftCup;
        AddRoundRect(leftCup, left + 0.8f * scale, top + 8.8f * scale, 4.2f * scale,
                     7.4f * scale, 2.0f * scale);
        graphics.FillPath(&brush, &leftCup);
        GraphicsPath rightCup;
        AddRoundRect(rightCup, left + 13.0f * scale, top + 8.8f * scale, 4.2f * scale,
                     7.4f * scale, 2.0f * scale);
        graphics.FillPath(&brush, &rightCup);
    }
}

void DrawWindowsLogo(Graphics& graphics, REAL x, REAL y, REAL size, Color color) {
    const REAL gap = 2.0f;
    const REAL pane = (size - gap) / 2.0f;
    SolidBrush brush(color);
    graphics.FillRectangle(&brush, x, y, pane, pane);
    graphics.FillRectangle(&brush, x + pane + gap, y, pane, pane);
    graphics.FillRectangle(&brush, x, y + pane + gap, pane, pane);
    graphics.FillRectangle(&brush, x + pane + gap, y + pane + gap, pane, pane);
}

// 岛内统一卡片：标题 / 大号主值 / 小号补充，可选一条进度条。
// 三张卡共用同一套层级与配色，靠字号和透明度区分，不再一卡一色。
void DrawIslandCard(Graphics& graphics, REAL x, REAL y, REAL width, REAL height,
                    const std::wstring& title, const std::wstring& value,
                    const std::wstring& detail, int progress) {
    GraphicsPath card;
    AddRoundRect(card, x, y, width, height, 14.0f);
    SolidBrush background(Color(26, 255, 255, 255));
    graphics.FillPath(&background, &card);

    DrawText(graphics, title, x + 13, y + 9, width - 26, 16, 10.5f,
             Color(148, 255, 255, 255), StringAlignmentNear);
    DrawText(graphics, value, x + 13, y + 27, width - 26, 30, 20,
             ui::TextPrimary(), StringAlignmentNear, true);
    if (!detail.empty()) {
        DrawText(graphics, detail, x + 13, y + 59, width - 26, 15, 10.5f,
                 Color(140, 236, 242, 248), StringAlignmentNear);
    }
    if (progress >= 0) {
        const REAL barY = y + height - 15.0f;
        GraphicsPath track;
        AddRoundRect(track, x + 13, barY, width - 26, 4.0f, 2.0f);
        SolidBrush trackBrush(Color(30, 255, 255, 255));
        graphics.FillPath(&trackBrush, &track);
        const int percent = std::clamp(progress, 0, 100);
        if (percent > 0) {
            const REAL fillWidth = std::max(4.0f, (width - 26) * percent / 100.0f);
            GraphicsPath bar;
            AddRoundRect(bar, x + 13, barY, fillWidth, 4.0f, 2.0f);
            SolidBrush fillBrush(Color(220, 137, 170, 255));
            graphics.FillPath(&fillBrush, &bar);
        }
    }
}

// 胶囊按钮：岛内"复制当前内容""打开临时文件夹"这类动作统一成这个形状
void DrawPillButton(Graphics& graphics, REAL x, REAL y, REAL width, REAL height,
                    const std::wstring& label) {
    GraphicsPath pill;
    AddRoundRect(pill, x, y, width, height, height / 2.0f);
    SolidBrush fill(Color(34, 255, 255, 255));
    graphics.FillPath(&fill, &pill);
    DrawText(graphics, label, x, y, width, height, 10.5f,
             Color(238, 246, 250, 255), StringAlignmentCenter);
}

// Dock 悬停气泡：应用图标和右侧固定项共用同一个画法（原来有两份一模一样的代码）。
// 宽度按文字实测宽度自适应，长应用名不会再被折成两行压到图标上。
void DrawDockTooltip(Graphics& graphics, REAL centerX, const std::wstring& text) {
    constexpr REAL tooltipHeight = 22.0f;
    FontFamily family(L"Segoe UI");
    Font font(&family, ui::TextSmall, FontStyleRegular, UnitPixel);
    StringFormat measureFormat;
    measureFormat.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    RectF measured;
    graphics.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font,
                           RectF(0.0f, 0.0f, 1000.0f, tooltipHeight), &measureFormat, &measured);
    const REAL tooltipWidth = std::clamp(measured.Width + 26.0f, 78.0f, 260.0f);

    GraphicsPath pill;
    AddRoundRect(pill, centerX - tooltipWidth / 2.0f, 0.0f,
                 tooltipWidth, tooltipHeight, tooltipHeight / 2.0f);
    SolidBrush fill(Color(198, 20, 24, 32));
    graphics.FillPath(&fill, &pill);
    DrawText(graphics, text, centerX - tooltipWidth / 2.0f + 8.0f, 0.0f,
             tooltipWidth - 16.0f, tooltipHeight, ui::TextSmall, ui::TextPrimary(),
             StringAlignmentCenter);
}

// 用路径画播放控件，替掉 "|◀ ▶ ▶|" 这种字形拼出来的假图标。kind: 0 上一首 / 1 播放暂停 / 2 下一首
void DrawMediaControl(Graphics& graphics, REAL centerX, REAL centerY, int kind, bool playing) {
    SolidBrush ink(Color(246, 252, 254, 255));
    if (kind == 1) {
        if (playing) {
            GraphicsPath left;
            AddRoundRect(left, centerX - 6.0f, centerY - 8.0f, 4.0f, 16.0f, 1.5f);
            graphics.FillPath(&ink, &left);
            GraphicsPath right;
            AddRoundRect(right, centerX + 2.0f, centerY - 8.0f, 4.0f, 16.0f, 1.5f);
            graphics.FillPath(&ink, &right);
        } else {
            PointF points[3]{
                PointF(centerX + 5.5f, centerY),
                PointF(centerX - 5.5f, centerY - 8.0f),
                PointF(centerX - 5.5f, centerY + 8.0f)};
            GraphicsPath triangle;
            triangle.AddPolygon(points, 3);
            graphics.FillPath(&ink, &triangle);
        }
        return;
    }
    const REAL direction = kind == 0 ? -1.0f : 1.0f;
    const REAL tipX = centerX + direction * 5.5f;
    const REAL baseX = centerX - direction * 6.0f;
    PointF points[3]{
        PointF(tipX, centerY),
        PointF(baseX, centerY - 7.5f),
        PointF(baseX, centerY + 7.5f)};
    GraphicsPath triangle;
    triangle.AddPolygon(points, 3);
    graphics.FillPath(&ink, &triangle);
    GraphicsPath stop;
    AddRoundRect(stop, direction > 0 ? centerX + 5.5f : centerX - 8.0f,
                 centerY - 7.0f, 2.5f, 14.0f, 1.0f);
    graphics.FillPath(&ink, &stop);
}

void DrawPopupBitmapFit(Graphics& graphics, Bitmap* bitmap, const RectF& bounds) {
    if (!bitmap || bitmap->GetLastStatus() != Ok || bitmap->GetWidth() == 0 ||
        bitmap->GetHeight() == 0) return;
    const REAL scale = std::min(bounds.Width / static_cast<REAL>(bitmap->GetWidth()),
                                bounds.Height / static_cast<REAL>(bitmap->GetHeight()));
    const REAL width = bitmap->GetWidth() * scale;
    const REAL height = bitmap->GetHeight() * scale;
    graphics.DrawImage(bitmap, RectF(bounds.X + (bounds.Width - width) / 2.0f,
                                     bounds.Y + (bounds.Height - height) / 2.0f,
                                     width, height));
}
