// WinIsland 控制中心：独立的普通窗口，集中管理 Dock、外观、设备与启动项。
// 视觉沿用 Miro 设计令牌（白底 / 黑色胶囊），点缀色换成图标的海蓝与青紫，布局与「使用说明」不同：
// 固定标题栏 + 横向标签卡 + 板式两列卡片。全部尺寸以逻辑像素书写，绘制时乘以 g_uiScale。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include "control_center.h"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "app_dock.h"
#include "app_settings.h"
#include "config.h"
#include "devices.h"
#include "drawing.h"
#include "help.h"
#include "http.h"
#include "icons.h"
#include "miro_theme.h"
#include "render_state.h"
#include "start_menu.h"
#include "startup.h"
#include "tray.h"
#include "update.h"
#include "update_dialog.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

using namespace Gdiplus;
using namespace miro;

// 定义在 WinIsland.cpp：程序所在目录（带结尾反斜杠）
std::wstring ExecutableDirectory();

namespace {

constexpr UINT kSearchEditId = 2001;
constexpr UINT kCityEditId = 2002;
constexpr UINT_PTR kToastTimerId = 1;
constexpr UINT_PTR kConfirmTimerId = 3;
constexpr UINT kCCUpdateReady = WM_APP + 10;        // LPARAM = mi::UpdateCheck*
constexpr UINT kCCUpdateProgress = WM_APP + 11;     // LPARAM = 0~100
constexpr UINT kCCUpdateDownloaded = WM_APP + 12;   // LPARAM = DownloadOutcome*
constexpr UINT kToastMs = 1600;
constexpr ULONGLONG kConfirmMs = 2600;
constexpr REAL kScrollBarWidth = 6.0f;
constexpr REAL kScrollBarHitWidth = 12.0f;

// 控件命中类型
enum HotId {
    HotNone = 0,
    HotClose,
    HotMinimize,
    HotMaximize,
    HotHelp,
    HotTab,
    HotSegment,
    HotBrowse,
    HotAddApp,
    HotDockRow,
    HotDockUp,
    HotDockDown,
    HotDockRemove,
    HotDockEmptyAdd,
    HotDockScroll,
    HotAddScroll,
    HotGlass,
    HotFish,
    HotScale,
    HotMenuBarDark,
    HotTaskbarEffect,
    HotTaskbarAutoHide,
    HotDeviceRow,
    HotQuickLink,
    HotRefresh,
    HotStartup,
    HotDockSwitch,
    HotAutoLocation,
    HotSaveWeather,
    HotLinkHelp,
    HotLinkFolder,
    HotLinkSettings,
    HotLinkDockIni,
    HotCheckUpdate,
    HotExit,
    HotRetryStartMenu,
};

struct HotRect {
    RECT rect{};
    int id = HotNone;
    int index = 0;
};

struct Fonts {
    Font* title = nullptr;
    Font* subtitle = nullptr;
    Font* tabTitle = nullptr;
    Font* tabSub = nullptr;
    Font* cardTitle = nullptr;
    Font* cardSub = nullptr;
    Font* body = nullptr;
    Font* bodyBold = nullptr;
    Font* button = nullptr;
    Font* caption = nullptr;
    Font* micro = nullptr;
    Font* big = nullptr;
    bool ready = false;

    void Clear() {
        Font* all[] = {title, subtitle, tabTitle, tabSub, cardTitle, cardSub,
                       body, bodyBold, button, caption, micro, big};
        for (Font* font : all) delete font;
        title = subtitle = tabTitle = tabSub = cardTitle = cardSub = nullptr;
        body = bodyBold = button = caption = micro = big = nullptr;
        ready = false;
    }
};

struct State {
    HWND window = nullptr;
    HWND searchEdit = nullptr;
    HWND cityEdit = nullptr;
    Fonts fonts;
    HFONT editFont = nullptr;
    HBRUSH editBrush = nullptr;

    ControlCenterTab tab = ControlCenterTab::Dock;
    bool focusSearchOnShow = false;

    int clientW = 0;
    int clientH = 0;

    bool searchIsPlaceholder = true;
    bool suppressEditChange = false;
    bool cityIsPlaceholder = true;

    // 开始菜单：后台枚举，结果通过 kCCStartMenuReady 回到 UI 线程
    std::vector<StartMenuApp> startApps;
    bool startLoading = false;
    bool startFailed = false;
    // 按 command 懒加载，只读当前可见行；窗口销毁时统一释放
    std::unordered_map<std::wstring, Bitmap*> startIcons;
    // 把「桌面快捷方式 / 开始菜单快捷方式 / 裸 exe 名」归一成同一个键，
    // 避免已经固定到 Dock 的应用在开始菜单列表里仍显示可添加。
    std::unordered_map<std::wstring, std::wstring> commandKeys;
    std::vector<std::wstring> dockKeys;
    bool dockKeysDirty = true;

    int addMode = 0;  // 0 开始菜单 / 1 本地文件
    int dockScroll = 0;
    int addScroll = 0;
    int hoverId = HotNone;
    int hoverIndex = -1;
    int confirmRemove = -1;
    ULONGLONG confirmUntil = 0;
    // 添加应用需要第二次点击确认
    std::wstring confirmAddCommand;
    ULONGLONG confirmAddUntil = 0;

    // 滚动条：绘制时记录轨道 / 滑块几何，供命中与拖动使用
    RECT dockThumb{};
    RECT addThumb{};
    int dockMaxScroll = 0;
    int addMaxScroll = 0;
    int dragScroll = 0;  // 0 未拖动 / 1 Dock 列表 / 2 添加列表
    int dragOffset = 0;

    bool maximized = false;
    RECT restoreRect{};

    // 更新检查：0 未检查 / 1 检查中 / 2 已是最新 / 3 有新版本 / 4 失败
    //           5 正在下载安装包 / 6 安装包已打开
    int updateState = 0;
    int updateProgress = 0;
    std::wstring updateLatest;
    std::wstring updateUrl;
    std::wstring updateSetupUrl;
    std::wstring updateSetupFallbackUrl;
    std::wstring updateSetupPath;

    std::wstring startupError;
    std::wstring toast;
    ULONGLONG toastUntil = 0;

    RECT closeRect{};
    RECT minimizeRect{};
    RECT maximizeRect{};
    RECT helpRect{};
    RECT searchRect{};
    RECT cityEditRect{};
    RECT dockViewport{};
    RECT addViewport{};
    RECT dockTrack{};
    RECT addTrack{};
    RECT tabs[5]{};

    HICON iconBig = nullptr;
    HICON iconSmall = nullptr;

    std::vector<HotRect> hot;
};

State g_cc;
std::shared_ptr<std::atomic<bool>> g_aliveToken;

// 整个窗口统一使用逻辑坐标：Paint 时对 Graphics 施加 g_uiScale 变换，
// 控件命中区域再通过 ToRect 换算成物理像素。S() 保留为恒等，方便局部代码可读。
REAL S(REAL logical) { return logical; }
REAL Logical(int physical) { return static_cast<REAL>(physical) / g_uiScale; }

RectF F(REAL x, REAL y, REAL w, REAL h) { return RectF(x, y, w, h); }

RECT ToRect(const RectF& r) {
    RECT out{};
    out.left = static_cast<LONG>(std::lround(r.X * g_uiScale));
    out.top = static_cast<LONG>(std::lround(r.Y * g_uiScale));
    out.right = static_cast<LONG>(std::lround((r.X + r.Width) * g_uiScale));
    out.bottom = static_cast<LONG>(std::lround((r.Y + r.Height) * g_uiScale));
    return out;
}

REAL ClientW() { return Logical(g_cc.clientW); }
REAL ClientH() { return Logical(g_cc.clientH); }

// ---------------------------------------------------------------- 字体与绘制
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
    return new Font(&fontFamily, px, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
}

const wchar_t* BodyFamily() {
    FontFamily yaheiUi(L"Microsoft YaHei UI");
    if (yaheiUi.IsAvailable()) return L"Microsoft YaHei UI";
    FontFamily yahei(L"Microsoft YaHei");
    if (yahei.IsAvailable()) return L"Microsoft YaHei";
    return L"Segoe UI";
}

void BuildFonts(Fonts& fonts) {
    fonts.Clear();
    const wchar_t* body = BodyFamily();
    fonts.title = MakeFont(body, 20.0f, true);
    fonts.subtitle = MakeFont(body, 12.0f, false);
    fonts.tabTitle = MakeFont(body, 15.0f, true);
    fonts.tabSub = MakeFont(body, 11.0f, false);
    fonts.cardTitle = MakeFont(body, 16.0f, true);
    fonts.cardSub = MakeFont(body, 11.0f, false);
    fonts.body = MakeFont(body, 13.0f, false);
    fonts.bodyBold = MakeFont(body, 13.0f, true);
    fonts.button = MakeFont(body, 12.0f, true);
    fonts.caption = MakeFont(body, 10.5f, false);
    fonts.micro = MakeFont(body, 9.5f, true);
    fonts.big = MakeFont(body, 24.0f, true);
    fonts.ready = true;
}

void FillRound(Graphics& graphics, Color color, const RectF& r, REAL radius) {
    if (r.Width <= 0 || r.Height <= 0) return;
    GraphicsPath path;
    AddRoundRect(path, r.X, r.Y, r.Width, r.Height, radius);
    SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

// 选中的标签卡用图标同款的海蓝 → 紫蓝渐变
void FillRoundGradient(Graphics& graphics, Color from, Color to, const RectF& r,
                       REAL radius) {
    if (r.Width <= 0 || r.Height <= 0) return;
    GraphicsPath path;
    AddRoundRect(path, r.X, r.Y, r.Width, r.Height, radius);
    LinearGradientBrush brush(r, from, to, LinearGradientModeVertical);
    brush.SetGammaCorrection(TRUE);
    graphics.FillPath(&brush, &path);
}

void OutlineRound(Graphics& graphics, Color color, const RectF& r, REAL radius,
                  REAL width = 1.0f) {
    GraphicsPath path;
    AddRoundRect(path, r.X, r.Y, r.Width, r.Height, radius);
    Pen pen(color, std::max<REAL>(1.0f, S(width)));
    graphics.DrawPath(&pen, &path);
}

void DrawT(Graphics& graphics, const std::wstring& text, Font* font, Color color,
           const RectF& r, StringAlignment align = StringAlignmentNear,
           bool ellipsis = true) {
    if (text.empty() || !font) return;
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    if (ellipsis) format.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush brush(color);
    graphics.DrawString(text.c_str(), -1, font, r, &format, &brush);
}

void DrawTWrapped(Graphics& graphics, const std::wstring& text, Font* font, Color color,
                  const RectF& r) {
    if (text.empty() || !font) return;
    StringFormat format;
    format.SetAlignment(StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentNear);
    SolidBrush brush(color);
    graphics.DrawString(text.c_str(), -1, font, r, &format, &brush);
}

void DrawCapsule(Graphics& graphics, const std::wstring& text, Color fill, Color textColor,
                 REAL x, REAL y, REAL h, Font* font, REAL padding = 12.0f) {
    RectF bounds;
    StringFormat measure;
    measure.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    SolidBrush brush(textColor);
    graphics.MeasureString(text.c_str(), -1, font, PointF(0, 0), &measure, &bounds);
    const REAL width = bounds.Width + padding * 2.0f;
    const RectF pill(S(x), S(y), S(width), S(h));
    FillRound(graphics, fill, pill, S(h / 2.0f));
    DrawT(graphics, text, font, textColor, F(x, y, width, h), StringAlignmentCenter, false);
}

void DrawSwitch(Graphics& graphics, REAL x, REAL y, bool on) {
    const RectF track(S(x), S(y), S(40), S(22));
    FillRound(graphics, on ? Ink() : Color(255, 224, 226, 232), track, S(11));
    const REAL knobX = on ? x + 40 - 3 - 16 : x + 3;
    SolidBrush white(Canvas());
    graphics.FillEllipse(&white, S(knobX), S(y + 3), S(16), S(16));
}

void DrawArrowRight(Graphics& graphics, REAL x, REAL y, Color color) {
    Pen pen(color, std::max<REAL>(1.2f, S(1.3f)));
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    graphics.DrawLine(&pen, S(x), S(y), S(x + 5), S(y + 5));
    graphics.DrawLine(&pen, S(x + 5), S(y + 5), S(x), S(y + 10));
}

void DrawChevron(Graphics& graphics, REAL cx, REAL cy, bool up, Color color) {
    Pen pen(color, std::max<REAL>(1.2f, S(1.4f)));
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    const REAL arm = S(3.5f);
    const REAL offset = up ? S(1.8f) : -S(1.8f);
    graphics.DrawLine(&pen, cx - arm, cy + offset, cx, cy - offset);
    graphics.DrawLine(&pen, cx, cy - offset, cx + arm, cy + offset);
}

void DrawCloseX(Graphics& graphics, REAL cx, REAL cy, Color color) {
    Pen pen(color, std::max<REAL>(1.2f, S(1.4f)));
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    const REAL arm = S(5);
    graphics.DrawLine(&pen, cx - arm, cy - arm, cx + arm, cy + arm);
    graphics.DrawLine(&pen, cx - arm, cy + arm, cx + arm, cy - arm);
}

void DrawMinimize(Graphics& graphics, REAL cx, REAL cy, Color color) {
    Pen pen(color, std::max<REAL>(1.2f, S(1.4f)));
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    graphics.DrawLine(&pen, cx - S(5), cy + S(2), cx + S(5), cy + S(2));
}

void DrawMaximize(Graphics& graphics, REAL cx, REAL cy, Color color, bool restore) {
    Pen pen(color, std::max<REAL>(1.2f, S(1.3f)));
    const REAL size = S(9);
    if (restore) {
        // 还原：两个错位的小方框
        graphics.DrawRectangle(&pen, cx - size / 2 - S(1), cy - size / 2 - S(1), size, size);
        graphics.DrawRectangle(&pen, cx - size / 2 + S(1), cy - size / 2 + S(1), size, size);
    } else {
        graphics.DrawRectangle(&pen, cx - size / 2, cy - size / 2, size, size);
    }
}

void DrawBadge(Graphics& graphics, REAL x, REAL y, REAL size) {
    DrawBrandIcon(graphics, x, y, size);
}

void AddHot(int id, int index, const RectF& r) {
    HotRect hot;
    hot.id = id;
    hot.index = index;
    hot.rect = ToRect(r);
    g_cc.hot.push_back(hot);
}

const HotRect* HotAt(POINT pt) {
    // 后添加的控件在上层，反向扫描
    for (auto it = g_cc.hot.rbegin(); it != g_cc.hot.rend(); ++it) {
        if (PtInRect(&it->rect, pt)) return &*it;
    }
    return nullptr;
}

// ---------------------------------------------------------------- 子控件
void ApplyEditFont() {
    if (g_cc.editFont) DeleteObject(g_cc.editFont);
    const int height = static_cast<int>(std::lround(13.0 * g_uiScale));
    g_cc.editFont = CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                BodyFamily());
    for (HWND edit : {g_cc.searchEdit, g_cc.cityEdit}) {
        if (edit) SendMessageW(edit, WM_SETFONT,
                               reinterpret_cast<WPARAM>(g_cc.editFont), TRUE);
    }
}

// 单行 EDIT 的文字默认贴着控件顶端；把控件缩到一行文字的高度并放在
// 36px 视觉底框正中，搜索框上下的留白才会一样。
void PlaceEditInBox(HWND edit, const RECT& box) {
    if (!edit) return;
    int lineHeight = static_cast<int>(std::lround(20.0 * g_uiScale));
    if (HFONT font = reinterpret_cast<HFONT>(SendMessageW(edit, WM_GETFONT, 0, 0))) {
        HDC dc = GetDC(edit);
        HGDIOBJ previous = SelectObject(dc, font);
        TEXTMETRICW metrics{};
        if (GetTextMetricsW(dc, &metrics)) lineHeight = metrics.tmHeight;
        SelectObject(dc, previous);
        ReleaseDC(edit, dc);
    }
    const int boxHeight = box.bottom - box.top - 2;
    const int height = std::min(
        boxHeight, lineHeight + static_cast<int>(std::lround(4.0 * g_uiScale)));
    // 文字在 EDIT 里是按字体行高居中，字形本身偏上；整体下移 2 逻辑像素，
    // 让上下留白在视觉上一致。
    const int top = box.top + 1 + (boxHeight - height) / 2 +
                    static_cast<int>(std::lround(2.0 * g_uiScale));
    SetWindowPos(edit, HWND_TOP, box.left + 1, top, box.right - box.left - 2, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

std::wstring EditText(HWND edit) {
    if (!edit) return L"";
    const int length = GetWindowTextLengthW(edit);
    if (length <= 0) return L"";
    std::wstring text(static_cast<size_t>(length), L'\0');
    GetWindowTextW(edit, text.data(), length + 1);
    return text;
}

void SetEditText(HWND edit, const std::wstring& text) {
    if (!edit) return;
    g_cc.suppressEditChange = true;
    SetWindowTextW(edit, text.c_str());
    g_cc.suppressEditChange = false;
}

const wchar_t* kSearchPlaceholder = L"搜索开始菜单应用…";
const wchar_t* kCityPlaceholder = L"输入城市，例如 上海";

std::wstring SearchQuery() {
    if (g_cc.searchIsPlaceholder) return L"";
    return EditText(g_cc.searchEdit);
}

std::wstring CityValue() {
    if (g_cc.cityIsPlaceholder) return L"";
    return EditText(g_cc.cityEdit);
}

void ResetSearchPlaceholder(bool focus) {
    if (!g_cc.searchEdit) return;
    if (!focus && EditText(g_cc.searchEdit).empty()) {
        g_cc.searchIsPlaceholder = true;
        SetEditText(g_cc.searchEdit, kSearchPlaceholder);
    }
    InvalidateRect(g_cc.window, nullptr, FALSE);
}

void ShowToast(const std::wstring& text) {
    g_cc.toast = text;
    g_cc.toastUntil = GetTickCount64() + kToastMs;
    if (g_cc.window) SetTimer(g_cc.window, kToastTimerId, kToastMs, nullptr);
    if (g_cc.window) InvalidateRect(g_cc.window, nullptr, FALSE);
}

// ---------------------------------------------------------------- 检查更新
struct DownloadOutcome {
    bool ok = false;
    std::wstring path;
    std::wstring error;
};

void BeginUpdateCheck() {
    if (g_cc.updateState == 1) return;
    g_cc.updateState = 1;
    if (g_cc.window) InvalidateRect(g_cc.window, nullptr, FALSE);
    const HWND window = g_cc.window;
    auto alive = g_aliveToken;
    std::thread([window, alive]() {
        auto* check = new mi::UpdateCheck(mi::CheckLatestRelease());
        if (!alive || !alive->load() ||
            !PostMessageW(window, kCCUpdateReady, 0,
                          reinterpret_cast<LPARAM>(check))) {
            delete check;
        }
    }).detach();
}

// 在后台把安装包下载到临时目录，完成后由 UI 线程启动安装程序。
void BeginUpdateDownload() {
    if (g_cc.updateState == 5 || g_cc.updateSetupUrl.empty()) return;
    g_cc.updateState = 5;
    g_cc.updateProgress = 0;
    if (g_cc.window) InvalidateRect(g_cc.window, nullptr, FALSE);
    const HWND window = g_cc.window;
    auto alive = g_aliveToken;
    const std::wstring url = g_cc.updateSetupUrl;
    const std::wstring fallback = g_cc.updateSetupFallbackUrl;
    const std::wstring latest = g_cc.updateLatest;
    std::thread([window, alive, url, fallback, latest]() {
        wchar_t temp[MAX_PATH]{};
        const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(temp)), temp);
        std::wstring path =
            length > 0 ? std::wstring(temp, length) : std::wstring();
        path += L"WinIsland-Setup-" + latest + L".exe";

        int lastPercent = -1;
        const auto onProgress = [&](unsigned long long received,
                                    unsigned long long total) {
            if (total == 0) return;
            const int percent = static_cast<int>(received * 100 / total);
            if (percent == lastPercent) return;
            lastPercent = percent;
            if (alive && alive->load()) {
                PostMessageW(window, kCCUpdateProgress, 0, percent);
            }
        };
        // 优先走 api.github.com 的资源接口：部分网络能连 API，
        // 却连不上 github.com 的下载页。失败再退回浏览器直链。
        bool ok = mi::DownloadFile(url, path, L"WinIsland/1.0",
                                   L"Accept: application/octet-stream\r\n",
                                   onProgress);
        if (!ok && !fallback.empty() && fallback != url) {
            lastPercent = -1;
            ok = mi::DownloadFile(fallback, path, L"WinIsland/1.0", L"",
                                  onProgress);
        }

        auto* outcome = new DownloadOutcome();
        outcome->ok = ok;
        outcome->path = ok ? path : L"";
        if (!ok) outcome->error = L"下载安装包失败，请检查网络后重试";
        if (!alive || !alive->load() ||
            !PostMessageW(window, kCCUpdateDownloaded, 0,
                          reinterpret_cast<LPARAM>(outcome))) {
            delete outcome;
        }
    }).detach();
}

// ---------------------------------------------------------------- 开始菜单枚举
void BeginStartMenuLoad() {
    if (g_cc.startLoading) return;
    g_cc.startLoading = true;
    g_cc.startFailed = false;
    const HWND window = g_cc.window;
    auto alive = g_aliveToken;
    std::thread([window, alive]() {
        std::vector<StartMenuApp> apps;
        // 枚举要逐个读取快捷方式（IShellLink），后台线程没有消息循环；
        // 用单线程套间会在大量 COM 调用后卡死，这里改用 MTA。
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            apps = EnumerateStartMenuApps();
            CoUninitialize();
        }
        if (!alive || !alive->load()) return;
        auto* payload = new std::vector<StartMenuApp>(std::move(apps));
        if (!PostMessageW(window, kCCStartMenuReady, 0,
                          reinterpret_cast<LPARAM>(payload))) {
            delete payload;
        }
    }).detach();
}

