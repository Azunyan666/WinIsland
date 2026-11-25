#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "drawing.h"

#include "ui_theme.h"

#include <algorithm>
#include <cmath>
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

}  // namespace

void AddRoundRect(GraphicsPath& path, REAL x, REAL y, REAL width, REAL height, REAL radius) {
    const REAL d = radius * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + width - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + width - d, y + height - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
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
