// 内置「使用说明」窗口：读取 README.md，解析成带层级的文档，
// 用自绘界面按 Miro 设计系统展示（白色画布 / 亮黄点缀 / 黑色胶囊导航）。
// 布局全部以逻辑像素书写，绘制时乘以 g_uiScale。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include "help.h"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

#include "drawing.h"
#include "miro_theme.h"
#include "render_state.h"

// 定义在 WinIsland.cpp：程序所在目录（带结尾反斜杠）
std::wstring ExecutableDirectory();

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")

using namespace Gdiplus;
using namespace miro;

namespace {

// ---------------------------------------------------------------- 设计令牌
// 颜色取自 miro_theme.h（Miro 设计系统），使用说明与控制中心共用同一套色值。

// 逻辑像素 → 物理像素的浮点换算
REAL S(REAL logical) { return logical * g_uiScale; }

// ---------------------------------------------------------------- 文档模型
enum class BlockType { Hero, H2, H3, Para, Bullet, Code, Table };

struct Run {
    std::wstring text;
    int style = 0;  // 0 常规 / 1 粗体 / 2 行内代码
};

struct Block {
    BlockType type = BlockType::Para;
    std::wstring text;                              // 标题（已去掉标记）
    std::vector<Run> runs;                          // 段落 / 列表
    std::vector<std::wstring> code;                 // 代码块原始行
    std::vector<std::vector<std::wstring>> rows;    // 表格（首行为表头）
    int section = -1;
};

struct Seg {
    std::wstring text;
    int style = 0;
    REAL x = 0;
    REAL y = 0;
    REAL w = 0;
};

struct Line {
    REAL y = 0;
    REAL h = 0;
    std::vector<Seg> segs;
};

struct Row {
    REAL y = 0;
    REAL h = 0;
    std::vector<std::vector<Seg>> cells;
};

struct Item {
    BlockType type = BlockType::Para;
    REAL y = 0;
    REAL h = 0;
    std::vector<Line> lines;
    std::vector<std::wstring> codeLines;
    std::vector<Row> rows;
    std::vector<REAL> colX;
    std::vector<REAL> colW;
    int section = -1;
};

struct Fonts {
    Font* hero = nullptr;        // heading-3 28 / 粗
    Font* h2 = nullptr;          // heading-4 22 / 粗
    Font* h3 = nullptr;          // heading-5 18 / 粗
    Font* body = nullptr;        // body-sm 14
    Font* bodyBold = nullptr;    // body-sm 14 / 粗
    Font* mono = nullptr;        // 行内代码 12 等宽
    Font* codeBlock = nullptr;   // 代码块 13 等宽
    Font* nav = nullptr;         // 侧边导航 14
    Font* micro = nullptr;       // 11 / 粗（分组标题）
    Font* caption = nullptr;     // 12
    Font* table = nullptr;       // 13
    Font* tableBold = nullptr;   // 13 / 粗

    bool ready = false;

    void Clear() {
        Font* all[] = {hero, h2, h3, body, bodyBold, mono, codeBlock,
                       nav, micro, caption, table, tableBold};
        for (Font* font : all) delete font;
        hero = h2 = h3 = body = bodyBold = mono = codeBlock = nullptr;
        nav = micro = caption = table = tableBold = nullptr;
        ready = false;
    }
};

struct State {
    HWND window = nullptr;
    Fonts fonts;
    std::vector<Block> blocks;
    std::vector<Item> items;
    std::vector<std::wstring> sections;
    std::vector<REAL> sectionOffsets;
    std::vector<RECT> navRects;
    RECT closeRect{};
    RECT thumbRect{};

    int clientW = 0;
    int clientH = 0;
    int contentX = 0;
    int contentW = 0;
    int viewTop = 0;
    REAL contentH = 0;
    int scroll = 0;
    int maxScroll = 0;
    bool layoutValid = false;

    bool showScrollbar = false;
    int trackTop = 0;
    int trackBottom = 0;
    int thumbTall = 0;

    bool draggingThumb = false;
    int dragStartY = 0;
    int dragStartScroll = 0;
    REAL dragStartThumbY = 0;

    int hoverNav = -1;
    bool hoverClose = false;
    bool hoverThumb = false;
    bool trackingMouse = false;
    int activeNav = -1;