// 开始菜单结果的图标：按 command 缓存，只在行可见时加载。
// 打包应用（shell:AppsFolder\...）走 PIDL 解析，普通快捷方式走文件路径。
Bitmap* StartMenuIcon(const StartMenuApp& app) {
    const auto cached = g_cc.startIcons.find(app.command);
    if (cached != g_cc.startIcons.end()) return cached->second;
    const std::wstring& source = app.icon.empty() ? app.command : app.icon;
    const bool parsingName = source.rfind(L"shell:", 0) == 0;
    Bitmap* icon = LoadShellIconBitmap(source, parsingName);
    g_cc.startIcons.emplace(app.command, icon);
    return icon;
}

bool EndsWithNoCase(const std::wstring& text, const wchar_t* suffix) {
    const size_t length = wcslen(suffix);
    return text.size() > length &&
           _wcsicmp(text.c_str() + text.size() - length, suffix) == 0;
}

std::wstring LowerCopy(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(), towlower);
    return text;
}

std::wstring ShortcutUrl(const std::wstring& path) {
    wchar_t url[2048]{};
    GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", url,
                             static_cast<DWORD>(std::size(url)), path.c_str());
    return url;
}

// 同一个应用可能以不同形式出现：桌面 .lnk、开始菜单 .lnk、裸 exe 名、
// shell:AppsFolder\AUMID。这里统一解析到可比较的键。
std::wstring CommandKey(const std::wstring& command) {
    if (command.empty()) return L"";
    const auto cached = g_cc.commandKeys.find(command);
    if (cached != g_cc.commandKeys.end()) return cached->second;

    std::wstring value = command;
    if (value.rfind(L"shell:", 0) == 0) {
        value = LowerCopy(value);
        g_cc.commandKeys.emplace(command, value);
        return value;
    }
    if (EndsWithNoCase(value, L".url")) {
        const std::wstring url = ShortcutUrl(value);
        if (!url.empty()) value = url;
    } else if (EndsWithNoCase(value, L".lnk")) {
        const std::wstring target = ResolveShortcutTarget(value);
        if (!target.empty()) value = target;
    }
    if (value.find_first_of(L"\\/") == std::wstring::npos) {
        wchar_t found[MAX_PATH * 2]{};
        if (SearchPathW(nullptr, value.c_str(), nullptr,
                        static_cast<DWORD>(std::size(found)), found, nullptr) > 0) {
            value = found;
        }
    }
    wchar_t full[MAX_PATH * 2]{};
    const DWORD length = GetFullPathNameW(value.c_str(),
                                          static_cast<DWORD>(std::size(full)), full, nullptr);
    if (length > 0 && length < std::size(full)) value = full;
    value = LowerCopy(value);
    g_cc.commandKeys.emplace(command, value);
    return value;
}

void RebuildDockKeys() {
    g_cc.dockKeys.clear();
    const auto add = [](const std::wstring& command) {
        const std::wstring key = CommandKey(command);
        if (key.empty()) return;
        if (std::find(g_cc.dockKeys.begin(), g_cc.dockKeys.end(), key) ==
            g_cc.dockKeys.end()) {
            g_cc.dockKeys.push_back(key);
        }
    };
    for (const DockItem& item : g_dockItems) {
        if (item.type == DockEntryType::Folder) {
            for (const DockItem& child : item.children) add(child.command);
        } else {
            add(item.command);
        }
    }
    g_cc.dockKeysDirty = false;
}

bool IsInDock(const std::wstring& command) {
    if (command.empty()) return false;
    if (g_cc.dockKeysDirty) RebuildDockKeys();
    const std::wstring key = CommandKey(command);
    if (key.empty()) return false;
    if (std::find(g_cc.dockKeys.begin(), g_cc.dockKeys.end(), key) !=
        g_cc.dockKeys.end()) {
        return true;
    }
    // 只有缺少完整路径的一侧才按文件名比较。以前两边都退到文件名，
    // 会让不同目录下的同名程序（例如米哈游启动器和别的启动器都叫
    // launcher.exe）被当成同一个应用，列表里误显示「已添加」。
    const size_t slash = key.find_last_of(L"\\/");
    const bool keyIsBare = slash == std::wstring::npos;
    const std::wstring base = keyIsBare ? key : key.substr(slash + 1);
    if (base.empty()) return false;
    for (const std::wstring& dockKey : g_cc.dockKeys) {
        const size_t dockSlash = dockKey.find_last_of(L"\\/");
        if (dockSlash == std::wstring::npos) {
            // Dock 里存的是裸程序名（例如 msedge.exe），当前命令解析成了完整路径
            if (_wcsicmp(dockKey.c_str(), base.c_str()) == 0) return true;
        } else if (keyIsBare) {
            // 当前命令还是裸程序名，Dock 里存的是完整路径
            if (_wcsicmp(dockKey.c_str() + dockSlash + 1, key.c_str()) == 0) {
                return true;
            }
        }
    }
    return false;
}

std::vector<const StartMenuApp*> FilteredApps() {
    std::wstring needle = SearchQuery();
    std::transform(needle.begin(), needle.end(), needle.begin(), towlower);
    std::vector<const StartMenuApp*> result;
    for (const StartMenuApp& app : g_cc.startApps) {
        if (needle.empty()) {
            result.push_back(&app);
            continue;
        }
        std::wstring name = app.name;
        std::transform(name.begin(), name.end(), name.begin(), towlower);
        if (name.find(needle) != std::wstring::npos) result.push_back(&app);
    }
    return result;
}

void CommitAddApp(const StartMenuApp& app) {
    g_cc.confirmAddCommand.clear();
    g_cc.confirmAddUntil = 0;
    if (g_cc.window) KillTimer(g_cc.window, kConfirmTimerId);
    if (AppendDockItem(app.name, app.command, app.icon)) {
        ShowToast(L"已添加「" + app.name + L"」");
    } else {
        ShowToast(L"Dock 已满（最多 64 个）");
    }
}

// 第一次点击只进入确认态，2.6 秒内再点一次才真正添加。
void RequestAddApp(const StartMenuApp& app) {
    if (IsInDock(app.command)) return;
    if (g_dockItems.size() >= static_cast<size_t>(cfg::kMaxDockItems)) {
        ShowToast(L"Dock 已满（最多 64 个）");
        return;
    }
    if (g_cc.confirmAddCommand == app.command &&
        GetTickCount64() < g_cc.confirmAddUntil) {
        CommitAddApp(app);
        return;
    }
    g_cc.confirmAddCommand = app.command;
    g_cc.confirmAddUntil = GetTickCount64() + kConfirmMs;
    if (g_cc.window) SetTimer(g_cc.window, kConfirmTimerId, kConfirmMs, nullptr);
    ShowToast(L"再点一次「确认添加」加入 Dock");
    if (g_cc.window) InvalidateRect(g_cc.window, nullptr, FALSE);
}

void AddFirstMatch() {
    const std::vector<const StartMenuApp*> matches = FilteredApps();
    if (matches.empty()) return;
    RequestAddApp(*matches.front());
}

// ---------------------------------------------------------------- 布局
struct Cards {
    RectF left;
    RectF right;
};

Cards ComputeCards(ControlCenterTab tab) {
    const REAL W = ClientW();
    const REAL H = ClientH();
    constexpr REAL margin = 28.0f;
    constexpr REAL gap = 20.0f;
    constexpr REAL top = 200.0f;
    const REAL bottom = H - 28.0f;
    const REAL avail = W - margin * 2 - gap;
    REAL leftRatio = 0.58f;
    if (tab == ControlCenterTab::Appearance) leftRatio = 0.52f;
    else if (tab == ControlCenterTab::Devices) leftRatio = 0.60f;
    else if (tab == ControlCenterTab::About) leftRatio = 0.54f;
    else if (tab == ControlCenterTab::Taskbar) leftRatio = 0.54f;
    const REAL leftWidth = std::floor(avail * leftRatio);
    Cards cards;
    cards.left = F(margin, top, leftWidth, bottom - top);
    cards.right = F(margin + leftWidth + gap, top, avail - leftWidth, bottom - top);
    return cards;
}

void DrawCard(Graphics& graphics, const RectF& r) {
    // 极淡的投影，让白卡从白底上"浮"起来一点
    FillRound(graphics, Color(8, 20, 24, 40), F(r.X, r.Y + 2, r.Width, r.Height), S(18));
    FillRound(graphics, Canvas(), r, S(18));
    OutlineRound(graphics, Hairline(), r, S(18));
}

void DrawHeader(Graphics& graphics) {
    const REAL W = ClientW();
    // 与 exe / 托盘同款的品牌图标
    DrawBadge(graphics, 28, 22, 40);
    DrawT(graphics, L"控制中心", g_cc.fonts.title, Ink(), F(84, 17, 300, 30));
    DrawT(graphics, L"WinIsland 设置与设备", g_cc.fonts.subtitle, Stone(),
          F(84, 46, 300, 18));

    // 右侧：使用说明 + 最小化 / 最大化 / 关闭
    const REAL closeX = W - 28 - 36;
    const REAL maxX = closeX - 8 - 36;
    const REAL minX = maxX - 8 - 36;
    const REAL helpW = 92;
    const REAL helpX = minX - 12 - helpW;
    const RectF helpRect(S(helpX), S(22), S(helpW), S(36));
    if (g_cc.hoverId == HotHelp) FillRound(graphics, Surface(), helpRect, S(18));
    OutlineRound(graphics, Hairline(), helpRect, S(18));
    DrawT(graphics, L"使用说明", g_cc.fonts.button, Charcoal(),
          F(helpX, 22, helpW, 36), StringAlignmentCenter, false);
    g_cc.helpRect = ToRect(helpRect);
    AddHot(HotHelp, -1, F(helpX, 22, helpW, 36));

    const auto drawCaptionButton = [&](REAL x, int id, auto drawIcon) {
        const RectF rect(S(x), S(22), S(36), S(36));
        if (g_cc.hoverId == id) FillRound(graphics, Surface(), rect, S(18));
        OutlineRound(graphics, Hairline(), rect, S(18));
        drawIcon(x + 18, 40);
    };
    drawCaptionButton(minX, HotMinimize, [&](REAL cx, REAL cy) {
        DrawMinimize(graphics, cx, cy, Steel());
    });
    drawCaptionButton(maxX, HotMaximize, [&](REAL cx, REAL cy) {
        DrawMaximize(graphics, cx, cy, Steel(), g_cc.maximized);
    });
    drawCaptionButton(closeX, HotClose, [&](REAL cx, REAL cy) {
        DrawCloseX(graphics, cx, cy, Steel());
    });
    g_cc.minimizeRect = ToRect(F(minX, 22, 36, 36));
    g_cc.maximizeRect = ToRect(F(maxX, 22, 36, 36));
    g_cc.closeRect = ToRect(F(closeX, 22, 36, 36));
    AddHot(HotMinimize, -1, F(minX, 22, 36, 36));
    AddHot(HotMaximize, -1, F(maxX, 22, 36, 36));
    AddHot(HotClose, -1, F(closeX, 22, 36, 36));

    SolidBrush hair(Hairline());
    graphics.FillRectangle(&hair, 0.0f, S(84) - 1.0f, S(W), 1.0f);
}

