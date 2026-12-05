// 应用内更新提醒弹窗：新版本号 + GitHub Release 正文（本次更新内容），
// 右下角可以直接开始应用内下载。视觉与控制中心共用 Miro 设计令牌。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include "update_dialog.h"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

#include "drawing.h"
#include "miro_theme.h"
#include "render_state.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

using namespace Gdiplus;
using namespace miro;

namespace {

constexpr REAL kDialogW = 560.0f;
constexpr REAL kDialogH = 520.0f;
constexpr REAL kPad = 26.0f;
constexpr REAL kHeaderH = 76.0f;
constexpr REAL kButtonH = 36.0f;
constexpr REAL kButtonW = 112.0f;
constexpr REAL kLaterW = 88.0f;
constexpr REAL kCardTop = 108.0f;
constexpr REAL kCardBottomGap = 78.0f;

int Px(REAL logical) {
    return static_cast<int>(std::lround(logical * g_uiScale));
}

RECT PhysRect(REAL x, REAL y, REAL w, REAL h) {
    return RECT{Px(x), Px(y), Px(x + w), Px(y + h)};
}

std::wstring BodyFamily() {
    FontFamily yaheiUi(L"Microsoft YaHei UI");
    if (yaheiUi.IsAvailable()) return L"Microsoft YaHei UI";
    FontFamily yahei(L"Microsoft YaHei");
    if (yahei.IsAvailable()) return L"Microsoft YaHei";
    return L"Segoe UI";
}

Font* MakeFont(const std::wstring& family, REAL size, bool bold) {
    return new Font(family.c_str(), size,
                    bold ? FontStyleBold : FontStyleRegular, UnitPixel);
}

void DrawLine(Graphics& graphics, const std::wstring& text, Font* font, Color color,
              const RectF& rect, StringAlignment alignment = StringAlignmentNear) {
    StringFormat format;
    format.SetAlignment(alignment);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush brush(color);
    graphics.DrawString(text.c_str(), static_cast<INT>(text.size()), font, rect,
                        &format, &brush);
}

void FillRound(Graphics& graphics, Color color, const RectF& rect, REAL radius) {
    GraphicsPath path;
    AddRoundRect(path, rect.X, rect.Y, rect.Width, rect.Height, radius);
    SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

void OutlineRound(Graphics& graphics, Color color, const RectF& rect, REAL radius) {
    GraphicsPath path;
    AddRoundRect(path, rect.X, rect.Y, rect.Width, rect.Height, radius);
    Pen pen(color, 1.0f);
    graphics.DrawPath(&pen, &path);
}

// Release 正文通常是一整页发布说明（下载方式、安装说明等）。弹窗只展示
// 「本次更新 / What's new」这一节；没有这一节时退回整篇正文。
std::wstring UpdateHighlights(const std::wstring& markdown) {
    std::vector<std::wstring> lines;
    size_t position = 0;
    while (position <= markdown.size()) {
        size_t end = markdown.find_first_of(L"\r\n", position);
        if (end == std::wstring::npos) end = markdown.size();
        lines.push_back(markdown.substr(position, end - position));
        if (end == markdown.size()) break;
        position = end;
        while (position < markdown.size() &&
               (markdown[position] == L'\r' || markdown[position] == L'\n')) {
            ++position;
        }
        if (position == markdown.size()) break;
    }

    auto heading = [](const std::wstring& line, int& level) {
        size_t index = line.find_first_not_of(L" \t");
        if (index == std::wstring::npos || line[index] != L'#') return std::wstring();
        level = 0;
        while (index < line.size() && line[index] == L'#') {
            ++level;
            ++index;
        }
        while (index < line.size() && (line[index] == L' ' || line[index] == L'\t')) ++index;
        std::wstring title = line.substr(index);
        while (!title.empty() && (title.back() == L' ' || title.back() == L'\t')) {
            title.pop_back();
        }
        return title;
    };

    static const wchar_t* const kTitles[] = {L"本次更新", L"What's new", L"What’s new"};
    for (size_t i = 0; i < lines.size(); ++i) {
        int level = 0;
        const std::wstring title = heading(lines[i], level);
        bool matches = false;
        for (const wchar_t* candidate : kTitles) {
            if (_wcsicmp(title.c_str(), candidate) == 0) {
                matches = true;
                break;
            }
        }
        if (!matches) continue;

        size_t stop = lines.size();
        for (size_t j = i + 1; j < lines.size(); ++j) {
            int nextLevel = 0;
            if (!heading(lines[j], nextLevel).empty() && nextLevel <= level) {
                stop = j;
                break;
            }
        }
        std::wstring section;
        for (size_t j = i + 1; j < stop; ++j) {
            if (!section.empty()) section += L"\n";
            section += lines[j];
        }
        const size_t first = section.find_first_not_of(L" \t\r\n");
        if (first == std::wstring::npos) continue;
        return section.substr(first);
    }
    return markdown;
}

// Release 正文是 Markdown：弹窗里按纯文本展示，去掉标记但保留标题、列表和段落。
std::wstring PlainReleaseNotes(const std::wstring& markdown) {
    std::wstring source = markdown;
    // 去掉 HTML 注释（以后可以在正文里写给机器看的标记，用户看不到）
    for (size_t start = source.find(L"<!--"); start != std::wstring::npos;
         start = source.find(L"<!--")) {
        const size_t end = source.find(L"-->", start + 4);
        if (end == std::wstring::npos) break;
        source.erase(start, end + 3 - start);
    }

    std::vector<std::wstring> lines;
    size_t position = 0;
    while (position < source.size()) {
        size_t end = source.find_first_of(L"\r\n", position);
        if (end == std::wstring::npos) end = source.size();
        std::wstring line = source.substr(position, end - position);
        position = end;
        while (position < source.size() &&
               (source[position] == L'\r' || source[position] == L'\n')) {
            ++position;
        }

        const size_t first = line.find_first_not_of(L" \t");
        if (first == std::wstring::npos) {
            lines.push_back(L"");
            continue;
        }
        line.erase(0, first);
        while (!line.empty() && (line.back() == L' ' || line.back() == L'\t')) {
            line.pop_back();
        }

        // 代码块围栏本身不显示，里面的内容按普通行保留
        if (line.rfind(L"```", 0) == 0) continue;
        if (line == L"---" || line == L"***" || line == L"___") continue;

        if (line.front() == L'>') {
            line.erase(0, 1);
            while (!line.empty() && line.front() == L' ') line.erase(0, 1);
        }
        while (!line.empty() && line.front() == L'#') line.erase(0, 1);
        while (!line.empty() && line.front() == L' ') line.erase(0, 1);

        // 列表符号换成圆点，编号列表保留原样
        if (line.size() >= 2 && (line[0] == L'-' || line[0] == L'*') &&
            line[1] == L' ') {
            line = L"•  " + line.substr(2);
        }

        // [文字](链接) 只留文字；![图片](链接) 整段去掉
        for (size_t open = line.find(L"!["); open != std::wstring::npos;
             open = line.find(L"![")) {
            const size_t close = line.find(L']', open + 2);
            const size_t paren = close == std::wstring::npos
                ? std::wstring::npos : line.find(L')', close);
            if (close == std::wstring::npos || paren == std::wstring::npos) break;
            line.erase(open, paren + 1 - open);
        }
        for (size_t open = line.find(L"["); open != std::wstring::npos;
             open = line.find(L"[")) {
            const size_t close = line.find(L']', open + 1);
            if (close == std::wstring::npos) break;
            if (close + 1 < line.size() && line[close + 1] == L'(') {
                const size_t paren = line.find(L')', close + 1);
                if (paren != std::wstring::npos) {
                    line.erase(close, paren + 1 - close);
                }
            }
            line.erase(open, 1);
        }

        // 行内加粗 / 斜体 / 代码标记
        const wchar_t* const kMarkers[] = {L"**", L"__", L"`"};
        for (const wchar_t* marker : kMarkers) {
            const size_t length = wcslen(marker);
            size_t found = 0;
            while ((found = line.find(marker, found)) != std::wstring::npos) {
                line.erase(found, length);
            }
        }

        lines.push_back(line);
    }

    // 合并多余空行
    std::wstring result;
    bool previousBlank = true;
    for (const std::wstring& line : lines) {
        const bool blank = line.empty();
        if (blank && previousBlank) continue;
        if (!result.empty()) result += L"\r\n";
        result += line;
        previousBlank = blank;
    }
    while (!result.empty() && (result.back() == L'\r' || result.back() == L'\n')) {
        result.pop_back();
    }
    constexpr size_t kMaxNotes = 20000;
    if (result.size() > kMaxNotes) {
        result.resize(kMaxNotes);
        result += L"\r\n…";
    }
    return result;
}

struct DialogFonts {
    Font* title = nullptr;
    Font* subtitle = nullptr;
    Font* section = nullptr;
    Font* button = nullptr;
    Font* link = nullptr;
    bool ready = false;

    void Build() {
        Clear();
        const std::wstring family = BodyFamily();
        title = MakeFont(family, 19.0f, true);
        subtitle = MakeFont(family, 11.5f, false);
        section = MakeFont(family, 11.0f, true);
        button = MakeFont(family, 12.5f, true);
        link = MakeFont(family, 11.5f, false);
        ready = true;
    }

    void Clear() {
        delete title;
        delete subtitle;
        delete section;
        delete button;
        delete link;
        title = subtitle = section = button = link = nullptr;
        ready = false;
    }
};

enum class HotArea { None = 0, Close, Later, Install, Link };

struct State {
    HWND window = nullptr;
    HWND notesEdit = nullptr;
    DialogFonts fonts;
    HFONT editFont = nullptr;
    HBRUSH editBrush = nullptr;
    std::wstring version;
    std::wstring notes;
    std::wstring releaseUrl;
    std::function<void()> installAction;
    RECT closeRect{};
    RECT laterRect{};
    RECT installRect{};
    RECT linkRect{};
    HotArea hot = HotArea::None;
    bool trackingLeave = false;
};

State g_dialog;

RectF CloseRectL() { return RectF(kDialogW - kPad - 28, 24, 28, 28); }
RectF LaterRectL() {
    return RectF(kDialogW - kPad - kButtonW - 12 - kLaterW,
                 kDialogH - kPad - kButtonH, kLaterW, kButtonH);
}
RectF InstallRectL() {
    return RectF(kDialogW - kPad - kButtonW, kDialogH - kPad - kButtonH, kButtonW,
                 kButtonH);
}
RectF LinkRectL() { return RectF(kPad, kDialogH - kPad - kButtonH, 150, kButtonH); }
RectF NotesCardL() {
    return RectF(kPad, kCardTop, kDialogW - kPad * 2,
                 kDialogH - kCardTop - kCardBottomGap);
}
RectF NotesEditL() {
    const RectF card = NotesCardL();
    return RectF(card.X + 14, card.Y + 14, card.Width - 28, card.Height - 28);
}

bool InRect(const RECT& rect, POINT point) {
    return point.x >= rect.left && point.x < rect.right && point.y >= rect.top &&
           point.y < rect.bottom;
}

HotArea HitTest(POINT point) {
    if (InRect(g_dialog.closeRect, point)) return HotArea::Close;
    if (InRect(g_dialog.installRect, point)) return HotArea::Install;
    if (InRect(g_dialog.laterRect, point)) return HotArea::Later;
    if (InRect(g_dialog.linkRect, point) && !g_dialog.releaseUrl.empty()) {
        return HotArea::Link;
    }
    return HotArea::None;
}

void Layout() {
    g_dialog.closeRect = PhysRect(CloseRectL().X, CloseRectL().Y, 28, 28);
    g_dialog.laterRect = PhysRect(LaterRectL().X, LaterRectL().Y, LaterRectL().Width,
                                  kButtonH);
    g_dialog.installRect = PhysRect(InstallRectL().X, InstallRectL().Y,
                                    InstallRectL().Width, kButtonH);
    g_dialog.linkRect = PhysRect(LinkRectL().X, LinkRectL().Y, LinkRectL().Width,
                                 kButtonH);
    if (g_dialog.notesEdit) {
        const RectF edit = NotesEditL();
        SetWindowPos(g_dialog.notesEdit, nullptr, Px(edit.X), Px(edit.Y), Px(edit.Width),
                     Px(edit.Height), SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void ApplyNotes() {
    if (!g_dialog.notesEdit) return;
    std::wstring text = PlainReleaseNotes(UpdateHighlights(g_dialog.notes));
    if (text.empty()) {
        text = L"v" + g_dialog.version +
               L" 已发布，点击「立即更新」即可在应用内下载安装。";
    }
    SetWindowTextW(g_dialog.notesEdit, text.c_str());
    SendMessageW(g_dialog.notesEdit, EM_SETSEL, 0, 0);
}

void PaintDialog(HWND window) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);
    RECT client{};
    GetClientRect(window, &client);
    const int width = std::max(1, static_cast<int>(client.right));
    const int height = std::max(1, static_cast<int>(client.bottom));

    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    const HGDIOBJ previous = SelectObject(memory, bitmap);
    {
        Graphics graphics(memory);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        graphics.ScaleTransform(g_uiScale, g_uiScale);

        SolidBrush canvas(Canvas());
        graphics.FillRectangle(&canvas, 0.0f, 0.0f, kDialogW, kDialogH);

        DrawBrandIcon(graphics, kPad, 24, 36);
        DrawLine(graphics, L"发现新版本 v" + g_dialog.version, g_dialog.fonts.title,
                 Ink(), RectF(kPad + 50, 22, 380, 26));
        DrawLine(graphics,
                 L"本次更新内容已准备好，可直接在应用内下载安装。",
                 g_dialog.fonts.subtitle, Steel(),
                 RectF(kPad + 50, 50, 400, 20));

        // 关闭按钮
        {
            const RectF close = CloseRectL();
            if (g_dialog.hot == HotArea::Close) {
                SolidBrush hover(Color(255, 240, 241, 245));
                graphics.FillEllipse(&hover, close.X + 2, close.Y + 2,
                                     close.Width - 4, close.Height - 4);
            }
            const REAL cx = close.X + close.Width / 2;
            const REAL cy = close.Y + close.Height / 2;
            Pen pen(g_dialog.hot == HotArea::Close ? Ink() : Stone(), 1.6f);
            graphics.DrawLine(&pen, cx - 5, cy - 5, cx + 5, cy + 5);
            graphics.DrawLine(&pen, cx + 5, cy - 5, cx - 5, cy + 5);
        }

        DrawLine(graphics, L"本次更新", g_dialog.fonts.section, Slate(),
                 RectF(kPad, 82, 200, 20));

        const RectF card = NotesCardL();
        FillRound(graphics, Canvas(), card, 12);
        OutlineRound(graphics, Hairline(), card, 12);
        // 卡片和按钮之间的细分隔线
        Pen hairline(HairlineSoft(), 1.0f);
        graphics.DrawLine(&hairline, kPad, kDialogH - kCardBottomGap + 12,
                          kDialogW - kPad, kDialogH - kCardBottomGap + 12);

        // 稍后
        {
            const RectF later = LaterRectL();
            FillRound(graphics,
                      g_dialog.hot == HotArea::Later ? Surface() : SurfaceSoft(), later,
                      18);
            OutlineRound(graphics, HairlineStrong(), later, 18);
            DrawLine(graphics, L"稍后", g_dialog.fonts.button, Charcoal(), later,
                     StringAlignmentCenter);
        }
        // 立即更新
        {
            const RectF install = InstallRectL();
            const Color fill = g_dialog.hot == HotArea::Install
                ? AccentDeep() : Accent();
            FillRound(graphics, fill, install, 18);
            DrawLine(graphics, L"立即更新", g_dialog.fonts.button, Canvas(), install,
                     StringAlignmentCenter);
        }
        // 发布页链接
        if (!g_dialog.releaseUrl.empty()) {
            const RectF link = LinkRectL();
            DrawLine(graphics, L"查看发布页",
                     g_dialog.fonts.link,
                     g_dialog.hot == HotArea::Link ? AccentDeep() : Accent(), link,
                     StringAlignmentNear);
        }
    }
    BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(window, &ps);
}

void Finish(bool runInstall) {
    HWND window = g_dialog.window;
    std::function<void()> action;
    if (runInstall) action = std::move(g_dialog.installAction);
    g_dialog.installAction = nullptr;
    if (window && IsWindow(window)) DestroyWindow(window);
    if (action) action();
}

LRESULT CALLBACK DialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        g_dialog.window = window;
        g_dialog.fonts.Build();
        Layout();
        {
            const int editHeight = static_cast<int>(std::lround(12.5 * g_uiScale));
            g_dialog.editFont = CreateFontW(
                -editHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE, BodyFamily().c_str());
            g_dialog.editBrush = CreateSolidBrush(Canvas().ToCOLORREF());
            const RectF edit = NotesEditL();
            g_dialog.notesEdit = CreateWindowExW(
                0, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                    ES_AUTOVSCROLL | ES_NOHIDESEL,
                Px(edit.X), Px(edit.Y), Px(edit.Width), Px(edit.Height), window,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(1)),
                GetModuleHandleW(nullptr), nullptr);
            if (g_dialog.notesEdit) {
                SendMessageW(g_dialog.notesEdit, WM_SETFONT,
                             reinterpret_cast<WPARAM>(g_dialog.editFont), TRUE);
                SendMessageW(g_dialog.notesEdit, EM_SETMARGINS,
                             EC_LEFTMARGIN | EC_RIGHTMARGIN,
                             MAKELPARAM(Px(12), Px(12)));
                SendMessageW(g_dialog.notesEdit, EM_SETLIMITTEXT, 60000, 0);
            }
        }
        ApplyNotes();
        return 0;
    case WM_PAINT:
        PaintDialog(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        Layout();
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, Ink().ToCOLORREF());
        SetBkColor(dc, Canvas().ToCOLORREF());
        if (!g_dialog.editBrush) {
            g_dialog.editBrush = CreateSolidBrush(Canvas().ToCOLORREF());
        }
        return reinterpret_cast<LRESULT>(g_dialog.editBrush);
    }
    case WM_MOUSEMOVE: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const HotArea hot = HitTest(pt);
        if (hot != g_dialog.hot) {
            g_dialog.hot = hot;
            InvalidateRect(window, nullptr, FALSE);
        }
        if (!g_dialog.trackingLeave) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            g_dialog.trackingLeave = true;
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_dialog.trackingLeave = false;
        if (g_dialog.hot != HotArea::None) {
            g_dialog.hot = HotArea::None;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR: {
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(window, &pt);
        if (HitTest(pt) != HotArea::None) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        switch (HitTest(pt)) {
        case HotArea::Close:
        case HotArea::Later:
            Finish(false);
            return 0;
        case HotArea::Install:
            Finish(true);
            return 0;
        case HotArea::Link:
            if (!g_dialog.releaseUrl.empty()) {
                ShellExecuteW(window, L"open", g_dialog.releaseUrl.c_str(), nullptr,
                              nullptr, SW_SHOWNORMAL);
            }
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            Finish(false);
            return 0;
        }
        break;
    case WM_MOUSEWHEEL:
        if (g_dialog.notesEdit) {
            SendMessageW(g_dialog.notesEdit, WM_MOUSEWHEEL, wParam, lParam);
        }
        return 0;
    case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &pt);
        if (pt.y >= 0 && pt.y < Px(kHeaderH) && !InRect(g_dialog.closeRect, pt)) {
            return HTCAPTION;
        }
        return HTCLIENT;
    }
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        g_dialog.installAction = nullptr;
        g_dialog.notesEdit = nullptr;
        g_dialog.window = nullptr;
        g_dialog.hot = HotArea::None;
        g_dialog.trackingLeave = false;
        g_dialog.fonts.Clear();
        if (g_dialog.editFont) {
            DeleteObject(g_dialog.editFont);
            g_dialog.editFont = nullptr;
        }
        if (g_dialog.editBrush) {
            DeleteObject(g_dialog.editBrush);
            g_dialog.editBrush = nullptr;
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool RegisterDialogClass() {
    static bool ready = false;
    static bool failed = false;
    if (ready) return true;
    if (failed) return false;
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_DROPSHADOW;
    windowClass.lpfnWndProc = DialogProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"WinIslandUpdateDialog";
    if (!RegisterClassExW(&windowClass)) {
        failed = true;
        return false;
    }
    ready = true;
    return true;
}

}  // namespace

bool ShowUpdateDialog(HWND owner, const std::wstring& version,
                      const std::wstring& notes, const std::wstring& releaseUrl,
                      const std::function<void()>& installAction) {
    g_dialog.version = version;
    g_dialog.notes = notes;
    g_dialog.releaseUrl = releaseUrl;
    g_dialog.installAction = installAction ? installAction : std::function<void()>();

    if (g_dialog.window && IsWindow(g_dialog.window)) {
        ApplyNotes();
        SetForegroundWindow(g_dialog.window);
        SetWindowPos(g_dialog.window, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        InvalidateRect(g_dialog.window, nullptr, FALSE);
        return true;
    }

    if (!RegisterDialogClass()) return false;

    HMONITOR monitor = owner && IsWindow(owner)
        ? MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST)
        : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) {
        monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        GetMonitorInfoW(monitor, &info);
    }
    const int width = Px(kDialogW);
    const int height = Px(kDialogH);
    const int workW = info.rcWork.right - info.rcWork.left;
    const int workH = info.rcWork.bottom - info.rcWork.top;
    int x = info.rcWork.left + (workW - width) / 2;
    int y = info.rcWork.top + (workH - height) / 2;
    x = std::clamp(x, static_cast<int>(info.rcWork.left),
                   std::max(static_cast<int>(info.rcWork.left),
                            static_cast<int>(info.rcWork.right) - width));
    y = std::clamp(y, static_cast<int>(info.rcWork.top),
                   std::max(static_cast<int>(info.rcWork.top),
                            static_cast<int>(info.rcWork.bottom) - height));

    HWND window = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"WinIslandUpdateDialog",
        L"WinIsland 更新提醒", WS_POPUP | WS_CLIPCHILDREN, x, y, width, height,
        owner && IsWindow(owner) ? owner : nullptr, nullptr, GetModuleHandleW(nullptr),
        nullptr);
    if (!window) return false;

    const DWORD corner = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(window, 33, &corner, sizeof(corner));

    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
    InvalidateRect(window, nullptr, FALSE);
    return true;
}

bool IsUpdateDialogOpen() {
    return g_dialog.window && IsWindow(g_dialog.window);
}

void CloseUpdateDialog() {
    if (g_dialog.window && IsWindow(g_dialog.window)) {
        DestroyWindow(g_dialog.window);
    }
}