    int wheelAcc = 0;
};

State g_help;

// ---------------------------------------------------------------- 字符串
bool StartsWith(const std::wstring& text, const wchar_t* prefix) {
    const size_t length = wcslen(prefix);
    return text.size() >= length && text.compare(0, length, prefix) == 0;
}

std::wstring Trim(const std::wstring& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::iswspace(text[begin])) ++begin;
    while (end > begin && std::iswspace(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

bool IsBlank(const std::wstring& text) {
    for (const wchar_t ch : text) {
        if (!std::iswspace(ch)) return false;
    }
    return true;
}

bool IsCjk(wchar_t ch) {
    return (ch >= 0x2E80 && ch <= 0xA4CF) || (ch >= 0xAC00 && ch <= 0xD7A3) ||
           (ch >= 0xF900 && ch <= 0xFAFF) || (ch >= 0xFE30 && ch <= 0xFE4F) ||
           (ch >= 0xFF00 && ch <= 0xFFEF);
}

// 去掉 ** 与 ` 标记，供标题 / 表格单元格使用
std::wstring StripMarkers(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t ch = text[i];
        if (ch == L'`') continue;
        if (ch == L'*' && i + 1 < text.size() && text[i + 1] == L'*') {
            ++i;
            continue;
        }
        out.push_back(ch);
    }
    return out;
}

bool IsTableSeparator(const std::vector<std::wstring>& cells) {
    bool any = false;
    for (const std::wstring& cell : cells) {
        const std::wstring trimmed = Trim(cell);
        if (trimmed.empty()) continue;
        any = true;
        for (const wchar_t ch : trimmed) {
            if (ch != L'-' && ch != L':' && ch != L' ') return false;
        }
    }
    return any;
}

std::vector<std::wstring> SplitTableRow(const std::wstring& line) {
    std::wstring body = Trim(line);
    if (!body.empty() && body.front() == L'|') body.erase(body.begin());
    if (!body.empty() && body.back() == L'|') body.pop_back();
    std::vector<std::wstring> cells;
    std::wstring cell;
    for (const wchar_t ch : body) {
        if (ch == L'|') {
            cells.push_back(Trim(cell));
            cell.clear();
        } else {
            cell.push_back(ch);
        }
    }
    cells.push_back(Trim(cell));
    return cells;
}

std::vector<Run> ParseInline(const std::wstring& text) {
    std::vector<Run> runs;
    std::wstring current;
    bool bold = false;
    bool code = false;
    auto style = [&]() { return code ? 2 : (bold ? 1 : 0); };
    auto flush = [&]() {
        if (!current.empty()) {
            runs.push_back({current, style()});
            current.clear();
        }
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t ch = text[i];
        if (ch == L'`') {
            flush();
            code = !code;
            continue;
        }
        if (!code && ch == L'*' && i + 1 < text.size() && text[i + 1] == L'*') {
            flush();
            bold = !bold;
            ++i;
            continue;
        }
        if (!code && ch == L'*') continue;
        current.push_back(ch);
    }
    flush();
    return runs;
}

// ---------------------------------------------------------------- 解析 README
std::wstring ReadReadmeText() {
    const std::wstring directory = ExecutableDirectory();
    if (directory.empty()) return L"";
    const std::wstring path = directory + L"README.md";
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || !file) {
        return L"未找到使用说明文件：\n" + path +
               L"\n请确认 README.md 与 WinIsland.exe 放在同一目录。";
    }
    std::string raw;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (size > 0) {
        raw.resize(static_cast<size_t>(size));
        raw.resize(fread(raw.data(), 1, raw.size(), file));
    }
    fclose(file);
    if (raw.empty()) return L"使用说明文件为空。";

    std::wstring text;
    const int length = MultiByteToWideChar(CP_UTF8, 0, raw.c_str(),
                                           static_cast<int>(raw.size()), nullptr, 0);
    if (length > 0) {
        text.resize(static_cast<size_t>(length));
        MultiByteToWideChar(CP_UTF8, 0, raw.c_str(), static_cast<int>(raw.size()),
                            text.data(), length);
    }
    return text;
}

void ParseMarkdown(const std::wstring& text, std::vector<Block>& blocks,
                   std::vector<std::wstring>& sections) {
    std::vector<std::wstring> lines;
    std::wstring line;
    for (const wchar_t ch : text) {
        if (ch == L'\r') continue;
        if (ch == L'\n') {
            lines.push_back(line);
            line.clear();
        } else {
            line.push_back(ch);
        }
    }
    if (!line.empty()) lines.push_back(line);

    int currentSection = -1;
    std::wstring paragraph;
    auto flushParagraph = [&]() {
        if (paragraph.empty()) return;
        Block block;
        block.type = BlockType::Para;
        block.runs = ParseInline(paragraph);
        block.section = currentSection;
        blocks.push_back(std::move(block));
        paragraph.clear();
    };

    size_t i = 0;
    while (i < lines.size()) {
        const std::wstring trimmed = Trim(lines[i]);

        if (StartsWith(trimmed, L"```")) {
            flushParagraph();
            ++i;
            Block block;
            block.type = BlockType::Code;
            while (i < lines.size() && !StartsWith(Trim(lines[i]), L"```")) {
                block.code.push_back(lines[i]);
                ++i;
            }
            if (i < lines.size()) ++i;
            block.section = currentSection;
            blocks.push_back(std::move(block));
            continue;
        }

        size_t hashes = 0;
        while (hashes < trimmed.size() && trimmed[hashes] == L'#') ++hashes;
        if (hashes >= 1 && hashes <= 6 && hashes < trimmed.size() &&
            trimmed[hashes] == L' ') {
            flushParagraph();
            const std::wstring title = StripMarkers(Trim(trimmed.substr(hashes + 1)));
            const int level = static_cast<int>(std::min<size_t>(hashes, 3));
            if (level == 1) {
                // 一级标题由窗口头部与首屏标题承担，正文里不再重复
            } else {
                Block block;
                block.type = level == 2 ? BlockType::H2 : BlockType::H3;
                block.text = title;
                if (level == 2) {
                    sections.push_back(title);
                    currentSection = static_cast<int>(sections.size()) - 1;
                }
                block.section = currentSection;
                blocks.push_back(std::move(block));
            }
            ++i;
            continue;
        }

        if (StartsWith(trimmed, L"|")) {
            flushParagraph();
            Block block;
            block.type = BlockType::Table;
            while (i < lines.size() && StartsWith(Trim(lines[i]), L"|")) {
                std::vector<std::wstring> cells = SplitTableRow(lines[i]);
                if (!IsTableSeparator(cells)) {
                    block.rows.push_back(std::move(cells));
                }
                ++i;
            }
            block.section = currentSection;
            if (!block.rows.empty()) blocks.push_back(std::move(block));
            continue;
        }

        if (StartsWith(trimmed, L"- ") || StartsWith(trimmed, L"* ") ||
            StartsWith(trimmed, L"• ")) {
            flushParagraph();
            Block block;
            block.type = BlockType::Bullet;
            block.runs = ParseInline(Trim(trimmed.substr(2)));
            block.section = currentSection;
            blocks.push_back(std::move(block));
            ++i;
            continue;
        }

        if (IsBlank(trimmed)) {
            flushParagraph();
            ++i;
            continue;
        }

        if (!paragraph.empty()) {
            const wchar_t last = paragraph.back();
            const wchar_t first = trimmed.front();
            if (!IsCjk(last) && !IsCjk(first)) paragraph.push_back(L' ');
        }
        paragraph += trimmed;
        ++i;
    }
    flushParagraph();
}

// ---------------------------------------------------------------- 字体
Font* MakeFont(const wchar_t* family, REAL px, bool bold) {
    FontFamily fontFamily(family);
    if (!fontFamily.IsAvailable()) {
        FontFamily fallback(L"Segoe UI");
        if (fallback.IsAvailable()) {
            return new Font(&fallback, px, bold ? FontStyleBold : FontStyleRegular,
                            UnitPixel);
        }
        return new Font(FontFamily::GenericSansSerif(), px,
                        bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    }
    return new Font(&fontFamily, px, bold ? FontStyleBold : FontStyleRegular,
                    UnitPixel);
}

const wchar_t* BodyFamily() {
    FontFamily yaheiUi(L"Microsoft YaHei UI");
    if (yaheiUi.IsAvailable()) return L"Microsoft YaHei UI";
    FontFamily yahei(L"Microsoft YaHei");
    if (yahei.IsAvailable()) return L"Microsoft YaHei";
    return L"Segoe UI";
}

const wchar_t* MonoFamily() {
    const wchar_t* candidates[] = {L"Cascadia Mono", L"Consolas", L"Courier New"};
    for (const wchar_t* name : candidates) {
        FontFamily family(name);
        if (family.IsAvailable()) return name;
    }
    return L"Courier New";
}

void BuildFonts(Fonts& fonts) {
    fonts.Clear();
    const REAL scale = g_uiScale;
    const wchar_t* body = BodyFamily();
    const wchar_t* mono = MonoFamily();
    fonts.hero = MakeFont(body, 28 * scale, true);
    fonts.h2 = MakeFont(body, 22 * scale, true);
    fonts.h3 = MakeFont(body, 18 * scale, true);
    fonts.body = MakeFont(body, 14 * scale, false);
    fonts.bodyBold = MakeFont(body, 14 * scale, true);
    fonts.mono = MakeFont(mono, 12 * scale, false);
    fonts.codeBlock = MakeFont(mono, 13 * scale, false);
    fonts.nav = MakeFont(body, 14 * scale, false);
    fonts.micro = MakeFont(body, 11 * scale, true);
    fonts.caption = MakeFont(body, 12 * scale, false);
    fonts.table = MakeFont(body, 13 * scale, false);
    fonts.tableBold = MakeFont(body, 13 * scale, true);
    fonts.ready = true;
}

// ---------------------------------------------------------------- 文本排版
struct TextStyle {
    Font* normal = nullptr;
    Font* bold = nullptr;
    Font* mono = nullptr;
    REAL lineHeight = 0;
};

REAL Measure(Graphics& graphics, const std::wstring& text, Font* font) {
    if (text.empty()) return 0;
    StringFormat format{StringFormat::GenericTypographic()};
    format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces |
                          StringFormatFlagsNoWrap);
    RectF bounds;
    graphics.MeasureString(text.c_str(), static_cast<INT>(text.size()), font,
                           PointF(0, 0), &format, &bounds);
    return bounds.Width;
}

void DrawRun(Graphics& graphics, const std::wstring& text, Font* font, Color color,
             REAL x, REAL y) {
    if (text.empty()) return;
    StringFormat format{StringFormat::GenericTypographic()};
    format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsNoWrap);
    SolidBrush brush(color);
    graphics.DrawString(text.c_str(), static_cast<INT>(text.size()), font,
                        PointF(x, y), &format, &brush);
}