void DrawTabs(Graphics& graphics) {
    const REAL W = ClientW();
    constexpr REAL margin = 28.0f;
    constexpr REAL gap = 12.0f;
    constexpr REAL top = 104.0f;
    constexpr REAL height = 76.0f;
    const REAL width = (W - margin * 2 - gap * 4) / 5.0f;
    static const wchar_t* titles[] = {L"Dock", L"外观", L"设备", L"关于", L"任务栏"};
    static const wchar_t* subs[] = {L"排序与添加应用", L"玻璃 · 鱼眼 · 缩放",
                                    L"状态与快捷入口", L"启动与维护",
                                    L"透明 · 模糊 · 隐藏"};
    for (int i = 0; i < 5; ++i) {
        const RectF r(margin + i * (width + gap), top, width, height);
        const bool active = static_cast<int>(g_cc.tab) == i;
        const bool hover = g_cc.hoverId == HotTab && g_cc.hoverIndex == i;
        if (active) {
            FillRoundGradient(graphics, Accent(), AccentCyan(),
                              RectF(S(r.X), S(r.Y), S(r.Width), S(r.Height)), S(16));
        } else {
            FillRound(graphics, hover ? Surface() : Canvas(),
                      RectF(S(r.X), S(r.Y), S(r.Width), S(r.Height)), S(16));
            OutlineRound(graphics, Hairline(),
                         RectF(S(r.X), S(r.Y), S(r.Width), S(r.Height)), S(16));
        }
        DrawT(graphics, titles[i], g_cc.fonts.tabTitle, active ? Canvas() : Charcoal(),
              F(r.X + 16, r.Y + 14, r.Width - 32, 22));
        DrawT(graphics, subs[i], g_cc.fonts.tabSub, active ? Canvas() : Stone(),
              F(r.X + 16, r.Y + 40, r.Width - 32, 18));
        g_cc.tabs[i] = ToRect(r);
        AddHot(HotTab, i, r);
    }
}

void DrawPillTabs(Graphics& graphics, const RectF& track, const wchar_t* const* labels,
                  int count, int active) {
    FillRound(graphics, Surface(), track, S(12));
    const REAL each = track.Width / count;
    for (int i = 0; i < count; ++i) {
        const RectF cell(track.X + each * i + 3, track.Y + 3, each - 6, track.Height - 6);
        if (i == active) FillRound(graphics, Ink(), cell, S(10));
        DrawT(graphics, labels[i], g_cc.fonts.button, i == active ? Canvas() : Steel(),
              F(cell.X, cell.Y, cell.Width, cell.Height), StringAlignmentCenter, false);
    }
}

// ---------------------------------------------------------------- Dock 页
std::wstring ShortCommand(const DockItem& item) {
    if (item.type == DockEntryType::Folder) {
        return L"文件夹 · " + std::to_wstring(item.children.size()) + L" 项";
    }
    std::wstring command = item.command;
    const size_t slash = command.find_last_of(L"\\/");
    if (slash != std::wstring::npos && slash + 1 < command.size()) {
        command = command.substr(slash + 1);
    }
    return command;
}

void DrawDockTab(Graphics& graphics, const Cards& cards) {
    const RectF left = cards.left;
    const RectF right = cards.right;
    DrawCard(graphics, left);
    DrawCard(graphics, right);
    g_cc.addMaxScroll = 0;
    g_cc.addThumb = RECT{};

    // ---- 左卡：已固定到 Dock
    DrawT(graphics, L"已固定到 Dock", g_cc.fonts.cardTitle, Ink(),
          F(left.X + 20, left.Y + 16, left.Width - 150, 24));
    wchar_t countText[32]{};
    swprintf_s(countText, L"%d / %d", static_cast<int>(g_dockItems.size()),
               cfg::kMaxDockItems);
    DrawCapsule(graphics, countText, Accent(), Canvas(),
                left.X + left.Width - 20 - 58, left.Y + 16, 24, g_cc.fonts.caption, 10);
    DrawT(graphics, L"悬停行可调整顺序或移除", g_cc.fonts.cardSub, Stone(),
          F(left.X + 20, left.Y + 44, left.Width - 40, 18));

    const REAL viewTop = left.Y + 72;
    const REAL viewBottom = left.Y + left.Height - 16;
    const RectF viewport(left.X + 12, viewTop, left.Width - 24, viewBottom - viewTop);
    g_cc.dockViewport = ToRect(viewport);
    constexpr REAL rowH = 56.0f;
    constexpr REAL rowGap = 6.0f;
    const REAL contentH = g_dockItems.empty()
                              ? 0.0f
                              : static_cast<REAL>(g_dockItems.size()) * (rowH + rowGap);
    const REAL maxScroll = std::max<REAL>(0, contentH - (viewport.Height - 6));
    g_cc.dockScroll = static_cast<int>(
        std::clamp<REAL>(static_cast<REAL>(g_cc.dockScroll), 0, maxScroll));

    graphics.SetClip(RectF(S(viewport.X), S(viewport.Y), S(viewport.Width),
                           S(viewport.Height)));
    if (g_dockItems.empty()) {
        const REAL cx = left.X + left.Width / 2;
        DrawBrandIcon(graphics, S(cx - 22), S(left.Y + 120), S(44));
        DrawT(graphics, L"Dock 里还没有应用", g_cc.fonts.bodyBold, Charcoal(),
              F(left.X + 20, left.Y + 184, left.Width - 40, 22),
              StringAlignmentCenter, false);
        DrawT(graphics, L"在右侧从开始菜单挑一个", g_cc.fonts.caption, Stone(),
              F(left.X + 20, left.Y + 208, left.Width - 40, 18),
              StringAlignmentCenter, false);
        const RectF button(cx - 66, left.Y + 244, 132, 36);
        FillRound(graphics, Ink(), RectF(S(button.X), S(button.Y), S(button.Width),
                                         S(button.Height)), S(18));
        DrawT(graphics, L"从开始菜单添加", g_cc.fonts.button, Canvas(),
              F(button.X, button.Y, button.Width, button.Height),
              StringAlignmentCenter, false);
        AddHot(HotDockEmptyAdd, -1, button);
    } else {
        const REAL baseY = viewTop - g_cc.dockScroll;
        for (size_t i = 0; i < g_dockItems.size(); ++i) {
            const DockItem& item = g_dockItems[i];
            const REAL y = baseY + static_cast<REAL>(i) * (rowH + rowGap);
            if (y + rowH < viewTop - 2 || y > viewBottom + 2) continue;
            const RectF row(viewport.X, y, viewport.Width, rowH);
            const bool rowHover =
                (g_cc.hoverId == HotDockRow || g_cc.hoverId == HotDockUp ||
                 g_cc.hoverId == HotDockDown || g_cc.hoverId == HotDockRemove) &&
                g_cc.hoverIndex == static_cast<int>(i);
            if (rowHover) FillRound(graphics, Surface(), RectF(S(row.X), S(row.Y),
                                                              S(row.Width), S(row.Height)), S(14));

            // 图标（缓存 72px，按 34 绘制）
            const RectF iconRect(row.X + 12, y + 11, 34, 34);
            Bitmap* icon = i < g_dockIcons.size() ? g_dockIcons[i] : nullptr;
            if (icon) {
                graphics.DrawImage(icon, RectF(S(iconRect.X), S(iconRect.Y),
                                               S(iconRect.Width), S(iconRect.Height)));
            } else {
                FillRound(graphics, item.color, iconRect, S(9));
                DrawT(graphics, std::wstring(1, item.glyph), g_cc.fonts.bodyBold, Canvas(),
                      F(iconRect.X, iconRect.Y, iconRect.Width, iconRect.Height),
                      StringAlignmentCenter, false);
            }

            DrawT(graphics, item.name, g_cc.fonts.bodyBold, Ink(),
                  F(row.X + 56, y + 8, row.Width - 56 - 108, 22));
            DrawT(graphics, ShortCommand(item), g_cc.fonts.caption, Stone(),
                  F(row.X + 56, y + 30, row.Width - 56 - 108, 18));

            AddHot(HotDockRow, static_cast<int>(i),
                   F(row.X, row.Y, row.Width - 84, row.Height));

            const bool confirming = g_cc.confirmRemove == static_cast<int>(i) &&
                                    GetTickCount64() < g_cc.confirmUntil;
            const REAL buttonY = y + 16;
            const REAL right0 = row.X + row.Width - 16;
            const bool canUp = i > 0;
            const bool canDown = i + 1 < g_dockItems.size();
            const RectF removeRect(right0 - 24, buttonY, 24, 24);
            const RectF downRect(right0 - 56, buttonY, 24, 24);
            const RectF upRect(right0 - 88, buttonY, 24, 24);
            const RectF confirmRect(row.X + row.Width - 92, y + 14, 80, 28);

            if (confirming) {
                FillRound(graphics, Color(255, 222, 74, 74),
                          RectF(S(confirmRect.X), S(confirmRect.Y),
                                S(confirmRect.Width), S(confirmRect.Height)), S(14));
                DrawT(graphics, L"确认删除", g_cc.fonts.caption, Canvas(),
                      F(confirmRect.X, confirmRect.Y, confirmRect.Width, confirmRect.Height),
                      StringAlignmentCenter, false);
                AddHot(HotDockRemove, static_cast<int>(i), confirmRect);
            } else {
                if (rowHover) {
                // 悬停才画，但命中区域始终保留：否则鼠标移到按钮上时行会先"失去悬停"
                const bool removeHover = g_cc.hoverId == HotDockRemove &&
                                         g_cc.hoverIndex == static_cast<int>(i);
                FillRound(graphics, removeHover ? Color(255, 255, 236, 236) : Color(0, 0, 0, 0),
                          RectF(S(removeRect.X), S(removeRect.Y), S(removeRect.Width),
                                S(removeRect.Height)), S(12));
                DrawCloseX(graphics, removeRect.X + 12, removeRect.Y + 12,
                           removeHover ? Color(255, 206, 66, 66) : Steel());
                const bool downHover = g_cc.hoverId == HotDockDown &&
                                       g_cc.hoverIndex == static_cast<int>(i);
                const bool upHover = g_cc.hoverId == HotDockUp &&
                                     g_cc.hoverIndex == static_cast<int>(i);
                if (upHover && canUp) FillRound(graphics, SurfaceSoft(),
                    RectF(S(upRect.X), S(upRect.Y), S(upRect.Width), S(upRect.Height)), S(12));
                if (downHover && canDown) FillRound(graphics, SurfaceSoft(),
                    RectF(S(downRect.X), S(downRect.Y), S(downRect.Width), S(downRect.Height)), S(12));
                DrawChevron(graphics, upRect.X + 12, upRect.Y + 12, true,
                            canUp ? Steel() : HairlineStrong());
                DrawChevron(graphics, downRect.X + 12, downRect.Y + 12, false,
                            canDown ? Steel() : HairlineStrong());
                }
                AddHot(HotDockRemove, static_cast<int>(i), removeRect);
                AddHot(HotDockUp, static_cast<int>(i), upRect);
                AddHot(HotDockDown, static_cast<int>(i), downRect);
            }
        }
    }
    graphics.ResetClip();

    // 滚动条：可视区右侧 6px 轨道 + 可拖动的滑块（命中区加宽到 12px）
    if (maxScroll > 0) {
        const REAL trackX = viewport.X + viewport.Width - 3 - kScrollBarWidth / 2;
        const REAL trackH = viewport.Height;
        const REAL thumbH = std::max<REAL>(36, trackH * (viewport.Height / contentH));
        const REAL thumbY = viewport.Y + (trackH - thumbH) * (g_cc.dockScroll / maxScroll);
        g_cc.dockTrack = ToRect(F(trackX, viewport.Y, kScrollBarWidth, trackH));
        g_cc.dockThumb = ToRect(F(trackX, thumbY, kScrollBarWidth, thumbH));
        g_cc.dockMaxScroll = static_cast<int>(std::lround(maxScroll));
        const bool active = g_cc.hoverId == HotDockScroll || g_cc.dragScroll == 1;
        FillRound(graphics, Hairline(), RectF(S(trackX), S(viewport.Y),
                                              S(kScrollBarWidth), S(trackH)), S(3));
        FillRound(graphics, active ? Steel() : HairlineStrong(),
                  RectF(S(trackX), S(thumbY), S(kScrollBarWidth), S(thumbH)), S(3));
        AddHot(HotDockScroll, -1,
               F(viewport.X + viewport.Width - kScrollBarHitWidth, viewport.Y,
                 kScrollBarHitWidth, viewport.Height));
    } else {
        g_cc.dockTrack = RECT{};
        g_cc.dockThumb = RECT{};
        g_cc.dockMaxScroll = 0;
    }

    // ---- 右卡：添加应用
    DrawT(graphics, L"添加应用", g_cc.fonts.cardTitle, Ink(),
          F(right.X + 20, right.Y + 16, right.Width - 40, 24));
    DrawT(graphics, L"开始菜单 / 本地文件", g_cc.fonts.cardSub, Stone(),
          F(right.X + 20, right.Y + 42, right.Width - 40, 18));

    const REAL trackY = right.Y + 68;
    const RectF track(right.X + 20, trackY, right.Width - 40, 36);
    static const wchar_t* segments[] = {L"开始菜单", L"本地文件"};
    DrawPillTabs(graphics, track, segments, 2, g_cc.addMode);
    const REAL each = track.Width / 2;
    for (int i = 0; i < 2; ++i) {
        AddHot(HotSegment, i, F(track.X + each * i, track.Y, each, track.Height));
    }

    if (g_cc.addMode == 0) {
        const RectF search(right.X + 20, right.Y + 114, right.Width - 40, 36);
        // 底色由父窗口画满整个圆角框；EDIT 只负责文字，背景保持一致，
        // 这样输入框缩到一行高度也不会露出一圈白边。
        FillRound(graphics, SurfaceSoft(), RectF(S(search.X), S(search.Y),
                                                 S(search.Width), S(search.Height)), S(10));
        OutlineRound(graphics, Hairline(), RectF(S(search.X), S(search.Y),
                                                 S(search.Width), S(search.Height)), S(10));
        g_cc.searchRect = ToRect(search);
        PlaceEditInBox(g_cc.searchEdit, g_cc.searchRect);
        const RectF view(right.X + 8, right.Y + 158, right.Width - 16,
                         right.Height - 158 - 12);
        g_cc.addViewport = ToRect(view);

        if (g_cc.startFailed) {
            const RectF retry(right.X + 20, right.Y + 180, right.Width - 40, 40);
            DrawT(graphics, L"读取开始菜单失败，点击重试", g_cc.fonts.body, Steel(),
                  F(retry.X, retry.Y, retry.Width, retry.Height), StringAlignmentCenter, false);
            OutlineRound(graphics, Hairline(), RectF(S(retry.X), S(retry.Y),
                                                     S(retry.Width), S(retry.Height)), S(12));
            AddHot(HotRetryStartMenu, -1, retry);
        } else if (g_cc.startLoading || g_cc.startApps.empty()) {
            DrawT(graphics, L"正在读取开始菜单…", g_cc.fonts.body, Stone(),
                  F(view.X, view.Y + 24, view.Width, 30), StringAlignmentCenter, false);
        } else {
            const std::vector<const StartMenuApp*> matches = FilteredApps();
            constexpr REAL rowH = 48.0f;
            const REAL contentH = static_cast<REAL>(matches.size()) * rowH;
            const REAL maxScroll = std::max<REAL>(0, contentH - view.Height);
            g_cc.addScroll = static_cast<int>(
                std::clamp<REAL>(static_cast<REAL>(g_cc.addScroll), 0, maxScroll));
            graphics.SetClip(RectF(S(view.X), S(view.Y), S(view.Width), S(view.Height)));
            if (matches.empty()) {
                DrawT(graphics, L"没有匹配的应用", g_cc.fonts.body, Stone(),
                      F(view.X, view.Y + 24, view.Width, 30),
                      StringAlignmentCenter, false);
            }
            const REAL baseY = view.Y - g_cc.addScroll;
            const bool full = g_dockItems.size() >= static_cast<size_t>(cfg::kMaxDockItems);
            for (size_t i = 0; i < matches.size(); ++i) {
                const REAL y = baseY + static_cast<REAL>(i) * rowH;
                if (y + rowH < view.Y - 2 || y > view.Y + view.Height + 2) continue;
                const StartMenuApp& app = *matches[i];
                const bool hover = g_cc.hoverId == HotAddApp &&
                                   g_cc.hoverIndex == static_cast<int>(i);
                if (hover) FillRound(graphics, Surface(),
                                     RectF(S(view.X), S(y), S(view.Width), S(rowH)), S(12));
                const RectF tile(view.X + 8, y + 8, 32, 32);
                if (Bitmap* icon = StartMenuIcon(app)) {
                    graphics.DrawImage(icon, RectF(S(tile.X), S(tile.Y), S(tile.Width),
                                                   S(tile.Height)));
                } else {
                    FillRound(graphics, AccentSoft(), tile, S(9));
                    DrawT(graphics, app.name.empty() ? L"?" : std::wstring(1, app.name.front()),
                          g_cc.fonts.caption, AccentDeep(),
                          F(tile.X, tile.Y, tile.Width, tile.Height),
                          StringAlignmentCenter, false);
                }
                DrawT(graphics, app.name, g_cc.fonts.body,
                      IsInDock(app.command) ? Stone() : Ink(),
                      F(view.X + 50, y + 6, view.Width - 50 - 100, 20));
                DrawT(graphics, app.command.rfind(L"shell:AppsFolder", 0) == 0
                                    ? L"商店应用"
                                    : (app.command.rfind(L"shell:", 0) == 0 ? L"系统位置"
                                                                            : L"桌面应用"),
                      g_cc.fonts.micro, Stone(),
                      F(view.X + 50, y + 25, view.Width - 50 - 100, 16));

                const bool confirming =
                    g_cc.confirmAddCommand == app.command &&
                    GetTickCount64() < g_cc.confirmAddUntil;
                const REAL actionW = confirming ? 76.0f : 60.0f;
                const RectF action(view.X + view.Width - actionW - 12, y + 10, actionW, 28);
                if (IsInDock(app.command)) {
                    DrawT(graphics, L"已添加", g_cc.fonts.caption, Stone(),
                          F(action.X, action.Y, action.Width, action.Height),
                          StringAlignmentCenter, false);
                } else if (full) {
                    DrawT(graphics, L"已满", g_cc.fonts.caption, Stone(),
                          F(action.X, action.Y, action.Width, action.Height),
                          StringAlignmentCenter, false);
                } else {
                    FillRound(graphics, confirming ? AccentDeep()
                                                  : hover ? Color(255, 31, 124, 184)
                                                          : Color(255, 233, 241, 255),
                              RectF(S(action.X), S(action.Y), S(action.Width),
                                    S(action.Height)), S(14));
                    DrawT(graphics, confirming ? L"确认添加" : L"添加", g_cc.fonts.caption,
                          confirming ? Canvas() : hover ? Canvas() : AccentDeep(),
                          F(action.X, action.Y, action.Width, action.Height),
                          StringAlignmentCenter, false);
                    AddHot(HotAddApp, static_cast<int>(i), action);
                }
                AddHot(HotAddApp, static_cast<int>(i),
                       F(view.X, y, view.Width, rowH));
            }
            graphics.ResetClip();
            if (maxScroll > 0) {
                const REAL trackX = view.X + view.Width - 3 - kScrollBarWidth / 2;
                const REAL thumbH = std::max<REAL>(36, view.Height * (view.Height / contentH));
                const REAL thumbY = view.Y + (view.Height - thumbH) * (g_cc.addScroll / maxScroll);
                g_cc.addTrack = ToRect(F(trackX, view.Y, kScrollBarWidth, view.Height));
                g_cc.addThumb = ToRect(F(trackX, thumbY, kScrollBarWidth, thumbH));
                g_cc.addMaxScroll = static_cast<int>(std::lround(maxScroll));
                const bool active = g_cc.hoverId == HotAddScroll || g_cc.dragScroll == 2;
                FillRound(graphics, Hairline(), RectF(S(trackX), S(view.Y),
                                                      S(kScrollBarWidth), S(view.Height)), S(3));
                FillRound(graphics, active ? Steel() : HairlineStrong(),
                          RectF(S(trackX), S(thumbY), S(kScrollBarWidth), S(thumbH)), S(3));
                AddHot(HotAddScroll, -1,
                       F(view.X + view.Width - kScrollBarHitWidth, view.Y,
                         kScrollBarHitWidth, view.Height));
            } else {
                g_cc.addTrack = RECT{};
                g_cc.addThumb = RECT{};
                g_cc.addMaxScroll = 0;
            }
        }
        if (g_cc.searchEdit) ShowWindow(g_cc.searchEdit, SW_SHOWNA);
    } else {
        if (g_cc.searchEdit) ShowWindow(g_cc.searchEdit, SW_HIDE);
        const RectF drop(right.X + 20, right.Y + 114, right.Width - 40, right.Height - 114 - 20);
        GraphicsPath dashed;
        AddRoundRect(dashed, S(drop.X), S(drop.Y), S(drop.Width), S(drop.Height), S(16));
        Pen pen(HairlineStrong(), std::max<REAL>(1.0f, S(1.2f)));
        pen.SetDashStyle(DashStyleDash);
        graphics.DrawPath(&pen, &dashed);
        DrawT(graphics, L"把 exe / lnk / url 拖到这里", g_cc.fonts.body, Charcoal(),
              F(drop.X, drop.Y + drop.Height / 2 - 40, drop.Width, 22),
              StringAlignmentCenter, false);
        DrawT(graphics, L"也可以直接浏览选择", g_cc.fonts.caption, Stone(),
              F(drop.X, drop.Y + drop.Height / 2 - 16, drop.Width, 18),
              StringAlignmentCenter, false);
        const RectF browse(drop.X + drop.Width / 2 - 62, drop.Y + drop.Height / 2 + 24,
                           124, 36);
        FillRound(graphics, Ink(), RectF(S(browse.X), S(browse.Y), S(browse.Width),
                                         S(browse.Height)), S(18));
        DrawT(graphics, L"点击浏览…", g_cc.fonts.button, Canvas(),
              F(browse.X, browse.Y, browse.Width, browse.Height),
              StringAlignmentCenter, false);
        AddHot(HotBrowse, -1, browse);
    }
}

// ---------------------------------------------------------------- 外观页
void DrawAppearanceTab(Graphics& graphics, const Cards& cards) {
    const RectF left = cards.left;
    const RectF right = cards.right;
    DrawCard(graphics, left);
    DrawCard(graphics, right);

    DrawT(graphics, L"外观", g_cc.fonts.cardTitle, Ink(),
          F(left.X + 20, left.Y + 16, left.Width - 40, 24));
    DrawT(graphics, L"更改会立即应用并写入 settings.ini", g_cc.fonts.cardSub, Stone(),
          F(left.X + 20, left.Y + 42, left.Width - 40, 18));

    // 玻璃透明度
    DrawT(graphics, L"玻璃透明度", g_cc.fonts.micro, Steel(),
          F(left.X + 20, left.Y + 72, left.Width - 40, 16));
    static const wchar_t* glassLabels[] = {L"高透明", L"平衡", L"清晰"};
    const REAL glassGap = 10;
    const REAL glassW = (left.Width - 40 - glassGap * 2) / 3;
    for (int i = 0; i < 3; ++i) {
        const RectF tile(left.X + 20 + i * (glassW + glassGap), left.Y + 92, glassW, 62);
        const bool active = CurrentGlassLevel() == i;
        FillRound(graphics, SurfaceSoft(), RectF(S(tile.X), S(tile.Y), S(tile.Width),
                                                 S(tile.Height)), S(12));
        // 用深色胶囊的透明度示意三档玻璃：底色透出得越少，观感越"清晰"
        const BYTE alpha = i == 0 ? 80 : (i == 1 ? 150 : 226);
        FillRound(graphics, Color(alpha, 28, 30, 38),
                  F(tile.X + 14, tile.Y + 14, tile.Width - 28, 18), S(9));
        if (active) OutlineRound(graphics, Accent(), RectF(S(tile.X), S(tile.Y),
                                                           S(tile.Width), S(tile.Height)),
                                 S(12), 2.0f);
        DrawT(graphics, glassLabels[i], g_cc.fonts.caption,
              active ? Ink() : Steel(),
              F(tile.X, tile.Y + 38, tile.Width, 18), StringAlignmentCenter, false);
        AddHot(HotGlass, i, tile);
    }

    // 鱼眼
    DrawT(graphics, L"Dock 鱼眼效果", g_cc.fonts.micro, Steel(),
          F(left.X + 20, left.Y + 170, left.Width - 40, 16));
    static const wchar_t* fishLabels[] = {L"关闭", L"柔和", L"强"};
    const REAL fishW = (left.Width - 40 - 20) / 3;
    for (int i = 0; i < 3; ++i) {
        const RectF pill(left.X + 20 + i * (fishW + 10), left.Y + 190, fishW, 42);
        const bool active = CurrentFisheyeLevel() == i;
        FillRound(graphics, active ? Ink() : SurfaceSoft(),
                  RectF(S(pill.X), S(pill.Y), S(pill.Width), S(pill.Height)), S(12));
        DrawT(graphics, fishLabels[i], g_cc.fonts.caption,
              active ? Canvas() : Steel(),
              F(pill.X + 12, pill.Y, 40, pill.Height), StringAlignmentNear, false);
        const REAL centerX = pill.X + pill.Width - 54;
        for (int dot = 0; dot < 5; ++dot) {
            const int distance = std::abs(dot - 2);
            REAL radius = 3.2f;
            if (i == 1 && distance == 0) radius = 5.0f;
            if (i == 1 && distance == 1) radius = 4.0f;
            if (i == 2 && distance == 0) radius = 6.4f;
            if (i == 2 && distance == 1) radius = 4.8f;
            SolidBrush brush(active ? Canvas() : Color(255, 107, 111, 126));
            graphics.FillEllipse(&brush, S(centerX + dot * 10 - radius),
                                 S(pill.Y + pill.Height / 2 - radius),
                                 S(radius * 2), S(radius * 2));
        }
        AddHot(HotFish, i, pill);
    }

    // 界面缩放
    DrawT(graphics, L"界面缩放", g_cc.fonts.micro, Steel(),
          F(left.X + 20, left.Y + 248, left.Width - 40, 16));
    struct ScalePreset { int percent; const wchar_t* label; };
    static const ScalePreset presets[] = {
        {0, L"自动"}, {110, L"110%"}, {125, L"125%"},
        {150, L"150%"}, {175, L"175%"}, {200, L"200%"}};
    const REAL scaleGap = 6;
    const REAL scaleW = (left.Width - 40 - scaleGap * 5) / 6;
    for (int i = 0; i < 6; ++i) {
        const RectF pill(left.X + 20 + i * (scaleW + scaleGap), left.Y + 268, scaleW, 34);
        const bool active = ConfiguredUiScalePercent() == presets[i].percent;
        FillRound(graphics, active ? Accent() : SurfaceSoft(),
                  RectF(S(pill.X), S(pill.Y), S(pill.Width), S(pill.Height)), S(10));
        DrawT(graphics, presets[i].label, g_cc.fonts.caption,
              active ? Canvas() : Steel(),
              F(pill.X, pill.Y, pill.Width, pill.Height),
              StringAlignmentCenter, false);
        AddHot(HotScale, presets[i].percent, pill);
    }
    wchar_t scaleInfo[96]{};
    swprintf_s(scaleInfo, L"配置 %d%% · 实际 %d%%", ConfiguredUiScalePercent(),
               CurrentUiScalePercent());
    DrawT(graphics, scaleInfo, g_cc.fonts.caption, Stone(),
          F(left.X + 20, left.Y + 310, left.Width - 40, 18));
    DrawT(graphics, L"固定档位不乘系统 DPI；自动档会同时考虑 DPI 与分辨率。",
          g_cc.fonts.caption, Stone(),
          F(left.X + 20, left.Y + 332, left.Width - 40, 34));

    // 顶部栏文字：默认白色加粗，浅色壁纸下可切成深色
    DrawT(graphics, L"顶部栏文字", g_cc.fonts.micro, Steel(),
          F(left.X + 20, left.Y + 378, left.Width - 40, 16));
    const RectF inkRow(left.X + 16, left.Y + 398, left.Width - 32, 52);
    if (g_cc.hoverId == HotMenuBarDark) {
        FillRound(graphics, Surface(), RectF(S(inkRow.X), S(inkRow.Y),
                                             S(inkRow.Width), S(inkRow.Height)), S(12));
    }
    DrawT(graphics, L"深色文字与图标", g_cc.fonts.bodyBold, Charcoal(),
          F(inkRow.X + 12, inkRow.Y + 7, inkRow.Width - 80, 20));
    DrawT(graphics, MenuBarDarkText() ? L"浅色壁纸下更清楚" : L"白色加粗，深色壁纸下更醒目",
          g_cc.fonts.caption, Stone(),
          F(inkRow.X + 12, inkRow.Y + 27, inkRow.Width - 80, 16));
    DrawSwitch(graphics, inkRow.X + inkRow.Width - 52, inkRow.Y + 15,
               MenuBarDarkText());
    AddHot(HotMenuBarDark, -1, inkRow);

    // ---- 右卡：即时预览
    DrawT(graphics, L"即时预览", g_cc.fonts.cardTitle, Ink(),
          F(right.X + 20, right.Y + 16, right.Width - 40, 24));
    DrawT(graphics, L"顶部栏与 Dock 会立刻按新设置重绘", g_cc.fonts.cardSub, Stone(),
          F(right.X + 20, right.Y + 42, right.Width - 40, 18));

    // 小灵动岛
    const BYTE islandAlpha = CurrentGlassLevel() == 0 ? 150
                            : (CurrentGlassLevel() == 1 ? 200 : 238);
    const REAL islandW = 226;
    const REAL islandX = right.X + (right.Width - islandW) / 2;
    const RectF island(islandX, right.Y + 86, islandW, 44);
    FillRound(graphics, Color(islandAlpha, 20, 22, 30),
              RectF(S(island.X), S(island.Y), S(island.Width), S(island.Height)), S(22));
    DrawT(graphics, L"↓ 1.2 MB/s     ↑ 86 KB/s", g_cc.fonts.caption,
          Color(238, 228, 233, 241),
          F(island.X, island.Y, island.Width, island.Height),
          StringAlignmentCenter, false);

    // 小 Dock 条 + 鱼眼示意
    const REAL dockW = std::min<REAL>(right.Width - 80, 300);
    const REAL dockH = 74;
    const REAL dockX = right.X + (right.Width - dockW) / 2;
    const REAL dockY = right.Y + 166;
    FillRound(graphics, Color(180, 247, 248, 250),
              RectF(S(dockX), S(dockY), S(dockW), S(dockH)), S(22));
    for (int i = 0; i < 5; ++i) {
        REAL size = 36;
        const int distance = std::abs(i - 2);
        if (CurrentFisheyeLevel() == 1 && distance == 0) size = 46;
        if (CurrentFisheyeLevel() == 1 && distance == 1) size = 40;
        if (CurrentFisheyeLevel() == 2 && distance == 0) size = 56;
        if (CurrentFisheyeLevel() == 2 && distance == 1) size = 44;
        const REAL slot = dockW / 5.0f;
        const REAL cx = dockX + slot * (i + 0.5f);
        const REAL bottom = dockY + dockH - 12;
        const RectF tile(cx - size / 2, bottom - size, size, size);
        const Color tiles[] = {
            Accent(), AccentCyan(), Ink(), AccentDeep(), Color(255, 12, 140, 170)};
        FillRound(graphics, tiles[i], RectF(S(tile.X), S(tile.Y), S(tile.Width),
                                            S(tile.Height)), S(size * 0.24f));
    }

    // 当前档位小胶囊
    static const wchar_t* glassNames[] = {L"高透明", L"平衡", L"清晰"};
    static const wchar_t* fishNames[] = {L"鱼眼关闭", L"柔和鱼眼", L"强鱼眼"};
    wchar_t chip[128]{};
    swprintf_s(chip, L"%s · %s · %d%%", glassNames[CurrentGlassLevel()],
               fishNames[CurrentFisheyeLevel()], CurrentUiScalePercent());
    DrawCapsule(graphics, chip, Surface(), Steel(), right.X + 20, right.Y + 268, 30,
                g_cc.fonts.caption, 12);
}