struct Piece {
    std::wstring text;
    int style = 0;
    REAL w = 0;
};

void BuildPieces(Graphics& graphics, const std::vector<Run>& runs, const TextStyle& style,
                 std::vector<Piece>& pieces) {
    for (const Run& run : runs) {
        if (run.style == 2) {
            Piece piece;
            piece.text = run.text;
            piece.style = 2;
            piece.w = Measure(graphics, run.text, style.mono);
            pieces.push_back(std::move(piece));
            continue;
        }
        std::wstring word;
        auto flush = [&]() {
            if (word.empty()) return;
            Piece piece;
            piece.text = word;
            piece.style = run.style;
            piece.w = Measure(graphics, word, run.style == 1 ? style.bold : style.normal);
            pieces.push_back(std::move(piece));
            word.clear();
        };
        for (const wchar_t ch : run.text) {
            if (ch == L' ') {
                word.push_back(ch);
                flush();
            } else if (IsCjk(ch)) {
                flush();
                std::wstring single(1, ch);
                Piece piece;
                piece.text = single;
                piece.style = run.style;
                piece.w = Measure(graphics, single,
                                  run.style == 1 ? style.bold : style.normal);
                pieces.push_back(std::move(piece));
            } else {
                word.push_back(ch);
            }
        }
        flush();
    }
}

std::vector<Line> WrapPieces(Graphics& graphics, const std::vector<Piece>& pieces,
                             REAL maxWidth, REAL lineHeight, REAL x, REAL y,
                             const TextStyle& text) {
    std::vector<Line> lines;
    lines.emplace_back();
    lines.back().y = y;
    lines.back().h = lineHeight;
    REAL cursor = 0;
    for (const Piece& piece : pieces) {
        if (cursor > 0 && cursor + piece.w > maxWidth) {
            Line next;
            next.y = y + static_cast<REAL>(lines.size()) * lineHeight;
            next.h = lineHeight;
            lines.push_back(std::move(next));
            cursor = 0;
        }
        Seg seg;
        seg.text = piece.text;
        seg.style = piece.style;
        seg.x = x + cursor;
        seg.y = lines.back().y;
        seg.w = piece.w;
        lines.back().segs.push_back(std::move(seg));
        cursor += piece.w;
    }

    // 逐字测量会累积误差；把相邻的同样式片段合并后整体绘制，字距才均匀
    auto pickFont = [&](int style) -> Font* {
        if (style == 2) return text.mono;
        if (style == 1) return text.bold;
        return text.normal;
    };
    for (Line& line : lines) {
        if (line.segs.empty()) continue;
        std::vector<Seg> merged;
        for (Seg& seg : line.segs) {
            if (!merged.empty() && merged.back().style == seg.style) {
                merged.back().text += seg.text;
            } else {
                merged.push_back(std::move(seg));
            }
        }
        REAL lineX = x;
        for (Seg& seg : merged) {
            seg.x = lineX;
            seg.w = Measure(graphics, seg.text, pickFont(seg.style));
            lineX += seg.w;
        }
        line.segs = std::move(merged);
    }
    return lines;
}

// 代码块按“尽量在空格处断行”的方式折行
std::vector<std::wstring> WrapCodeLine(Graphics& graphics, const std::wstring& source,
                                       Font* font, REAL maxWidth) {
    std::vector<std::wstring> out;
    if (source.empty()) {
        out.push_back(L"");
        return out;
    }
    size_t i = 0;
    while (i < source.size()) {
        std::wstring chunk;
        while (i < source.size()) {
            std::wstring trial = chunk;
            trial.push_back(source[i]);
            if (!chunk.empty() && Measure(graphics, trial, font) > maxWidth) break;
            chunk = std::move(trial);
            ++i;
        }
        if (i < source.size()) {
            const size_t space = chunk.find_last_of(L' ');
            if (space != std::wstring::npos && space > 0 && space + 1 < chunk.size()) {
                const size_t tailLength = chunk.size() - space - 1;
                i -= tailLength;
                chunk.resize(space);
            }
        }
        out.push_back(chunk);
    }
    return out;
}

// ---------------------------------------------------------------- 布局