// ---------------------------------------------------------------- 任务栏页
void DrawTaskbarTab(Graphics& graphics, const Cards& cards) {
    const RectF left = cards.left;
    const RectF right = cards.right;
    DrawCard(graphics, left);
    DrawCard(graphics, right);

    DrawT(graphics, L"任务栏", g_cc.fonts.cardTitle, Ink(),
          F(left.X + 20, left.Y + 16, left.Width - 40, 24));
    DrawT(graphics, L"直接替换资源管理器里的任务栏背景画刷，可随时还原", g_cc.fonts.cardSub,
          Stone(), F(left.X + 20, left.Y + 42, left.Width - 40, 18));

    // 外观效果
    DrawT(graphics, L"外观效果", g_cc.fonts.micro, Steel(),
          F(left.X + 20, left.Y + 72, left.Width - 40, 16));
    static const wchar_t* effectLabels[] = {L"系统默认", L"透明", L"模糊", L"亚克力"};
    const REAL effectGap = 8;
    const REAL effectW = (left.Width - 40 - effectGap * 3) / 4;
    for (int i = 0; i < 4; ++i) {
        const RectF tile(left.X + 20 + i * (effectW + effectGap), left.Y + 92,
                         effectW, 72);
        const bool active = CurrentTaskbarEffect() == i;
        FillRound(graphics, SurfaceSoft(), RectF(S(tile.X), S(tile.Y), S(tile.Width),
                                                 S(tile.Height)), S(12));
        // 小色块示意：系统默认用浅色卡，透明用描边，模糊与亚克力依次加深
        const RectF swatch(tile.X + 12, tile.Y + 14, tile.Width - 24, 24);
        if (i == 0) {
            FillRound(graphics, Canvas(), RectF(S(swatch.X), S(swatch.Y), S(swatch.Width),
                                                S(swatch.Height)), S(7));
            OutlineRound(graphics, Hairline(), RectF(S(swatch.X), S(swatch.Y),
                                                     S(swatch.Width), S(swatch.Height)),
                         S(7));
        } else if (i == 1) {
            FillRound(graphics, Color(24, 20, 22, 30), RectF(S(swatch.X), S(swatch.Y),
                                                             S(swatch.Width), S(swatch.Height)), S(7));
            OutlineRound(graphics, HairlineStrong(), RectF(S(swatch.X), S(swatch.Y),
                                                           S(swatch.Width), S(swatch.Height)),
                         S(7));
        } else {
            const BYTE alpha = i == 2 ? 120 : 176;
            FillRound(graphics, Color(alpha, 84, 104, 138),
                      RectF(S(swatch.X), S(swatch.Y), S(swatch.Width), S(swatch.Height)),
                      S(7));
        }
        if (active) {
            OutlineRound(graphics, Accent(), RectF(S(tile.X), S(tile.Y), S(tile.Width),
                                                   S(tile.Height)), S(12), 2.0f);
        }
        DrawT(graphics, effectLabels[i], g_cc.fonts.caption,
              active ? Ink() : Steel(),
              F(tile.X, tile.Y + 45, tile.Width, 18), StringAlignmentCenter, false);
        AddHot(HotTaskbarEffect, i, tile);
    }

    // 自动隐藏
    const RectF hideRow(left.X + 16, left.Y + 184, left.Width - 32, 52);
    if (g_cc.hoverId == HotTaskbarAutoHide) {
        FillRound(graphics, Surface(), RectF(S(hideRow.X), S(hideRow.Y),
                                             S(hideRow.Width), S(hideRow.Height)), S(12));
    }
    DrawT(graphics, L"自动隐藏任务栏", g_cc.fonts.bodyBold, Charcoal(),
          F(hideRow.X + 12, hideRow.Y + 7, hideRow.Width - 80, 20));
    DrawT(graphics, TaskbarAutoHideEnabled() ? L"鼠标移开后收起，移到屏幕边缘再出现"
                                             : L"任务栏始终固定在屏幕边缘",
          g_cc.fonts.caption, Stone(),
          F(hideRow.X + 12, hideRow.Y + 27, hideRow.Width - 80, 16));
    DrawSwitch(graphics, hideRow.X + hideRow.Width - 52, hideRow.Y + 15,
               TaskbarAutoHideEnabled());
    AddHot(HotTaskbarAutoHide, -1, hideRow);

    DrawT(graphics, L"“系统默认”会原样还原 Windows 的任务栏材质。", g_cc.fonts.caption,
          Stone(), F(left.X + 20, left.Y + 252, left.Width - 40, 18));
    DrawT(graphics, L"首次切换会向资源管理器注入约 230 KB 的宿主 DLL，之后即点即换。",
          g_cc.fonts.caption, Stone(),
          F(left.X + 20, left.Y + 272, left.Width - 40, 18));

    // ---- 右卡：效果说明与预览
    DrawT(graphics, L"效果说明", g_cc.fonts.cardTitle, Ink(),
          F(right.X + 20, right.Y + 16, right.Width - 40, 24));
    DrawT(graphics, L"主屏与副屏任务栏会一起变化", g_cc.fonts.cardSub, Stone(),
          F(right.X + 20, right.Y + 42, right.Width - 40, 18));

    struct EffectInfo {
        const wchar_t* name;
        const wchar_t* detail;
        Color swatch;
    };
    const EffectInfo effects[] = {
        {L"系统默认", L"Windows 原生材质，不修改任何参数", Color(255, 242, 243, 245)},
        {L"透明", L"去掉底色，只留下图标与文字", Color(40, 30, 34, 44)},
        {L"模糊", L"毛玻璃效果，透出壁纸的明暗", Color(130, 120, 130, 150)},
        {L"亚克力", L"磨砂玻璃并叠加主题色调", Color(180, 90, 110, 140)},
    };
    for (int i = 0; i < 4; ++i) {
        const REAL rowY = right.Y + 72 + i * 52;
        const RectF swatch(right.X + 20, rowY, 40, 38);
        FillRound(graphics, effects[i].swatch, RectF(S(swatch.X), S(swatch.Y),
                                                     S(swatch.Width), S(swatch.Height)), S(9));
        if (i == 0) {
            OutlineRound(graphics, Hairline(), RectF(S(swatch.X), S(swatch.Y),
                                                     S(swatch.Width), S(swatch.Height)),
                         S(9));
        }
        DrawT(graphics, effects[i].name, g_cc.fonts.bodyBold, Charcoal(),
              F(right.X + 72, rowY + 1, right.Width - 92, 20));
        DrawT(graphics, effects[i].detail, g_cc.fonts.caption, Stone(),
              F(right.X + 72, rowY + 21, right.Width - 92, 16));
    }

    // 任务栏预览
    DrawT(graphics, L"预览", g_cc.fonts.micro, Steel(),
          F(right.X + 20, right.Y + 298, right.Width - 40, 16));
    const RectF preview(right.X + 20, right.Y + 318, right.Width - 40, 58);
    Color previewColor = Color(255, 242, 243, 245);
    switch (CurrentTaskbarEffect()) {
    case 1: previewColor = Color(26, 28, 32, 42); break;
    case 2: previewColor = Color(140, 130, 142, 160); break;
    case 3: previewColor = Color(186, 96, 116, 146); break;
    default: break;
    }
    FillRound(graphics, previewColor, RectF(S(preview.X), S(preview.Y),
                                            S(preview.Width), S(preview.Height)), S(14));
    OutlineRound(graphics, Hairline(), RectF(S(preview.X), S(preview.Y),
                                             S(preview.Width), S(preview.Height)), S(14));
    for (int i = 0; i < 4; ++i) {
        SolidBrush dot(Color(210, 70, 78, 94));
        graphics.FillEllipse(&dot, S(preview.X + 18 + i * 18),
                             S(preview.Y + preview.Height / 2 - 5), S(10), S(10));
    }
    DrawT(graphics, L"12:30", g_cc.fonts.caption, Color(220, 70, 78, 94),
          F(preview.X + preview.Width - 60, preview.Y, 44, preview.Height),
          StringAlignmentFar, false);

    DrawT(graphics, L"宿主只改背景画刷，不接管任务栏的点击和窗口管理；", g_cc.fonts.caption,
          Stone(), F(right.X + 20, right.Y + 388, right.Width - 40, 16));
    DrawT(graphics, L"退出 WinIsland 时会自动还原系统材质。", g_cc.fonts.caption,
          Stone(), F(right.X + 20, right.Y + 406, right.Width - 40, 16));
}

// ---------------------------------------------------------------- 设备页
Color DeviceStateColor(const mi::DeviceEntry& device) {
    if (device.present) {
        return device.bluetooth ? Color(255, 46, 160, 67) : Accent();
    }
    return device.paired ? Color(255, 196, 146, 30) : Stone();
}

void DrawDevicesTab(Graphics& graphics, const Cards& cards) {
    const RectF left = cards.left;
    const RectF right = cards.right;
    DrawCard(graphics, left);
    DrawCard(graphics, right);

    DrawT(graphics, L"已连接设备", g_cc.fonts.cardTitle, Ink(),
          F(left.X + 20, left.Y + 16, left.Width - 120, 24));
    const RectF refresh(left.X + left.Width - 20 - 68, left.Y + 14, 68, 30);
    if (g_cc.hoverId == HotRefresh) FillRound(graphics, Surface(),
        RectF(S(refresh.X), S(refresh.Y), S(refresh.Width), S(refresh.Height)), S(15));
    OutlineRound(graphics, Hairline(), RectF(S(refresh.X), S(refresh.Y),
                                             S(refresh.Width), S(refresh.Height)), S(15));
    DrawT(graphics, L"刷新", g_cc.fonts.caption, Charcoal(),
          F(refresh.X, refresh.Y, refresh.Width, refresh.Height),
          StringAlignmentCenter, false);
    AddHot(HotRefresh, -1, refresh);
    DrawT(graphics, L"点击设备行可打开 Windows 蓝牙设置", g_cc.fonts.cardSub, Stone(),
          F(left.X + 20, left.Y + 44, left.Width - 40, 18));

    const mi::DeviceEntry* devices[] = {&g_deviceMouse, &g_deviceKeyboard, &g_deviceHeadset};
    static const wchar_t* labels[] = {L"鼠标", L"键盘", L"耳机"};
    const REAL rowTop = left.Y + 74;
    for (int i = 0; i < 3; ++i) {
        const mi::DeviceEntry& device = *devices[i];
        const RectF row(left.X + 16, rowTop + i * 112, left.Width - 32, 104);
        const bool hover = g_cc.hoverId == HotDeviceRow && g_cc.hoverIndex == i;
        FillRound(graphics, hover ? SurfaceSoft() : Surface(),
                  RectF(S(row.X), S(row.Y), S(row.Width), S(row.Height)), S(14));
        OutlineRound(graphics, HairlineSoft(), RectF(S(row.X), S(row.Y), S(row.Width),
                                                     S(row.Height)), S(14));
        DrawDeviceGlyph(graphics, i, S(row.X + 38), S(row.Y + 52), S(26),
                        Color(255, 85, 90, 106));
        DrawT(graphics, labels[i], g_cc.fonts.caption, Stone(),
              F(row.X + 74, row.Y + 14, 100, 16), StringAlignmentNear, false);
        DrawT(graphics, device.name.empty() ? L"—" : device.name, g_cc.fonts.bodyBold,
              Ink(), F(row.X + 74, row.Y + 32, row.Width - 74 - 100, 20));
        DrawT(graphics, mi::DescribeDevice(device), g_cc.fonts.caption, Steel(),
              F(row.X + 74, row.Y + 54, row.Width - 74 - 100, 16), StringAlignmentNear, false);

        // 状态胶囊
        const std::wstring status = mi::DescribeDevice(device);
        const Color stateColor = DeviceStateColor(device);
        RectF statusSize;
        StringFormat measure;
        measure.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
        graphics.MeasureString(status.c_str(), -1, g_cc.fonts.micro, PointF(0, 0), &measure,
                               &statusSize);
        const REAL pillW = statusSize.Width + 20;
        const RectF pill(row.X + row.Width - 16 - pillW, row.Y + 14, pillW, 22);
        FillRound(graphics, Color(28, stateColor.GetR(), stateColor.GetG(), stateColor.GetB()),
                  RectF(S(pill.X), S(pill.Y), S(pill.Width), S(pill.Height)), S(11));
        DrawT(graphics, status, g_cc.fonts.micro, stateColor,
              F(pill.X, pill.Y, pill.Width, pill.Height), StringAlignmentCenter, false);

        // 电量
        if (device.present && device.battery >= 0) {
            const REAL barX = row.X + 74;
            const REAL barY = row.Y + 78;
            const REAL barW = row.Width - 74 - 74;
            FillRound(graphics, Hairline(), RectF(S(barX), S(barY), S(barW), S(6)), S(3));
            const REAL fillW = std::max<REAL>(3, barW * device.battery / 100.0f);
            FillRound(graphics, stateColor, RectF(S(barX), S(barY), S(fillW), S(6)), S(3));
            wchar_t percent[16]{};
            swprintf_s(percent, L"%d%%", device.battery);
            DrawT(graphics, percent, g_cc.fonts.micro, Steel(),
                  F(row.X + row.Width - 62, row.Y + 68, 46, 18),
                  StringAlignmentFar, false);
            if (device.charging) {
                DrawT(graphics, L"充电中", g_cc.fonts.micro, Stone(),
                      F(barX, row.Y + 84, 100, 14), StringAlignmentNear, false);
            }
        } else {
            DrawT(graphics, L"电量 —", g_cc.fonts.micro, Stone(),
                  F(row.X + 74, row.Y + 74, 120, 18), StringAlignmentNear, false);
        }
        AddHot(HotDeviceRow, i, row);
    }

    DrawT(graphics, L"仅显示 Windows 已连接的设备；控制中心不会配对或安装驱动。",
          g_cc.fonts.caption, Stone(),
          F(left.X + 20, left.Y + left.Height - 40, left.Width - 40, 18));

    // ---- 右卡：快速链接
    DrawT(graphics, L"快速链接", g_cc.fonts.cardTitle, Ink(),
          F(right.X + 20, right.Y + 16, right.Width - 40, 24));
    DrawT(graphics, L"跳到 Windows 自带的设置页", g_cc.fonts.cardSub, Stone(),
          F(right.X + 20, right.Y + 42, right.Width - 40, 18));

    struct Link { const wchar_t* label; const wchar_t* detail; const wchar_t* target; };
    static const Link links[] = {
        {L"蓝牙和设备设置", L"配对、连接与删除设备", L"ms-settings:bluetooth"},
        {L"设备管理器", L"查看驱动与硬件状态", L"devmgmt.msc"},
        {L"声音设置", L"输出设备与音量", L"ms-settings:sound"},
        {L"打印机和扫描仪", L"添加或管理打印机", L"ms-settings:printers"},
    };
    const REAL linkTop = right.Y + 74;
    for (int i = 0; i < 4; ++i) {
        const RectF row(right.X + 16, linkTop + i * 60, right.Width - 32, 52);
        const bool hover = g_cc.hoverId == HotQuickLink && g_cc.hoverIndex == i;
        if (hover) FillRound(graphics, Surface(),
            RectF(S(row.X), S(row.Y), S(row.Width), S(row.Height)), S(12));
        DrawT(graphics, links[i].label, g_cc.fonts.bodyBold, Charcoal(),
              F(row.X + 12, row.Y + 7, row.Width - 44, 20));
        DrawT(graphics, links[i].detail, g_cc.fonts.caption, Stone(),
              F(row.X + 12, row.Y + 27, row.Width - 44, 16));
        DrawArrowRight(graphics, row.X + row.Width - 20, row.Y + 20, Steel());
        AddHot(HotQuickLink, i, row);
    }
    DrawT(graphics, L"驱动与配对由 Windows 负责，WinIsland 只读取状态。",
          g_cc.fonts.caption, Stone(),
          F(right.X + 20, right.Y + right.Height - 40, right.Width - 40, 18));
}

// ---------------------------------------------------------------- 关于页
void DrawAboutTab(Graphics& graphics, const Cards& cards) {
    const RectF left = cards.left;
    const RectF right = cards.right;
    DrawCard(graphics, left);
    DrawCard(graphics, right);

    // 左卡：品牌 + 链接
    const REAL centerX = left.X + left.Width / 2;
    DrawBadge(graphics, centerX - 36, left.Y + 38, 72);
    DrawT(graphics, L"WinIsland", g_cc.fonts.big, Ink(),
          F(left.X + 20, left.Y + 122, left.Width - 40, 32), StringAlignmentCenter, false);
    DrawT(graphics, L"版本 " + mi::AppVersionText(), g_cc.fonts.caption, Stone(),
          F(left.X + 20, left.Y + 156, left.Width - 40, 18), StringAlignmentCenter, false);
    DrawT(graphics, L"Windows 桌面风格组件：顶部栏、灵动岛与 Dock。",
          g_cc.fonts.caption, Steel(),
          F(left.X + 30, left.Y + 184, left.Width - 60, 20),
          StringAlignmentCenter, false);

    struct LinkRow { const wchar_t* label; int id; };
    static const LinkRow rows[] = {
        {L"打开使用说明", HotLinkHelp},
        {L"打开程序目录", HotLinkFolder},
        {L"打开 settings.ini", HotLinkSettings},
        {L"打开 dock.ini", HotLinkDockIni},
    };
    const REAL rowTop = left.Y + 226;
    for (int i = 0; i < 4; ++i) {
        const RectF row(left.X + 20, rowTop + i * 46, left.Width - 40, 40);
        const bool hover = g_cc.hoverId == rows[i].id;
        FillRound(graphics, hover ? Surface() : SurfaceSoft(),
                  RectF(S(row.X), S(row.Y), S(row.Width), S(row.Height)), S(10));
        OutlineRound(graphics, HairlineSoft(), RectF(S(row.X), S(row.Y), S(row.Width),
                                                     S(row.Height)), S(10));
        DrawT(graphics, rows[i].label, g_cc.fonts.body, Charcoal(),
              F(row.X + 14, row.Y, row.Width - 44, row.Height), StringAlignmentNear, false);
        DrawArrowRight(graphics, row.X + row.Width - 22, row.Y + 15, Steel());
        AddHot(rows[i].id, -1, row);
    }

    // 检查更新：右侧显示本次检查的状态，有新版本时整行点击即打开下载页
    const RectF updateRow(left.X + 20, rowTop + 4 * 46, left.Width - 40, 40);
    const bool updateHover = g_cc.hoverId == HotCheckUpdate;
    FillRound(graphics, updateHover ? Surface() : SurfaceSoft(),
              RectF(S(updateRow.X), S(updateRow.Y), S(updateRow.Width),
                    S(updateRow.Height)), S(10));
    OutlineRound(graphics, HairlineSoft(), RectF(S(updateRow.X), S(updateRow.Y),
                                                 S(updateRow.Width), S(updateRow.Height)),
                 S(10));
    DrawT(graphics, L"检查更新", g_cc.fonts.body, Charcoal(),
          F(updateRow.X + 14, updateRow.Y, updateRow.Width - 280, updateRow.Height),
          StringAlignmentNear, false);
    std::wstring updateStatus = L"点击检查";
    Color updateColor = Stone();
    switch (g_cc.updateState) {
    case 1: updateStatus = L"正在检查…"; break;
    case 2: updateStatus = L"已是最新版本"; break;
    case 3:
        updateStatus = L"发现 v" + g_cc.updateLatest + L"，点击更新";
        updateColor = Accent();
        break;
    case 4: updateStatus = L"检查失败，点击重试"; break;
    case 5:
        updateStatus = g_cc.updateProgress > 0
            ? L"正在下载 " + std::to_wstring(g_cc.updateProgress) + L"%"
            : L"正在下载…";
        updateColor = Accent();
        break;
    case 6:
        updateStatus = L"安装包已下载，点击运行";
        updateColor = Accent();
        break;
    default: break;
    }
    DrawT(graphics, updateStatus, g_cc.fonts.caption, updateColor,
          F(updateRow.X + updateRow.Width - 280, updateRow.Y, 266, updateRow.Height),
          StringAlignmentFar, false);
    AddHot(HotCheckUpdate, -1, updateRow);

    DrawT(graphics, L"控制中心与使用说明都从程序目录读取配置。", g_cc.fonts.caption, Stone(),
          F(left.X + 20, left.Y + left.Height - 36, left.Width - 40, 18));

    // 右卡：启动与维护
    DrawT(graphics, L"启动与维护", g_cc.fonts.cardTitle, Ink(),
          F(right.X + 20, right.Y + 16, right.Width - 40, 24));
    DrawT(graphics, L"开机启动写入当前用户注册表，不需要管理员权限。",
          g_cc.fonts.cardSub, Stone(),
          F(right.X + 20, right.Y + 42, right.Width - 40, 18));

    // 开机启动
    const RectF startupRow(right.X + 16, right.Y + 72, right.Width - 32, 52);
    if (g_cc.hoverId == HotStartup) FillRound(graphics, Surface(),
        RectF(S(startupRow.X), S(startupRow.Y), S(startupRow.Width), S(startupRow.Height)), S(12));
    DrawT(graphics, L"开机启动 WinIsland", g_cc.fonts.bodyBold, Charcoal(),
          F(startupRow.X + 12, startupRow.Y + 7, startupRow.Width - 80, 20));
    DrawT(graphics, IsStartupEnabled() ? L"已加入 HKCU\\...\\Run" : L"当前不随 Windows 启动",
          g_cc.fonts.caption, Stone(),
          F(startupRow.X + 12, startupRow.Y + 27, startupRow.Width - 80, 16));
    DrawSwitch(graphics, startupRow.X + startupRow.Width - 52, startupRow.Y + 15,
               IsStartupEnabled());
    AddHot(HotStartup, -1, startupRow);

    // Dock 显隐
    const RectF dockRow(right.X + 16, right.Y + 128, right.Width - 32, 52);
    if (g_cc.hoverId == HotDockSwitch) FillRound(graphics, Surface(),
        RectF(S(dockRow.X), S(dockRow.Y), S(dockRow.Width), S(dockRow.Height)), S(12));
    DrawT(graphics, L"显示 Dock", g_cc.fonts.bodyBold, Charcoal(),
          F(dockRow.X + 12, dockRow.Y + 7, dockRow.Width - 80, 20));
    DrawT(graphics, DockVisible() ? L"当前显示在桌面底部" : L"当前已隐藏",
          g_cc.fonts.caption, Stone(),
          F(dockRow.X + 12, dockRow.Y + 27, dockRow.Width - 80, 16));
    DrawSwitch(graphics, dockRow.X + dockRow.Width - 52, dockRow.Y + 15, DockVisible());
    AddHot(HotDockSwitch, -1, dockRow);

    SolidBrush hair(Hairline());
    graphics.FillRectangle(&hair, S(right.X + 20), S(right.Y + 194),
                           S(right.Width - 40), 1.0f);

    // 天气
    DrawT(graphics, L"天气城市", g_cc.fonts.micro, Steel(),
          F(right.X + 20, right.Y + 208, right.Width - 40, 16));
    const RectF autoRow(right.X + 16, right.Y + 228, right.Width - 32, 44);
    if (g_cc.hoverId == HotAutoLocation) FillRound(graphics, Surface(),
        RectF(S(autoRow.X), S(autoRow.Y), S(autoRow.Width), S(autoRow.Height)), S(10));
    DrawT(graphics, L"自动定位城市", g_cc.fonts.body, Charcoal(),
          F(autoRow.X + 12, autoRow.Y, autoRow.Width - 80, autoRow.Height),
          StringAlignmentNear, false);
    DrawSwitch(graphics, autoRow.X + autoRow.Width - 52, autoRow.Y + 11,
               WeatherAutoLocation());
    AddHot(HotAutoLocation, -1, autoRow);

    const RectF cityBox(right.X + 20, right.Y + 280, right.Width - 40 - 104, 36);
    g_cc.cityEditRect = ToRect(cityBox);
    if (g_cc.cityEdit && g_cc.window) {
        FillRound(graphics, SurfaceSoft(), RectF(S(cityBox.X), S(cityBox.Y),
                                                 S(cityBox.Width), S(cityBox.Height)), S(10));
        OutlineRound(graphics, Hairline(), RectF(S(cityBox.X), S(cityBox.Y),
                                                 S(cityBox.Width), S(cityBox.Height)), S(10));
        PlaceEditInBox(g_cc.cityEdit, g_cc.cityEditRect);
    }
    const RectF save(right.X + right.Width - 20 - 92, right.Y + 280, 92, 36);
    FillRound(graphics, Ink(), RectF(S(save.X), S(save.Y), S(save.Width), S(save.Height)),
              S(18));
    DrawT(graphics, L"保存并刷新", g_cc.fonts.caption, Canvas(),
          F(save.X, save.Y, save.Width, save.Height), StringAlignmentCenter, false);
    AddHot(HotSaveWeather, -1, save);
    DrawT(graphics, WeatherAutoLocation() ? L"自动定位开启时以系统位置为准。"
                                          : L"填写城市后点保存，顶部栏会立即刷新。",
          g_cc.fonts.caption, Stone(),
          F(right.X + 20, right.Y + 322, right.Width - 40, 18));
    if (!g_cc.startupError.empty()) {
        DrawT(graphics, g_cc.startupError, g_cc.fonts.caption, Color(255, 206, 66, 66),
              F(right.X + 20, right.Y + 344, right.Width - 40, 18));
    }

    // 退出
    const RectF exit(right.X + 20, right.Y + right.Height - 64, right.Width - 40, 40);
    const bool exitHover = g_cc.hoverId == HotExit;
    FillRound(graphics, exitHover ? Color(255, 60, 60, 68) : Ink(),
              RectF(S(exit.X), S(exit.Y), S(exit.Width), S(exit.Height)), S(20));
    DrawT(graphics, L"退出 WinIsland", g_cc.fonts.button, Canvas(),
          F(exit.X, exit.Y, exit.Width, exit.Height), StringAlignmentCenter, false);
    AddHot(HotExit, -1, exit);
}

// ---------------------------------------------------------------- 合成
void DrawToast(Graphics& graphics) {
    if (g_cc.toast.empty() || GetTickCount64() >= g_cc.toastUntil) return;
    const REAL W = ClientW();
    const REAL H = ClientH();
    RectF size;
    StringFormat measure;
    measure.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    SolidBrush textBrush(Canvas());
    graphics.MeasureString(g_cc.toast.c_str(), -1, g_cc.fonts.caption, PointF(0, 0),
                           &measure, &size);
    const REAL width = size.Width + 32;
    const RectF pill(W / 2 - width / 2, H - 58, width, 32);
    FillRound(graphics, Color(242, 20, 22, 30),
              RectF(S(pill.X), S(pill.Y), S(pill.Width), S(pill.Height)), S(16));
    DrawT(graphics, g_cc.toast, g_cc.fonts.caption, Canvas(),
          F(pill.X, pill.Y, pill.Width, pill.Height), StringAlignmentCenter, false);
}

void PaintAll(Graphics& graphics) {
    g_cc.hot.clear();
    SolidBrush white(Canvas());
    graphics.FillRectangle(&white, 0, 0, g_cc.clientW, g_cc.clientH);

    DrawHeader(graphics);
    DrawTabs(graphics);

    const Cards cards = ComputeCards(g_cc.tab);
    switch (g_cc.tab) {
    case ControlCenterTab::Dock: DrawDockTab(graphics, cards); break;
    case ControlCenterTab::Appearance: DrawAppearanceTab(graphics, cards); break;
    case ControlCenterTab::Devices: DrawDevicesTab(graphics, cards); break;
    case ControlCenterTab::About: DrawAboutTab(graphics, cards); break;
    case ControlCenterTab::Taskbar: DrawTaskbarTab(graphics, cards); break;
    }
    DrawToast(graphics);
}

void Paint(HWND window) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);
    RECT client{};
    GetClientRect(window, &client);
    const int clientW = std::max(1, static_cast<int>(client.right));
    const int clientH = std::max(1, static_cast<int>(client.bottom));
    g_cc.clientW = clientW;
    g_cc.clientH = clientH;

    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, clientW, clientH);
    const HGDIOBJ previous = SelectObject(memory, bitmap);
    {
        Graphics graphics(memory);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
        graphics.ScaleTransform(g_uiScale, g_uiScale);
        PaintAll(graphics);
    }
    BitBlt(dc, 0, 0, clientW, clientH, memory, 0, 0, SRCCOPY);
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(window, &ps);
}

// ---------------------------------------------------------------- 交互
void SetRoundedCorners(bool rounded) {
    if (!g_cc.window) return;
    const DWORD preference = rounded ? 2u : 1u;  // DWMWCP_ROUND / DWMWCP_DONOTROUND
    DwmSetWindowAttribute(g_cc.window, 33, &preference, sizeof(preference));
}

void ToggleMaximize() {
    if (!g_cc.window) return;
    if (!g_cc.maximized) {
        GetWindowRect(g_cc.window, &g_cc.restoreRect);
        HMONITOR monitor = MonitorFromWindow(g_cc.window, MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof(info)};
        if (!GetMonitorInfoW(monitor, &info)) return;
        SetRoundedCorners(false);
        // 提到顶部栏之上：顶部栏是桌面层窗口，缩放时会被重新置顶，
        // 最大化后若压在控制中心上面会盖住标题栏。
        SetWindowPos(g_cc.window, HWND_TOP, info.rcWork.left, info.rcWork.top,
                     info.rcWork.right - info.rcWork.left,
                     info.rcWork.bottom - info.rcWork.top, SWP_NOACTIVATE);
        g_cc.maximized = true;
    } else {
        RECT restore = g_cc.restoreRect;
        if (restore.right - restore.left < ScalePx(900) ||
            restore.bottom - restore.top < ScalePx(640)) {
            // 缩放变化后没有可用的旧尺寸时，退回默认大小并居中
            const int width = ScalePx(1120);
            const int height = ScalePx(780);
            restore.left = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
            restore.top = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
            restore.right = restore.left + width;
            restore.bottom = restore.top + height;
        }
        SetRoundedCorners(true);
        SetWindowPos(g_cc.window, HWND_TOP, restore.left, restore.top,
                     restore.right - restore.left, restore.bottom - restore.top,
                     SWP_NOACTIVATE);
        g_cc.maximized = false;
    }
    InvalidateRect(g_cc.window, nullptr, FALSE);
}

void StartScrollDrag(int bar, POINT pt) {
    const RECT view = bar == 1 ? g_cc.dockViewport : g_cc.addViewport;
    const RECT thumb = bar == 1 ? g_cc.dockThumb : g_cc.addThumb;
    const int maxScroll = bar == 1 ? g_cc.dockMaxScroll : g_cc.addMaxScroll;
    if (maxScroll <= 0) return;
    const int thumbH = thumb.bottom - thumb.top;
    const int trackH = view.bottom - view.top;
    if (thumbH <= 0 || trackH <= thumbH) return;
    int offset = 0;
    if (PtInRect(&thumb, pt)) {
        offset = pt.y - thumb.top;
    } else {
        // 点在轨道空白处：滑块中心跳到指针位置
        offset = thumbH / 2;
        const double t = std::clamp(
            (pt.y - view.top - offset) / static_cast<double>(trackH - thumbH), 0.0, 1.0);
        const int value = static_cast<int>(std::lround(t * maxScroll));
        if (bar == 1) g_cc.dockScroll = value;
        else g_cc.addScroll = value;
    }
    g_cc.dragScroll = bar;
    g_cc.dragOffset = offset;
    SetCapture(g_cc.window);
    InvalidateRect(g_cc.window, nullptr, FALSE);
}