void RebuildLayout(Graphics& graphics, int clientW, int clientH) {
    State& s = g_help;
    s.items.clear();
    s.sectionOffsets.assign(s.sections.size(), 0);
    s.navRects.assign(s.sections.size(), RECT{});
    s.clientW = clientW;
    s.clientH = clientH;

    s.contentX = ScalePx(248) + ScalePx(40);
    s.contentW = clientW - s.contentX - ScalePx(30);
    if (s.contentW < ScalePx(200)) s.contentW = std::max(ScalePx(160), clientW - s.contentX - ScalePx(8));
    s.viewTop = ScalePx(76);

    const TextStyle bodyStyle{g_help.fonts.body, g_help.fonts.bodyBold,
                              g_help.fonts.mono, S(21)};
    const TextStyle tableStyle{g_help.fonts.table, g_help.fonts.tableBold,
                               g_help.fonts.table, S(18.5)};

    REAL y = 0;
    auto push = [&](Item&& item, REAL top, REAL bottom) {
        y += top;
        item.y = y;
        y += item.h;
        y += bottom;
        s.items.push_back(std::move(item));
    };

    // 顶部介绍
    {
        Item hero;
        hero.type = BlockType::Hero;
        Line title;
        title.y = 0;
        title.h = S(35);
        title.segs.push_back({L"WinIsland 使用说明", 3,
                              static_cast<REAL>(s.contentX), 0,
                              Measure(graphics, L"WinIsland 使用说明", s.fonts.hero)});
        hero.lines.push_back(std::move(title));

        const std::wstring subtitleText =
            L"在 Windows 上提供 macOS 风格的顶部栏、灵动岛与 Dock；这份说明随程序内置显示，不依赖系统的 Markdown 关联。";
        std::vector<Run> subtitleRuns{{subtitleText, 4}};
        std::vector<Piece> subtitlePieces;
        BuildPieces(graphics, subtitleRuns, bodyStyle, subtitlePieces);
        std::vector<Line> subtitleLines = WrapPieces(
            graphics, subtitlePieces, s.contentW, bodyStyle.lineHeight,
            static_cast<REAL>(s.contentX), S(41), bodyStyle);
        hero.lines.insert(hero.lines.end(),
                          std::make_move_iterator(subtitleLines.begin()),
                          std::make_move_iterator(subtitleLines.end()));
        hero.h = S(41) + static_cast<REAL>(subtitleLines.size()) * bodyStyle.lineHeight;
        push(std::move(hero), 2, 22);
    }

    for (const Block& block : s.blocks) {
        switch (block.type) {
        case BlockType::H2: {
            Item item;
            item.type = BlockType::H2;
            item.section = block.section;
            const TextStyle style{s.fonts.h2, s.fonts.h2, s.fonts.mono, S(29)};
            std::vector<Run> runs{{block.text, 5}};
            std::vector<Piece> pieces;
            BuildPieces(graphics, runs, style, pieces);
            item.lines = WrapPieces(graphics, pieces, s.contentW - S(16), style.lineHeight,
                                    s.contentX + S(14), 0, style);
            item.h = static_cast<REAL>(item.lines.size()) * style.lineHeight;
            if (block.section >= 0 &&
                block.section < static_cast<int>(s.sectionOffsets.size())) {
                s.sectionOffsets[block.section] = y + S(26);
            }
            push(std::move(item), 26, 10);
            break;
        }
        case BlockType::H3: {
            Item item;
            item.type = BlockType::H3;
            item.section = block.section;
            const TextStyle style{s.fonts.h3, s.fonts.h3, s.fonts.mono, S(25)};
            std::vector<Run> runs{{block.text, 6}};
            std::vector<Piece> pieces;
            BuildPieces(graphics, runs, style, pieces);
            item.lines = WrapPieces(graphics, pieces, s.contentW, style.lineHeight,
                                    s.contentX, 0, style);
            item.h = static_cast<REAL>(item.lines.size()) * style.lineHeight;
            push(std::move(item), 20, 6);
            break;
        }
        case BlockType::Para: {
            Item item;
            item.type = BlockType::Para;
            item.section = block.section;
            std::vector<Piece> pieces;
            BuildPieces(graphics, block.runs, bodyStyle, pieces);
            item.lines = WrapPieces(graphics, pieces, s.contentW, bodyStyle.lineHeight,
                                    s.contentX, 0, bodyStyle);
            item.h = static_cast<REAL>(item.lines.size()) * bodyStyle.lineHeight;
            if (item.lines.empty()) item.h = bodyStyle.lineHeight;
            item.h = std::max<REAL>(item.h, bodyStyle.lineHeight);
            push(std::move(item), 0, 12);
            break;
        }
        case BlockType::Bullet: {
            Item item;
            item.type = BlockType::Bullet;
            item.section = block.section;
            std::vector<Piece> pieces;
            BuildPieces(graphics, block.runs, bodyStyle, pieces);
            item.lines = WrapPieces(graphics, pieces, s.contentW - S(20),
                                    bodyStyle.lineHeight, s.contentX + S(20), 0, bodyStyle);
            item.h = static_cast<REAL>(item.lines.size()) * bodyStyle.lineHeight;
            push(std::move(item), 0, 6);
            break;
        }
        case BlockType::Code: {
            Item item;
            item.type = BlockType::Code;
            item.section = block.section;
            const REAL maxWidth = s.contentW - S(28);
            for (const std::wstring& source : block.code) {
                std::vector<std::wstring> wrapped =
                    WrapCodeLine(graphics, source, s.fonts.codeBlock, maxWidth);
                item.codeLines.insert(item.codeLines.end(), wrapped.begin(), wrapped.end());
            }
            if (item.codeLines.empty()) item.codeLines.push_back(L"");
            const REAL lineHeight = S(20);
            item.h = static_cast<REAL>(item.codeLines.size()) * lineHeight + S(24);
            push(std::move(item), 2, 14);
            break;
        }
        case BlockType::Table: {
            Item item;
            item.type = BlockType::Table;
            item.section = block.section;
            const size_t rowCount = block.rows.size();
            size_t colCount = 1;
            for (const auto& row : block.rows) colCount = std::max(colCount, row.size());

            std::vector<REAL> natural(colCount, 0);
            std::vector<std::vector<std::vector<Piece>>> cellPieces(rowCount);
            for (size_t r = 0; r < rowCount; ++r) {
                cellPieces[r].resize(colCount);
                const TextStyle style = (r == 0)
                    ? TextStyle{s.fonts.tableBold, s.fonts.tableBold, s.fonts.table, S(18.5)}
                    : tableStyle;
                for (size_t c = 0; c < colCount; ++c) {
                    const std::wstring text =
                        c < block.rows[r].size() ? block.rows[r][c] : L"";
                    BuildPieces(graphics, ParseInline(text), style, cellPieces[r][c]);
                    REAL width = 0;
                    for (const Piece& piece : cellPieces[r][c]) width += piece.w;
                    natural[c] = std::max(natural[c], width);
                }
            }

            const REAL padX = S(12);
            const REAL padY = S(8);
            std::vector<REAL> widths(colCount, 0);
            REAL total = 0;
            for (size_t c = 0; c < colCount; ++c) {
                widths[c] = natural[c] + padX * 2;
                total += widths[c];
            }
            if (total > s.contentW) {
                const REAL factor = s.contentW / total;
                total = 0;
                for (size_t c = 0; c < colCount; ++c) {
                    widths[c] = std::max<REAL>(S(64), widths[c] * factor);
                    total += widths[c];
                }
            }
            if (total < s.contentW) {
                widths[colCount - 1] += s.contentW - total;
                total = s.contentW;
            }

            REAL x = s.contentX;
            for (size_t c = 0; c < colCount; ++c) {
                item.colX.push_back(x);
                item.colW.push_back(widths[c]);
                x += widths[c];
            }

            REAL rowY = 0;
            for (size_t r = 0; r < rowCount; ++r) {
                Row row;
                row.y = rowY;
                REAL rowH = 0;
                const TextStyle style = (r == 0)
                    ? TextStyle{s.fonts.tableBold, s.fonts.tableBold, s.fonts.table, S(18.5)}
                    : tableStyle;
                for (size_t c = 0; c < colCount; ++c) {
                    std::vector<Line> lines = WrapPieces(
                        graphics, cellPieces[r][c], widths[c] - padX * 2,
                        style.lineHeight, item.colX[c] + padX, rowY + padY, style);
                    rowH = std::max<REAL>(rowH, static_cast<REAL>(lines.size()) * style.lineHeight);
                    std::vector<Seg> cellSegs;
                    for (Line& line : lines) {
                        for (Seg& seg : line.segs) cellSegs.push_back(std::move(seg));
                    }
                    row.cells.push_back(std::move(cellSegs));
                }
                row.h = rowH + padY * 2;
                item.rows.push_back(std::move(row));
                rowY += item.rows.back().h;
            }
            item.h = rowY + 2;
            push(std::move(item), 2, 16);
            break;
        }
        case BlockType::Hero:
            break;
        }
    }

    s.contentH = y + S(8);

    // 侧边导航
    const int navX = ScalePx(16);
    const int navW = ScalePx(248) - ScalePx(32);
    int navY = ScalePx(76) + ScalePx(46);
    for (size_t i = 0; i < s.sections.size(); ++i) {
        s.navRects[i] = RECT{navX, navY, navX + navW, navY + ScalePx(34)};
        navY += ScalePx(34) + ScalePx(5);
    }

    const int closeSize = ScalePx(36);
    s.closeRect = RECT{clientW - ScalePx(20) - closeSize,
                       (ScalePx(76) - closeSize) / 2,
                       clientW - ScalePx(20),
                       (ScalePx(76) - closeSize) / 2 + closeSize};

    // 滚动范围
    const int viewHeight = clientH - s.viewTop;
    const int totalHeight = static_cast<int>(s.contentH) + ScalePx(8);
    s.maxScroll = std::max(0, totalHeight - viewHeight);
    s.scroll = std::max(0, std::min(s.scroll, s.maxScroll));

    s.showScrollbar = totalHeight > viewHeight;
    s.trackTop = s.viewTop + ScalePx(10);
    s.trackBottom = clientH - ScalePx(10);
    const int trackHeight = std::max(0, s.trackBottom - s.trackTop);
    s.thumbTall = s.showScrollbar
        ? std::max(ScalePx(36),
                   static_cast<int>(static_cast<long long>(trackHeight) * viewHeight /
                                    std::max(1, totalHeight)))
        : 0;
    if (s.thumbTall > trackHeight) s.thumbTall = trackHeight;

    s.activeNav = s.sectionOffsets.empty() ? -1 : 0;
    for (size_t i = 0; i < s.sectionOffsets.size(); ++i) {
        if (s.sectionOffsets[i] - ScalePx(12) <= s.scroll) {
            s.activeNav = static_cast<int>(i);
        }
    }

    s.layoutValid = true;
}