void UpdateScrollDrag(POINT pt) {
    const int bar = g_cc.dragScroll;
    if (bar == 0) return;
    const RECT view = bar == 1 ? g_cc.dockViewport : g_cc.addViewport;
    const RECT thumb = bar == 1 ? g_cc.dockThumb : g_cc.addThumb;
    const int maxScroll = bar == 1 ? g_cc.dockMaxScroll : g_cc.addMaxScroll;
    const int thumbH = thumb.bottom - thumb.top;
    const int span = (view.bottom - view.top) - thumbH;
    if (maxScroll <= 0 || span <= 0) return;
    const double t = std::clamp(
        (pt.y - view.top - g_cc.dragOffset) / static_cast<double>(span), 0.0, 1.0);
    const int value = static_cast<int>(std::lround(t * maxScroll));
    int& scroll = bar == 1 ? g_cc.dockScroll : g_cc.addScroll;
    if (scroll != value) {
        scroll = value;
        InvalidateRect(g_cc.window, nullptr, FALSE);
    }
}

void SwitchTab(ControlCenterTab tab, bool focusSearch = false) {
    g_cc.tab = tab;
    g_cc.hoverId = HotNone;
    g_cc.hoverIndex = -1;
    g_cc.confirmRemove = -1;
    g_cc.confirmAddCommand.clear();
    g_cc.confirmAddUntil = 0;
    g_cc.dragScroll = 0;
    if (g_cc.window) KillTimer(g_cc.window, kConfirmTimerId);
    if (g_cc.searchEdit) {
        if (tab == ControlCenterTab::Dock) {
            ShowWindow(g_cc.searchEdit, SW_SHOWNA);
        } else {
            ShowWindow(g_cc.searchEdit, SW_HIDE);
            ResetSearchPlaceholder(false);
        }
    }
    if (g_cc.cityEdit) {
        if (tab == ControlCenterTab::About) {
            const std::wstring city = WeatherCity();
            g_cc.cityIsPlaceholder = city.empty();
            SetEditText(g_cc.cityEdit, city.empty() ? kCityPlaceholder : city);
            ShowWindow(g_cc.cityEdit, SW_SHOWNA);
        } else {
            ShowWindow(g_cc.cityEdit, SW_HIDE);
        }
    }
    InvalidateRect(g_cc.window, nullptr, FALSE);
    if (focusSearch && g_cc.searchEdit) {
        SetFocus(g_cc.searchEdit);
        SendMessageW(g_cc.searchEdit, EM_SETSEL, 0, -1);
    } else {
        SetFocus(g_cc.window);
    }
}

void HandleHotClick(const HotRect& hot) {
    switch (hot.id) {
    case HotClose:
        DestroyWindow(g_cc.window);
        break;
    case HotMinimize:
        ShowWindow(g_cc.window, SW_MINIMIZE);
        break;
    case HotMaximize:
        ToggleMaximize();
        break;
    case HotHelp:
        ShowHelpWindow(g_cc.window);
        break;
    case HotTab:
        SwitchTab(static_cast<ControlCenterTab>(hot.index));
        break;
    case HotSegment:
        if (g_cc.addMode != hot.index) {
            g_cc.addMode = hot.index;
            g_cc.addScroll = 0;
            g_cc.confirmAddCommand.clear();
            g_cc.confirmAddUntil = 0;
            KillTimer(g_cc.window, kConfirmTimerId);
            if (hot.index != 0 && g_cc.searchEdit) ShowWindow(g_cc.searchEdit, SW_HIDE);
            InvalidateRect(g_cc.window, nullptr, FALSE);
        }
        break;
    case HotDockEmptyAdd:
        g_cc.addMode = 0;
        InvalidateRect(g_cc.window, nullptr, FALSE);
        if (g_cc.searchEdit) {
            SetFocus(g_cc.searchEdit);
            SendMessageW(g_cc.searchEdit, EM_SETSEL, 0, -1);
        }
        break;
    case HotBrowse: {
        const std::wstring path = PickApplicationFile(g_cc.window);
        if (!path.empty()) {
            AddDockItemFromPath(path);
            ShowToast(L"已添加到 Dock");
        }
        break;
    }
    case HotAddApp: {
        const std::vector<const StartMenuApp*> matches = FilteredApps();
        if (hot.index < 0 || hot.index >= static_cast<int>(matches.size())) break;
        RequestAddApp(*matches[hot.index]);
        break;
    }
    case HotRetryStartMenu:
        g_cc.startFailed = false;
        g_cc.startLoading = false;
        BeginStartMenuLoad();
        InvalidateRect(g_cc.window, nullptr, FALSE);
        break;
    case HotDockUp:
        if (hot.index > 0) ReorderDockItem(hot.index, hot.index - 1);
        break;
    case HotDockDown:
        if (hot.index + 1 < static_cast<int>(g_dockItems.size())) {
            ReorderDockItem(hot.index, hot.index + 1);
        }
        break;
    case HotDockRemove:
        if (g_cc.confirmRemove == hot.index && GetTickCount64() < g_cc.confirmUntil) {
            g_cc.confirmRemove = -1;
            RemoveDockApplication(hot.index);
        } else {
            g_cc.confirmRemove = hot.index;
            g_cc.confirmUntil = GetTickCount64() + 2500;
            InvalidateRect(g_cc.window, nullptr, FALSE);
            SetTimer(g_cc.window, 2, 2500, nullptr);
        }
        break;
    case HotGlass:
        SetGlassLevel(hot.index);
        ShowToast(L"已保存");
        break;
    case HotFish:
        SetFisheyeLevel(hot.index);
        ShowToast(L"已保存");
        break;
    case HotScale:
        ApplyUiScaleLive(hot.index, g_cc.window);
        ShowToast(L"已保存");
        break;
    case HotMenuBarDark:
        SetMenuBarDarkText(!MenuBarDarkText());
        ShowToast(MenuBarDarkText() ? L"顶部栏已切换为深色文字"
                                    : L"顶部栏已恢复白色加粗");
        break;
    case HotTaskbarEffect:
        SetTaskbarEffect(hot.index);
        ShowToast(hot.index == 0 ? L"已恢复系统任务栏" : L"任务栏材质已切换");
        InvalidateRect(g_cc.window, nullptr, FALSE);
        break;
    case HotTaskbarAutoHide:
        SetTaskbarAutoHideEnabled(!TaskbarAutoHideEnabled());
        ShowToast(TaskbarAutoHideEnabled() ? L"任务栏已设为自动隐藏"
                                           : L"任务栏已固定显示");
        InvalidateRect(g_cc.window, nullptr, FALSE);
        break;
    case HotRefresh:
        mi::RequestDeviceRefresh();
        ShowToast(L"正在刷新设备状态…");
        break;
    case HotDeviceRow:
        ShellExecuteW(g_cc.window, L"open", L"ms-settings:bluetooth", nullptr, nullptr,
                      SW_SHOWNORMAL);
        break;
    case HotQuickLink: {
        static const wchar_t* targets[] = {L"ms-settings:bluetooth", L"devmgmt.msc",
                                           L"ms-settings:sound", L"ms-settings:printers"};
        if (hot.index >= 0 && hot.index < 4) {
            ShellExecuteW(g_cc.window, L"open", targets[hot.index], nullptr, nullptr,
                          SW_SHOWNORMAL);
        }
        break;
    }
    case HotStartup: {
        const bool enable = !IsStartupEnabled();
        if (SetStartupEnabled(enable)) {
            g_cc.startupError.clear();
            ShowToast(enable ? L"已加入开机启动" : L"已取消开机启动");
        } else {
            g_cc.startupError = L"写入开机启动项失败，请检查注册表权限。";
            InvalidateRect(g_cc.window, nullptr, FALSE);
        }
        break;
    }
    case HotDockSwitch:
        SetDockVisible(!DockVisible());
        ShowToast(DockVisible() ? L"Dock 已显示" : L"Dock 已隐藏");
        break;
    case HotAutoLocation: {
        const bool next = !WeatherAutoLocation();
        const std::wstring city = next ? L"" : CityValue();
        if (!next && city.empty()) {
            ShowToast(L"请先填写城市");
            break;
        }
        SetWeatherPreference(city, next);
        if (g_cc.cityEdit) {
            g_cc.cityIsPlaceholder = city.empty();
            SetEditText(g_cc.cityEdit, city.empty() ? kCityPlaceholder : city);
        }
        ShowToast(L"已保存");
        break;
    }
    case HotSaveWeather: {
        const std::wstring city = CityValue();
        if (!WeatherAutoLocation() && city.empty()) {
            ShowToast(L"请先填写城市");
            break;
        }
        SetWeatherPreference(city, WeatherAutoLocation());
        ShowToast(L"已保存，正在刷新天气");
        break;
    }
    case HotCheckUpdate:
        if (g_cc.updateState == 3) {
            if (!g_cc.updateSetupUrl.empty()) {
                BeginUpdateDownload();
                ShowToast(L"正在下载安装包…");
            } else if (!g_cc.updateUrl.empty()) {
                // 没有安装包直链时退回发布页
                ShellExecuteW(g_cc.window, L"open", g_cc.updateUrl.c_str(), nullptr,
                              nullptr, SW_SHOWNORMAL);
            }
        } else if (g_cc.updateState == 5) {
            ShowToast(L"正在下载安装包…");
        } else if (g_cc.updateState == 6 && !g_cc.updateSetupPath.empty()) {
            ShellExecuteW(g_cc.window, L"open", g_cc.updateSetupPath.c_str(),
                          nullptr, nullptr, SW_SHOWNORMAL);
        } else {
            BeginUpdateCheck();
            if (g_cc.updateState == 1) ShowToast(L"正在检查更新…");
        }
        break;
    case HotLinkHelp:
        ShowHelpWindow(g_cc.window);
        break;
    case HotLinkFolder: {
        const std::wstring directory = ExecutableDirectory();
        if (!directory.empty()) {
            ShellExecuteW(g_cc.window, L"open", directory.c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL);
        }
        break;
    }
    case HotLinkSettings:
    case HotLinkDockIni: {
        const std::wstring directory = ExecutableDirectory();
        const std::wstring file =
            directory + (hot.id == HotLinkSettings ? L"settings.ini" : L"dock.ini");
        if (ShellExecuteW(g_cc.window, L"open", file.c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL) <= reinterpret_cast<HINSTANCE>(32)) {
            ShellExecuteW(g_cc.window, L"open", directory.c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL);
        }
        break;
    }
    case HotExit:
        RequestAppExit();
        break;
    default:
        break;
    }
}

void UpdateHover(POINT pt) {
    const HotRect* hot = HotAt(pt);
    const int id = hot ? hot->id : HotNone;
    const int index = hot ? hot->index : -1;
    if (id == g_cc.hoverId && index == g_cc.hoverIndex) return;
    g_cc.hoverId = id;
    g_cc.hoverIndex = index;
    TRACKMOUSEEVENT track{};
    track.cbSize = sizeof(track);
    track.dwFlags = TME_LEAVE;
    track.hwndTrack = g_cc.window;
    TrackMouseEvent(&track);
    InvalidateRect(g_cc.window, nullptr, FALSE);
}