void ClampScroll(int value) {
    g_help.scroll = std::max(0, std::min(value, g_help.maxScroll));
    g_help.activeNav = g_help.sectionOffsets.empty() ? -1 : 0;
    for (size_t i = 0; i < g_help.sectionOffsets.size(); ++i) {
        if (g_help.sectionOffsets[i] - ScalePx(12) <= g_help.scroll) {
            g_help.activeNav = static_cast<int>(i);
        }
    }
}

// ---------------------------------------------------------------- 绘制
Font* FontForStyle(const Fonts& fonts, int style, const TextStyle& text) {
    switch (style) {
    case 2: return text.mono;
    case 1: return text.bold;
    case 3: return fonts.hero;
    case 4: return fonts.body;
    case 5: return fonts.h2;
    case 6: return fonts.h3;
    default: return text.normal;
    }
}

Color ColorForStyle(int style) {
    switch (style) {
    case 3:
    case 5:
    case 6: return Ink();
    case 4: return Steel();
    default: return Charcoal();
    }
}

void FillRoundRect(Graphics& graphics, Color color, REAL x, REAL y, REAL w, REAL h,
                   REAL radius) {
    if (w <= 0 || h <= 0) return;
    GraphicsPath path;
    AddRoundRect(path, x, y, w, h, radius);
    SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

// 只让上方两个角变圆，用于表格表头的底色
void FillRoundTopRect(Graphics& graphics, Color color, REAL x, REAL y, REAL w, REAL h,
                      REAL radius) {
    if (w <= 0 || h <= 0) return;
    const REAL r = std::min(std::min(radius, w / 2), h);
    GraphicsPath path;
    path.AddArc(x, y, r * 2, r * 2, 180, 90);
    path.AddArc(x + w - r * 2, y, r * 2, r * 2, 270, 90);
    path.AddLine(x + w, y + r, x + w, y + h);
    path.AddLine(x + w, y + h, x, y + h);
    path.CloseFigure();
    SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

void DrawRoundRectOutline(Graphics& graphics, Color color, REAL x, REAL y, REAL w,
                          REAL h, REAL radius, REAL strokeWidth) {
    GraphicsPath path;
    AddRoundRect(path, x, y, w, h, radius);
    Pen pen(color, strokeWidth);
    graphics.DrawPath(&pen, &path);
}

void DrawSegments(Graphics& graphics, const std::vector<Seg>& segs, const Fonts& fonts,
                  const TextStyle& text, bool inlineCodePill) {
    for (const Seg& seg : segs) {
        Font* font = FontForStyle(fonts, seg.style, text);
        REAL y = seg.y;
        if (seg.style == 2 && inlineCodePill) {
            const REAL pillH = std::min<REAL>(text.lineHeight, S(19));
            FillRoundRect(graphics, Surface(), seg.x - S(4),
                          seg.y + (text.lineHeight - pillH) / 2, seg.w + S(8), pillH,
                          S(4));
            y += (text.lineHeight - S(19)) / 2 + S(0.5);
        }
        DrawRun(graphics, seg.text, font, ColorForStyle(seg.style), seg.x, y);
    }
}

void DrawHeader(Graphics& graphics, int clientW) {
    const Fonts& fonts = g_help.fonts;
    const REAL headerH = ScalePx(76);

    // 黄色小方块（Miro 字标的呼应），里面是一枚黑色胶囊，呼应灵动岛
    const REAL badge = S(36);
    const REAL badgeX = S(24);
    const REAL badgeY = (headerH - badge) / 2;
    FillRoundRect(graphics, BrandYellow(), badgeX, badgeY, badge, badge, S(11));
    FillRoundRect(graphics, Ink(), badgeX + (badge - S(21)) / 2,
                  badgeY + (badge - S(9)) / 2, S(21), S(9), S(4.5));

    DrawRun(graphics, L"使用说明", fonts.h3, Ink(), badgeX + badge + S(14),
            headerH / 2 - S(23));
    DrawRun(graphics, L"WinIsland 桌面组件", fonts.caption, Stone(),
            badgeX + badge + S(14), headerH / 2 + S(1));

    // 圆形关闭按钮
    const REAL size = S(36);
    const REAL x = clientW - S(20) - size;
    const REAL y = (headerH - size) / 2;
    if (g_help.hoverClose) FillRoundRect(graphics, Surface(), x, y, size, size, size / 2);
    DrawRoundRectOutline(graphics, Hairline(), x, y, size, size, size / 2, std::max<REAL>(1, S(1)));
    Pen pen(Steel(), std::max<REAL>(1.2, S(1.4)));
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    const REAL cx = x + size / 2;
    const REAL cy = y + size / 2;
    const REAL arm = S(5);
    graphics.DrawLine(&pen, cx - arm, cy - arm, cx + arm, cy + arm);
    graphics.DrawLine(&pen, cx - arm, cy + arm, cx + arm, cy - arm);

    SolidBrush hairbrush(Hairline());
    graphics.FillRectangle(&hairbrush, 0.0f, headerH - 1, static_cast<REAL>(clientW), 1.0f);
}

void DrawSidebar(Graphics& graphics, int clientW, int clientH) {
    const Fonts& fonts = g_help.fonts;
    const REAL top = ScalePx(76);
    SolidBrush surface(Surface());
    graphics.FillRectangle(&surface, 0.0f, top, static_cast<REAL>(ScalePx(248)),
                           static_cast<REAL>(clientH) - top);
    SolidBrush hair(HairlineSoft());
    graphics.FillRectangle(&hair, static_cast<REAL>(ScalePx(248) - 1), top, 1.0f,
                           static_cast<REAL>(clientH) - top);

    DrawRun(graphics, L"目录", fonts.micro, Stone(), S(24), top + S(18));

    for (size_t i = 0; i < g_help.sections.size(); ++i) {
        const RECT& rect = g_help.navRects[i];
        const bool active = static_cast<int>(i) == g_help.activeNav;
        const bool hover = static_cast<int>(i) == g_help.hoverNav && !active;
        const REAL x = rect.left;
        const REAL y = rect.top;
        const REAL w = rect.right - rect.left;
        const REAL h = rect.bottom - rect.top;
        if (active) {
            FillRoundRect(graphics, Ink(), x, y, w, h, h / 2);
        } else if (hover) {
            FillRoundRect(graphics, Canvas(), x, y, w, h, h / 2);
            DrawRoundRectOutline(graphics, Hairline(), x, y, w, h, h / 2, std::max<REAL>(1, S(1)));
        }

        const Color color = active ? Canvas() : Steel();
        std::wstring label = g_help.sections[i];
        const REAL maxText = w - S(28);
        if (Measure(graphics, label, fonts.nav) > maxText) {
            while (!label.empty() && Measure(graphics, label + L"…", fonts.nav) > maxText) {
                label.pop_back();
            }
            label += L"…";
        }
        const REAL textHeight = S(19);
        DrawRun(graphics, label, fonts.nav, color, x + S(14), y + (h - textHeight) / 2 - S(1));
    }
}

void DrawContent(Graphics& graphics, int clientW, int clientH) {
    const Fonts& fonts = g_help.fonts;
    const TextStyle bodyStyle{fonts.body, fonts.bodyBold, fonts.mono, S(21)};
    const TextStyle tableStyle{fonts.table, fonts.tableBold, fonts.table, S(18.5)};

    graphics.SetClip(RectF(static_cast<REAL>(ScalePx(248)), static_cast<REAL>(ScalePx(76)),
                           static_cast<REAL>(clientW - ScalePx(248)),
                           static_cast<REAL>(clientH - ScalePx(76))));

    const REAL offsetY = ScalePx(76) + S(8) - g_help.scroll;

    for (const Item& item : g_help.items) {
        const REAL top = offsetY + item.y;
        if (top + item.h < ScalePx(76) || top > clientH) continue;

        switch (item.type) {
        case BlockType::Hero: {
            for (const Line& line : item.lines) {
                std::vector<Seg> segs = line.segs;
                for (Seg& seg : segs) seg.y += top;
                DrawSegments(graphics, segs, fonts, bodyStyle, false);
            }
            break;
        }
        case BlockType::H2: {
            FillRoundRect(graphics, BrandYellow(), static_cast<REAL>(g_help.contentX),
                          top + (item.lines.empty() ? 0 : (item.lines.front().h - S(18)) / 2),
                          S(4), S(18), S(2));
            for (const Line& line : item.lines) {
                std::vector<Seg> segs = line.segs;
                for (Seg& seg : segs) {
                    seg.y += top;
                    seg.style = 5;
                }
                DrawSegments(graphics, segs, fonts, bodyStyle, false);
            }
            break;
        }
        case BlockType::H3: {
            for (const Line& line : item.lines) {
                std::vector<Seg> segs = line.segs;
                for (Seg& seg : segs) {
                    seg.y += top;
                    seg.style = 6;
                }
                DrawSegments(graphics, segs, fonts, bodyStyle, false);
            }
            break;
        }
        case BlockType::Para: {
            for (const Line& line : item.lines) {
                std::vector<Seg> segs = line.segs;
                for (Seg& seg : segs) seg.y += top;
                DrawSegments(graphics, segs, fonts, bodyStyle, true);
            }
            break;
        }
        case BlockType::Bullet: {
            if (!item.lines.empty()) {
                const REAL cy = top + item.lines.front().y + item.lines.front().h / 2;
                SolidBrush dot(BrandBlue());
                const REAL radius = S(2.2);
                graphics.FillEllipse(&dot, static_cast<REAL>(g_help.contentX) + S(5) - radius,
                                     cy - radius, radius * 2, radius * 2);
            }
            for (const Line& line : item.lines) {
                std::vector<Seg> segs = line.segs;
                for (Seg& seg : segs) seg.y += top;
                DrawSegments(graphics, segs, fonts, bodyStyle, true);
            }
            break;
        }
        case BlockType::Code: {
            FillRoundRect(graphics, Surface(), static_cast<REAL>(g_help.contentX), top,
                          static_cast<REAL>(g_help.contentW), item.h, S(8));
            DrawRoundRectOutline(graphics, HairlineSoft(), static_cast<REAL>(g_help.contentX),
                                 top, static_cast<REAL>(g_help.contentW), item.h, S(8),
                                 std::max<REAL>(1, S(1)));
            REAL lineY = top + S(12);
            for (const std::wstring& codeLine : item.codeLines) {
                DrawRun(graphics, codeLine, fonts.codeBlock, Charcoal(),
                        static_cast<REAL>(g_help.contentX) + S(14), lineY);
                lineY += S(20);
            }
            break;
        }
        case BlockType::Table: {
            FillRoundRect(graphics, Canvas(), static_cast<REAL>(g_help.contentX), top,
                          static_cast<REAL>(g_help.contentW), item.h, S(8));
            DrawRoundRectOutline(graphics, Hairline(), static_cast<REAL>(g_help.contentX), top,
                                 static_cast<REAL>(g_help.contentW), item.h, S(8),
                                 std::max<REAL>(1, S(1)));
            SolidBrush lineBrush(HairlineSoft());
            REAL rowY = top;
            for (size_t r = 0; r < item.rows.size(); ++r) {
                const Row& row = item.rows[r];
                if (r == 0) {
                    FillRoundTopRect(graphics, Surface(),
                                     static_cast<REAL>(g_help.contentX) + 1, top + 1,
                                     static_cast<REAL>(g_help.contentW) - 2,
                                     row.h, S(8));
                }
                const TextStyle style =
                    (r == 0)
                        ? TextStyle{fonts.tableBold, fonts.tableBold, fonts.table, S(18.5)}
                        : tableStyle;
                for (const std::vector<Seg>& cell : row.cells) {
                    std::vector<Seg> segs = cell;
                    for (Seg& seg : segs) {
                        seg.y += top;
                        if (r == 0) seg.style = 1;
                    }
                    DrawSegments(graphics, segs, fonts, style, false);
                }
                rowY += row.h;
                if (r + 1 < item.rows.size()) {
                    graphics.FillRectangle(&lineBrush,
                                           static_cast<REAL>(g_help.contentX) + 1, rowY,
                                           static_cast<REAL>(g_help.contentW) - 2, 1.0f);
                }
            }
            break;
        }
        }
    }

    graphics.ResetClip();
}

void DrawScrollbar(Graphics& graphics, int clientW, int clientH) {
    (void)clientH;
    if (!g_help.showScrollbar || g_help.thumbTall <= 0) {
        g_help.thumbRect = RECT{};
        return;
    }
    const int trackHeight = g_help.trackBottom - g_help.trackTop;
    const int travel = trackHeight - g_help.thumbTall;
    int thumbY = g_help.trackTop;
    if (g_help.maxScroll > 0 && travel > 0) {
        thumbY += static_cast<int>(static_cast<long long>(g_help.scroll) * travel /
                                   g_help.maxScroll);
    }
    const int width = ScalePx(5);
    const int x = clientW - ScalePx(12);
    g_help.thumbRect = RECT{x, thumbY, x + width, thumbY + g_help.thumbTall};
    FillRoundRect(graphics, HairlineStrong(), static_cast<REAL>(x),
                  static_cast<REAL>(thumbY), static_cast<REAL>(width),
                  static_cast<REAL>(g_help.thumbTall), width / 2.0f);
}

void PaintAll(Graphics& graphics, int clientW, int clientH) {
    SolidBrush white(Canvas());
    graphics.FillRectangle(&white, 0, 0, clientW, clientH);
    DrawSidebar(graphics, clientW, clientH);
    DrawHeader(graphics, clientW);
    DrawContent(graphics, clientW, clientH);
    DrawScrollbar(graphics, clientW, clientH);
}

void Paint(HWND window) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);
    RECT client{};
    GetClientRect(window, &client);
    const int clientW = std::max(1, static_cast<int>(client.right));
    const int clientH = std::max(1, static_cast<int>(client.bottom));

    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, clientW, clientH);
    const HGDIOBJ previous = SelectObject(memory, bitmap);
    {
        Graphics graphics(memory);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        if (!g_help.layoutValid || g_help.clientW != clientW || g_help.clientH != clientH) {
            RebuildLayout(graphics, clientW, clientH);
        }
        PaintAll(graphics, clientW, clientH);
    }
    BitBlt(dc, 0, 0, clientW, clientH, memory, 0, 0, SRCCOPY);
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(window, &ps);
}