LRESULT CALLBACK EditSubclassProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR id, DWORD_PTR) {
    if (message == WM_KEYDOWN) {
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (control && wParam >= L'1' && wParam <= L'5') {
            SwitchTab(static_cast<ControlCenterTab>(wParam - L'1'));
            return 0;
        }
        if (wParam == VK_RETURN) {
            if (id == kSearchEditId) AddFirstMatch();
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            if (id == kSearchEditId) {
                g_cc.searchIsPlaceholder = true;
                SetEditText(g_cc.searchEdit, kSearchPlaceholder);
                InvalidateRect(g_cc.window, nullptr, FALSE);
            }
            SetFocus(g_cc.window);
            return 0;
        }
        if (wParam == VK_TAB) {
            SetFocus(g_cc.window);
            return 0;
        }
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

LRESULT CALLBACK ControlCenterProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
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
        if (g_aliveToken) g_aliveToken->store(false);
        KillTimer(window, kToastTimerId);
        KillTimer(window, 2);
        g_cc.window = nullptr;
        g_cc.searchEdit = nullptr;
        g_cc.cityEdit = nullptr;
        g_cc.fonts.Clear();
        if (g_cc.editFont) {
            DeleteObject(g_cc.editFont);
            g_cc.editFont = nullptr;
        }
        if (g_cc.editBrush) {
            DeleteObject(g_cc.editBrush);
            g_cc.editBrush = nullptr;
        }
        if (g_cc.iconBig) {
            DestroyIcon(g_cc.iconBig);
            g_cc.iconBig = nullptr;
        }
        if (g_cc.iconSmall) {
            DestroyIcon(g_cc.iconSmall);
            g_cc.iconSmall = nullptr;
        }
        for (auto& entry : g_cc.startIcons) delete entry.second;
        g_cc.startIcons.clear();
        g_cc.startApps.clear();
        g_cc.commandKeys.clear();
        g_cc.dockKeys.clear();
        g_cc.dockKeysDirty = true;
        g_cc.hot.clear();
        g_cc.toast.clear();
        g_cc.confirmAddCommand.clear();
        g_cc.confirmAddUntil = 0;
        g_cc.dragScroll = 0;
        g_cc.maximized = false;
        return 0;
    case WM_SIZE:
        g_cc.clientW = LOWORD(lParam);
        g_cc.clientH = HIWORD(lParam);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_TIMER:
        if (wParam == kToastTimerId) {
            g_cc.toast.clear();
            KillTimer(window, kToastTimerId);
            InvalidateRect(window, nullptr, FALSE);
        } else if (wParam == 2) {
            g_cc.confirmRemove = -1;
            KillTimer(window, 2);
            InvalidateRect(window, nullptr, FALSE);
        } else if (wParam == kConfirmTimerId) {
            g_cc.confirmAddCommand.clear();
            g_cc.confirmAddUntil = 0;
            KillTimer(window, kConfirmTimerId);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case kCCUpdateReady: {
        std::unique_ptr<mi::UpdateCheck> check(
            reinterpret_cast<mi::UpdateCheck*>(lParam));
        if (check->ok) {
            g_cc.updateLatest = check->latest;
            g_cc.updateUrl = check->url;
            g_cc.updateSetupUrl = check->setupUrl;
            g_cc.updateSetupFallbackUrl = check->setupFallbackUrl;
            g_cc.updateState = check->newer ? 3 : 2;
            ShowToast(check->newer ? L"发现新版本 v" + check->latest
                                   : L"已是最新版本");
            // 手动检查发现新版本：弹出带更新内容的提醒
            if (check->newer) {
                const std::wstring latest = check->latest;
                const std::wstring url = check->url;
                const std::wstring setup = check->setupUrl;
                const std::wstring fallback = check->setupFallbackUrl;
                ShowUpdateDialog(window, latest, check->notes, url,
                                 [latest, setup, fallback, url]() {
                                     ControlCenterDownloadUpdate(
                                         latest, setup, fallback, url);
                                 });
            }
        } else {
            g_cc.updateState = 4;
            ShowToast(check->error.empty() ? L"检查更新失败" : check->error);
        }
        return 0;
    }
    case kCCUpdateProgress:
        if (g_cc.updateState == 5) {
            g_cc.updateProgress = static_cast<int>(lParam);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case kCCUpdateDownloaded: {
        std::unique_ptr<DownloadOutcome> outcome(
            reinterpret_cast<DownloadOutcome*>(lParam));
        if (outcome->ok && !outcome->path.empty()) {
            g_cc.updateSetupPath = outcome->path;
            g_cc.updateProgress = 100;
            g_cc.updateState = 6;
            const HINSTANCE result = ShellExecuteW(
                window, L"open", outcome->path.c_str(), nullptr, nullptr,
                SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(result) <= 32) {
                g_cc.updateState = 4;
                ShowToast(L"无法启动安装程序，请到 GitHub 手动下载");
            } else {
                ShowToast(L"安装程序已打开，按提示完成更新");
            }
        } else {
            g_cc.updateState = 4;
            ShowToast(outcome->error.empty() ? L"下载安装包失败"
                                             : outcome->error);
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &pt);
        if (PtInRect(&g_cc.closeRect, pt) || PtInRect(&g_cc.minimizeRect, pt) ||
            PtInRect(&g_cc.maximizeRect, pt) || PtInRect(&g_cc.helpRect, pt)) {
            return HTCLIENT;
        }
        if (pt.y >= 0 && pt.y < ScalePx(84)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_NCLBUTTONDBLCLK: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &pt);
        if (pt.y >= 0 && pt.y < ScalePx(84) && !PtInRect(&g_cc.closeRect, pt) &&
            !PtInRect(&g_cc.minimizeRect, pt) && !PtInRect(&g_cc.maximizeRect, pt) &&
            !PtInRect(&g_cc.helpRect, pt)) {
            ToggleMaximize();
            return 0;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        SetFocus(window);
        // 输入框只占视觉底框的中间一行，点到上下留白时也把焦点交给它
        if (g_cc.addMode == 0 && g_cc.searchEdit &&
            IsWindowVisible(g_cc.searchEdit) && PtInRect(&g_cc.searchRect, pt)) {
            SetFocus(g_cc.searchEdit);
            SendMessageW(g_cc.searchEdit, EM_SETSEL, 0, -1);
            return 0;
        }
        if (g_cc.cityEdit && IsWindowVisible(g_cc.cityEdit) &&
            PtInRect(&g_cc.cityEditRect, pt)) {
            SetFocus(g_cc.cityEdit);
            SendMessageW(g_cc.cityEdit, EM_SETSEL, 0, -1);
            return 0;
        }
        const HotRect* hot = HotAt(pt);
        if (hot && (hot->id == HotDockScroll || hot->id == HotAddScroll)) {
            StartScrollDrag(hot->id == HotDockScroll ? 1 : 2, pt);
            return 0;
        }
        if (hot) HandleHotClick(*hot);
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_cc.dragScroll != 0) {
            g_cc.dragScroll = 0;
            if (GetCapture() == window) ReleaseCapture();
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (g_cc.dragScroll != 0) {
            g_cc.dragScroll = 0;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (g_cc.dragScroll != 0) {
            UpdateScrollDrag(pt);
            return 0;
        }
        UpdateHover(pt);
        return 0;
    }
    case WM_MOUSELEAVE:
        g_cc.hoverId = HotNone;
        g_cc.hoverIndex = -1;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &pt);
        const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        if (PtInRect(&g_cc.dockViewport, pt)) {
            g_cc.dockScroll = std::max(0, g_cc.dockScroll - delta / WHEEL_DELTA * 48);
            InvalidateRect(window, nullptr, FALSE);
        } else if (PtInRect(&g_cc.addViewport, pt)) {
            g_cc.addScroll = std::max(0, g_cc.addScroll - delta / WHEEL_DELTA * 48);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    case WM_KEYDOWN: {
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (control && wParam >= L'1' && wParam <= L'5') {
            SwitchTab(static_cast<ControlCenterTab>(wParam - L'1'));
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            DestroyWindow(window);
            return 0;
        }
        break;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == kSearchEditId) {
            if (code == EN_CHANGE && !g_cc.suppressEditChange) {
                const std::wstring text = EditText(g_cc.searchEdit);
                if (text == kSearchPlaceholder) {
                    g_cc.searchIsPlaceholder = true;
                } else {
                    g_cc.searchIsPlaceholder = false;
                    g_cc.addScroll = 0;
                }
                InvalidateRect(window, nullptr, FALSE);
            } else if (code == EN_SETFOCUS) {
                if (g_cc.searchIsPlaceholder) {
                    g_cc.searchIsPlaceholder = false;
                    SetEditText(g_cc.searchEdit, L"");
                }
            } else if (code == EN_KILLFOCUS) {
                if (EditText(g_cc.searchEdit).empty()) {
                    g_cc.searchIsPlaceholder = true;
                    SetEditText(g_cc.searchEdit, kSearchPlaceholder);
                }
            }
        } else if (id == kCityEditId) {
            if (code == EN_CHANGE && !g_cc.suppressEditChange) {
                g_cc.cityIsPlaceholder = EditText(g_cc.cityEdit) == kCityPlaceholder;
            } else if (code == EN_SETFOCUS) {
                if (g_cc.cityIsPlaceholder) {
                    g_cc.cityIsPlaceholder = false;
                    SetEditText(g_cc.cityEdit, L"");
                }
            } else if (code == EN_KILLFOCUS) {
                if (EditText(g_cc.cityEdit).empty()) {
                    g_cc.cityIsPlaceholder = true;
                    SetEditText(g_cc.cityEdit, kCityPlaceholder);
                }
            }
        }
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        HWND edit = reinterpret_cast<HWND>(lParam);
        const std::wstring text = EditText(edit);
        const bool placeholder = text == kSearchPlaceholder || text == kCityPlaceholder;
        SetTextColor(dc, placeholder ? Stone().ToCOLORREF() : Ink().ToCOLORREF());
        SetBkColor(dc, SurfaceSoft().ToCOLORREF());
        if (!g_cc.editBrush) {
            g_cc.editBrush = CreateSolidBrush(SurfaceSoft().ToCOLORREF());
        }
        return reinterpret_cast<LRESULT>(g_cc.editBrush);
    }
    case kCCStartMenuReady: {
        std::unique_ptr<std::vector<StartMenuApp>> payload(
            reinterpret_cast<std::vector<StartMenuApp>*>(lParam));
        g_cc.startLoading = false;
        g_cc.startApps = std::move(*payload);
        g_cc.startFailed = g_cc.startApps.empty();
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case kCCUiScaleChanged: {
        g_cc.fonts.Clear();
        BuildFonts(g_cc.fonts);
        ApplyEditFont();
        // 保持中心点，按新缩放重算默认尺寸并夹在工作区
        RECT current{};
        GetWindowRect(window, &current);
        const int centerX = (current.left + current.right) / 2;
        const int centerY = (current.top + current.bottom) / 2;
        HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(monitor, &info);
        const int workW = info.rcWork.right - info.rcWork.left;
        const int workH = info.rcWork.bottom - info.rcWork.top;
        int width = std::min(ScalePx(1120), workW - ScalePx(60));
        int height = std::min(ScalePx(780), workH - ScalePx(60));
        width = std::max(width, std::min(ScalePx(900), workW - ScalePx(40)));
        height = std::max(height, std::min(ScalePx(640), workH - ScalePx(40)));
        int x = centerX - width / 2;
        int y = centerY - height / 2;
        x = std::clamp(x, static_cast<int>(info.rcWork.left),
                       static_cast<int>(info.rcWork.right) - width);
        y = std::clamp(y, static_cast<int>(info.rcWork.top),
                       static_cast<int>(info.rcWork.bottom) - height);
        g_cc.restoreRect = RECT{x, y, x + width, y + height};
        // 缩放时会重绘顶部栏并把桌面层窗口提到最前，这里同步把控制中心
        // 提到它们上面，避免最大化时标题栏被顶部栏盖住。
        if (g_cc.maximized) {
            SetWindowPos(window, HWND_TOP, info.rcWork.left, info.rcWork.top,
                         info.rcWork.right - info.rcWork.left,
                         info.rcWork.bottom - info.rcWork.top, SWP_NOACTIVATE);
        } else {
            SetWindowPos(window, HWND_TOP, x, y, width, height, SWP_NOACTIVATE);
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wParam);
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        int added = 0;
        for (UINT i = 0; i < count; ++i) {
            const UINT length = DragQueryFileW(drop, i, nullptr, 0);
            if (length == 0) continue;
            std::wstring path(length, L'\0');
            DragQueryFileW(drop, i, path.data(), length + 1);
            AddDockItemFromPath(path);
            ++added;
        }
        DragFinish(drop);
        if (added > 0) ShowToast(L"已添加到 Dock");
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

// ---------------------------------------------------------------- 对外接口
bool IsControlCenterOpen() {
    return g_cc.window && IsWindow(g_cc.window);
}

void ShowControlCenter(HWND owner, ControlCenterTab tab, bool focusDockSearch) {
    CollapseIslandForDialog();
    if (IsControlCenterOpen()) {
        SwitchTab(tab, focusDockSearch);
        ShowWindow(g_cc.window, SW_SHOW);
        SetForegroundWindow(g_cc.window);
        InvalidateRect(g_cc.window, nullptr, FALSE);
        return;
    }

    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool classReady = false;
    if (!classReady) {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_DROPSHADOW;
        windowClass.lpfnWndProc = ControlCenterProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
        windowClass.lpszClassName = L"WinIslandControlCenter";
        classReady = RegisterClassExW(&windowClass) != 0;
        if (!classReady) return;
    }

    int width = ScalePx(1120);
    int height = ScalePx(780);
    HMONITOR monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const int workW = info.rcWork.right - info.rcWork.left;
    const int workH = info.rcWork.bottom - info.rcWork.top;
    width = std::min(width, std::max(ScalePx(900), workW - ScalePx(60)));
    height = std::min(height, std::max(ScalePx(640), workH - ScalePx(60)));
    const int x = info.rcWork.left + (workW - width) / 2;
    const int y = info.rcWork.top + (workH - height) / 2;

    g_aliveToken = std::make_shared<std::atomic<bool>>(true);
    if (!g_cc.fonts.ready) BuildFonts(g_cc.fonts);

    // WS_CLIPCHILDREN：父窗口重绘（滚轮滚动、悬停）时不要覆盖搜索框等子控件，
    // 否则子控件要等下一次重绘，文字会一闪一闪。
    HWND window = CreateWindowExW(WS_EX_APPWINDOW, L"WinIslandControlCenter",
                                  L"WinIsland 控制中心", WS_POPUP | WS_CLIPCHILDREN,
                                  x, y, width, height, owner, nullptr, instance, nullptr);
    if (!window) return;
    g_cc.window = window;
    g_cc.tab = tab;
    g_cc.clientW = width;
    g_cc.clientH = height;
    g_cc.dockScroll = 0;
    g_cc.addScroll = 0;
    g_cc.confirmRemove = -1;
    g_cc.confirmAddCommand.clear();
    g_cc.confirmAddUntil = 0;
    g_cc.dragScroll = 0;
    g_cc.maximized = false;
    g_cc.commandKeys.clear();
    g_cc.dockKeys.clear();
    g_cc.dockKeysDirty = true;
    GetWindowRect(window, &g_cc.restoreRect);
    g_cc.startupError.clear();

    const DWORD corner = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(window, 33, &corner, sizeof(corner));

    // 任务栏图标与托盘同款
    g_cc.iconBig = CreateBrandTrayIcon(32);
    g_cc.iconSmall = CreateBrandTrayIcon(16);
    if (g_cc.iconBig) {
        SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_cc.iconBig));
    }
    if (g_cc.iconSmall) {
        SendMessageW(window, WM_SETICON, ICON_SMALL,
                     reinterpret_cast<LPARAM>(g_cc.iconSmall));
    }

    g_cc.editBrush = CreateSolidBrush(SurfaceSoft().ToCOLORREF());
    g_cc.searchEdit = CreateWindowExW(0, L"EDIT", kSearchPlaceholder,
                                      WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, window,
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSearchEditId)),
                                      instance, nullptr);
    g_cc.cityEdit = CreateWindowExW(0, L"EDIT", kCityPlaceholder,
                                    WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, window,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCityEditId)),
                                    instance, nullptr);
    g_cc.searchIsPlaceholder = true;
    g_cc.cityIsPlaceholder = true;
    ApplyEditFont();
    if (g_cc.searchEdit) {
        SendMessageW(g_cc.searchEdit, EM_SETLIMITTEXT, 64, 0);
        SendMessageW(g_cc.searchEdit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(12, 12));
        SetWindowSubclass(g_cc.searchEdit, EditSubclassProc, 1, 0);
    }
    if (g_cc.cityEdit) {
        SendMessageW(g_cc.cityEdit, EM_SETLIMITTEXT, 32, 0);
        SendMessageW(g_cc.cityEdit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(12, 12));
        SetWindowSubclass(g_cc.cityEdit, EditSubclassProc, 2, 0);
        ShowWindow(g_cc.cityEdit, SW_HIDE);
    }
    DragAcceptFiles(window, TRUE);

    BeginStartMenuLoad();

    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    if (tab == ControlCenterTab::About && g_cc.cityEdit) {
        const std::wstring city = WeatherCity();
        g_cc.cityIsPlaceholder = city.empty();
        SetEditText(g_cc.cityEdit, city.empty() ? kCityPlaceholder : city);
        ShowWindow(g_cc.cityEdit, SW_SHOWNA);
    }
    if (focusDockSearch && g_cc.searchEdit) {
        SetFocus(g_cc.searchEdit);
        SendMessageW(g_cc.searchEdit, EM_SETSEL, 0, -1);
    } else {
        SetFocus(window);
    }
    InvalidateRect(window, nullptr, FALSE);
}

void ControlCenterDownloadUpdate(const std::wstring& latest,
                                 const std::wstring& setupUrl,
                                 const std::wstring& setupFallbackUrl,
                                 const std::wstring& releaseUrl) {
    ShowControlCenter(nullptr, ControlCenterTab::About);
    if (!g_cc.window) return;
    g_cc.updateLatest = latest;
    g_cc.updateUrl = releaseUrl;
    g_cc.updateSetupUrl = setupUrl;
    g_cc.updateSetupFallbackUrl = setupFallbackUrl;
    g_cc.updateState = 3;
    if (!setupUrl.empty()) {
        BeginUpdateDownload();
    } else if (!releaseUrl.empty()) {
        ShellExecuteW(g_cc.window, L"open", releaseUrl.c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
        ShowToast(L"请到发布页下载最新版本");
    }
    InvalidateRect(g_cc.window, nullptr, FALSE);
}

void CloseControlCenter() {
    if (IsControlCenterOpen()) DestroyWindow(g_cc.window);
}

void ControlCenterOnDockChanged() {
    g_cc.dockKeysDirty = true;
    if (!IsControlCenterOpen()) return;
    InvalidateRect(g_cc.window, nullptr, FALSE);
}

void ControlCenterOnDeviceSnapshot() {
    if (!IsControlCenterOpen()) return;
    if (g_cc.tab == ControlCenterTab::Devices) {
        InvalidateRect(g_cc.window, nullptr, FALSE);
    }
}

void ControlCenterOnUiScaleChanged() {
    if (!IsControlCenterOpen()) return;
    PostMessageW(g_cc.window, kCCUiScaleChanged, 0, 0);
}

void ControlCenterOnUpdateChecked(bool ok, bool newer, const std::wstring& latest,
                                  const std::wstring& url,
                                  const std::wstring& setupUrl,
                                  const std::wstring& setupFallbackUrl) {
    // 用户刚点了「检查更新」或正在下载/已拿到安装包，就保留当前状态
    if (g_cc.updateState == 1 || g_cc.updateState == 5 ||
        g_cc.updateState == 6) {
        return;
    }
    g_cc.updateLatest = ok ? latest : L"";
    g_cc.updateUrl = ok ? url : L"";
    g_cc.updateSetupUrl = ok ? setupUrl : L"";
    g_cc.updateSetupFallbackUrl = ok ? setupFallbackUrl : L"";
    // 自动检查失败时保持「点击检查」，不把错误状态常驻在关于页上
    g_cc.updateState = ok ? (newer ? 3 : 2) : 0;
    if (IsControlCenterOpen()) InvalidateRect(g_cc.window, nullptr, FALSE);
}

bool ControlCenterRequested(int argc, wchar_t** argv) {
    if (argc > 1) {
        for (int i = 1; i < argc; ++i) {
            if (argv[i] && _wcsicmp(argv[i], L"--settings") == 0) return true;
        }
    }
    wchar_t value[8]{};
    if (GetEnvironmentVariableW(L"WINISLAND_SHOW_SETTINGS", value, 8) > 0 &&
        _wcsicmp(value, L"0") != 0) {
        return true;
    }
    if (GetEnvironmentVariableW(L"MACISLAND_SHOW_SETTINGS", value, 8) > 0 &&
        _wcsicmp(value, L"0") != 0) {
        return true;
    }
    return false;
}