// ---------------------------------------------------------------- 交互
void ScrollTo(int value) {
    ClampScroll(value);
    InvalidateRect(g_help.window, nullptr, FALSE);
}

void ScrollBy(int delta) {
    ScrollTo(g_help.scroll + delta);
}

void StepSection(int direction) {
    if (g_help.sectionOffsets.empty()) return;
    int index = g_help.activeNav + direction;
    index = std::max(0, std::min(index, static_cast<int>(g_help.sectionOffsets.size()) - 1));
    ScrollTo(static_cast<int>(g_help.sectionOffsets[index]) - ScalePx(2));
}

int NavAt(POINT pt) {
    for (size_t i = 0; i < g_help.navRects.size(); ++i) {
        if (PtInRect(&g_help.navRects[i], pt)) return static_cast<int>(i);
    }
    return -1;
}

void UpdateHover(POINT pt) {
    bool changed = false;
    const bool overClose = PtInRect(&g_help.closeRect, pt) != FALSE;
    if (overClose != g_help.hoverClose) {
        g_help.hoverClose = overClose;
        changed = true;
    }
    const int nav = NavAt(pt);
    if (nav != g_help.hoverNav) {
        g_help.hoverNav = nav;
        changed = true;
    }
    const bool overThumb = g_help.showScrollbar && PtInRect(&g_help.thumbRect, pt) != FALSE;
    if (overThumb != g_help.hoverThumb) {
        g_help.hoverThumb = overThumb;
        changed = true;
    }
    if (!g_help.trackingMouse) {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = g_help.window;
        TrackMouseEvent(&track);
        g_help.trackingMouse = true;
    }
    if (changed) InvalidateRect(g_help.window, nullptr, FALSE);
}

LRESULT CALLBACK HelpWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_PAINT:
        Paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        g_help.window = nullptr;
        g_help.fonts.Clear();
        g_help.blocks.clear();
        g_help.items.clear();
        g_help.sections.clear();
        g_help.sectionOffsets.clear();
        g_help.navRects.clear();
        g_help.scroll = 0;
        g_help.layoutValid = false;
        return 0;
    case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &pt);
        if (PtInRect(&g_help.closeRect, pt)) return HTCLIENT;
        if (pt.y >= 0 && pt.y < ScalePx(76)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_LBUTTONDOWN: {
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        SetFocus(window);
        if (PtInRect(&g_help.closeRect, pt)) {
            DestroyWindow(window);
            return 0;
        }
        const int nav = NavAt(pt);
        if (nav >= 0) {
            ScrollTo(static_cast<int>(g_help.sectionOffsets[nav]) - ScalePx(2));
            return 0;
        }
        if (g_help.showScrollbar) {
            if (PtInRect(&g_help.thumbRect, pt)) {
                g_help.draggingThumb = true;
                g_help.dragStartY = pt.y;
                g_help.dragStartScroll = g_help.scroll;
                SetCapture(window);
                return 0;
            }
            const int barX = g_help.clientW - ScalePx(18);
            if (pt.x >= barX) {
                ScrollBy(pt.y < g_help.thumbRect.top ? -(g_help.clientH - ScalePx(76))
                                                     : (g_help.clientH - ScalePx(76)));
                return 0;
            }
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_help.draggingThumb) {
            g_help.draggingThumb = false;
            if (GetCapture() == window) ReleaseCapture();
        }
        return 0;
    case WM_MOUSEMOVE: {
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (g_help.draggingThumb) {
            const int trackHeight = g_help.trackBottom - g_help.trackTop;
            const int travel = trackHeight - g_help.thumbTall;
            if (travel > 0 && g_help.maxScroll > 0) {
                int thumbY = g_help.trackTop +
                             static_cast<int>(static_cast<long long>(g_help.dragStartScroll) *
                                              travel / g_help.maxScroll);
                thumbY += pt.y - g_help.dragStartY;
                thumbY = std::max(g_help.trackTop,
                                  std::min(thumbY, g_help.trackBottom - g_help.thumbTall));
                const int offset = thumbY - g_help.trackTop;
                ScrollTo(static_cast<int>(static_cast<long long>(offset) * g_help.maxScroll /
                                          travel));
            }
            return 0;
        }
        UpdateHover(pt);
        return 0;
    }
    case WM_MOUSELEAVE:
        g_help.trackingMouse = false;
        g_help.hoverNav = -1;
        g_help.hoverClose = false;
        g_help.hoverThumb = false;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        g_help.wheelAcc += GET_WHEEL_DELTA_WPARAM(wParam);
        while (g_help.wheelAcc >= WHEEL_DELTA) {
            ScrollBy(-ScalePx(56));
            g_help.wheelAcc -= WHEEL_DELTA;
        }
        while (g_help.wheelAcc <= -WHEEL_DELTA) {
            ScrollBy(ScalePx(56));
            g_help.wheelAcc += WHEEL_DELTA;
        }
        return 0;
    }
    case WM_KEYDOWN:
        switch (wParam) {
        case VK_ESCAPE:
            DestroyWindow(window);
            return 0;
        case VK_UP:
            ScrollBy(-ScalePx(40));
            return 0;
        case VK_DOWN:
            ScrollBy(ScalePx(40));
            return 0;
        case VK_PRIOR:
            ScrollBy(-(g_help.clientH - ScalePx(76)));
            return 0;
        case VK_NEXT:
            ScrollBy(g_help.clientH - ScalePx(76));
            return 0;
        case VK_HOME:
            ScrollTo(0);
            return 0;
        case VK_END:
            ScrollTo(g_help.maxScroll);
            return 0;
        case VK_TAB:
            StepSection((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
            return 0;
        default:
            break;
        }
        break;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void LoadDocument() {
    g_help.blocks.clear();
    g_help.sections.clear();
    g_help.sectionOffsets.clear();
    g_help.navRects.clear();
    g_help.scroll = 0;
    g_help.activeNav = -1;
    g_help.layoutValid = false;

    const std::wstring text = ReadReadmeText();
    if (text.empty()) {
        Block block;
        block.type = BlockType::Para;
        block.runs = ParseInline(L"没有找到可显示的使用说明。");
        g_help.blocks.push_back(std::move(block));
        return;
    }
    ParseMarkdown(text, g_help.blocks, g_help.sections);
}

}  // namespace

// ---------------------------------------------------------------- 对外接口
void ShowHelpWindow(HWND owner) {
    if (g_help.window && IsWindow(g_help.window)) {
        ShowWindow(g_help.window, SW_SHOW);
        SetForegroundWindow(g_help.window);
        return;
    }

    LoadDocument();
    if (!g_help.fonts.ready) BuildFonts(g_help.fonts);

    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool classReady = false;
    if (!classReady) {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_DROPSHADOW;
        windowClass.lpfnWndProc = HelpWindowProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
        windowClass.lpszClassName = L"WinIslandHelp";
        classReady = RegisterClassExW(&windowClass) != 0;
        if (!classReady) return;
    }

    int width = ScalePx(1000);
    int height = ScalePx(780);
    HMONITOR monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const int workW = info.rcWork.right - info.rcWork.left;
    const int workH = info.rcWork.bottom - info.rcWork.top;
    width = std::min(width, std::max(ScalePx(720), workW - ScalePx(80)));
    height = std::min(height, std::max(ScalePx(520), workH - ScalePx(80)));
    const int x = info.rcWork.left + (workW - width) / 2;
    const int y = info.rcWork.top + (workH - height) / 2;

    g_help.clientW = 0;
    g_help.clientH = 0;
    g_help.layoutValid = false;

    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_APPWINDOW, L"WinIslandHelp",
                                  L"WinIsland 使用说明",
                                  WS_POPUP, x, y, width, height, owner, nullptr,
                                  instance, nullptr);
    if (!window) return;
    g_help.window = window;

    // Windows 11：圆角 + 细边框，贴近 Miro 的卡片质感
    const DWORD corner = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(window, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */,
                          &corner, sizeof(corner));

    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
    InvalidateRect(window, nullptr, FALSE);
}

void RefreshHelpWindowForScale() {
    if (!g_help.window || !IsWindow(g_help.window)) return;
    g_help.fonts.Clear();
    BuildFonts(g_help.fonts);
    g_help.clientW = 0;
    g_help.clientH = 0;
    g_help.layoutValid = false;

    RECT current{};
    GetWindowRect(g_help.window, &current);
    const int centerX = (current.left + current.right) / 2;
    const int centerY = (current.top + current.bottom) / 2;

    HMONITOR monitor = MonitorFromWindow(g_help.window, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const int workW = info.rcWork.right - info.rcWork.left;
    const int workH = info.rcWork.bottom - info.rcWork.top;
    int width = ScalePx(1000);
    int height = ScalePx(780);
    width = std::min(width, std::max(ScalePx(720), workW - ScalePx(80)));
    height = std::min(height, std::max(ScalePx(520), workH - ScalePx(80)));
    int x = centerX - width / 2;
    int y = centerY - height / 2;
    x = std::clamp(x, static_cast<int>(info.rcWork.left),
                   static_cast<int>(info.rcWork.right) - width);
    y = std::clamp(y, static_cast<int>(info.rcWork.top),
                   static_cast<int>(info.rcWork.bottom) - height);
    SetWindowPos(g_help.window, nullptr, x, y, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(g_help.window, nullptr, FALSE);
}

void CloseHelpWindow() {
    if (g_help.window && IsWindow(g_help.window)) DestroyWindow(g_help.window);
}

bool HelpRequested(int argc, wchar_t** argv) {
    wchar_t env[8]{};
    if (GetEnvironmentVariableW(L"MACISLAND_SHOW_HELP", env, 8) > 0) return true;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"--help") == 0 || _wcsicmp(argv[i], L"/help") == 0) {
            return true;
        }
    }
    return false;
}
