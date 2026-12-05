#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <commdlg.h>
#include <shldisp.h>
#include <oleauto.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <cwchar>
#include <cwctype>
#include <cstring>
#include <algorithm>
#include <iterator>
#include <cmath>
#include <mutex>
#include <atomic>
#include <thread>
#include <memory>
#include <map>
#include <winhttp.h>
#include "weather.h"
#include "update.h"
#include "icons.h"
#include "start_menu.h"
#include "winisland_types.h"
#include "config.h"
#include "ui_theme.h"
#include "drawing.h"
#include "dock_layout.h"
#include "render_state.h"
#include "render.h"
#include "app_window.h"
#include "app_dock.h"
#include "layered_surface.h"
#include "dock_popup.h"
#include "media.h"
#include "devices.h"
#include "help.h"
#include "control_center.h"
#include "tray.h"
#include "update_dialog.h"
#include "taskbar.h"
#include "app_settings.h"
#include <iphlpapi.h>
#include <netioapi.h>
#include <ipifcons.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "oleaut32.lib")

using namespace Gdiplus;

// 本文件的状态与辅助函数保持外部链接，供 render.cpp 共享（声明见 render_state.h）
constexpr UINT_PTR kTimerId = 1;
constexpr UINT_PTR kHoverPollTimerId = 3;
constexpr UINT_PTR kAnimationTimerId = 4;
constexpr UINT kTimerMs = 1000;
constexpr UINT kHoverPollMs = 75;
constexpr UINT_PTR kAutoCollapseTimerId = 2;
constexpr UINT_PTR kDockLongPressTimerId = 5;
constexpr UINT kAutoCollapseDelayMs = 900;
constexpr UINT kDockLongPressDelayMs = 350;
constexpr UINT_PTR kDockDragPollTimerId = 6;
constexpr UINT kDockDragPollMs = 16;
constexpr UINT kAnimationFrameMs = 16;
constexpr ULONGLONG kAnimationDurationMs = 260;
constexpr UINT kMenuExit = 1001;
constexpr UINT kGlassClear = 1101;
constexpr UINT kGlassMedium = 1102;
constexpr UINT kGlassTinted = 1103;
constexpr UINT kFishEyeOff = 1201;
constexpr UINT kFishEyeSoft = 1202;
constexpr UINT kFishEyeStrong = 1203;
constexpr UINT kAddDockApp = 1301;
constexpr UINT kRemoveDockApp = 1302;
constexpr UINT kAddDockFromStartMenu = 1303;
constexpr UINT kOpenControlCenter = 1701;
constexpr UINT WM_APP_EXIT = WM_APP + 1;
constexpr UINT WM_APP_WEATHER = WM_APP + 2;
constexpr UINT WM_APP_MEDIA = WM_APP + 3;
constexpr UINT WM_APP_DEVICES = WM_APP + 4;
constexpr UINT WM_APP_UPDATE = WM_APP + 9;  // LPARAM = mi::UpdateCheck*
constexpr UINT kBarOpenExplorer = 1401;
constexpr UINT kBarDownloads = 1402;
constexpr UINT kBarSettings = 1403;
constexpr UINT kBarExit = 1404;
constexpr UINT kBarClipboard = 1411;
constexpr UINT kBarRefreshClipboard = 1412;
constexpr UINT kBarGlassClear = 1421;
constexpr UINT kBarGlassMedium = 1422;
constexpr UINT kBarGlassTinted = 1423;
constexpr UINT kBarToggleDock = 1424;
constexpr UINT kBarHome = 1431;
constexpr UINT kBarDesktop = 1432;
constexpr UINT kBarDocuments = 1433;
constexpr UINT kBarTemp = 1434;
constexpr UINT kBarExpandIsland = 1441;
constexpr UINT kBarCollapseIsland = 1442;
constexpr UINT kBarShowDock = 1443;
constexpr UINT kBarHelp = 1451;
constexpr UINT kBarAbout = 1452;
constexpr UINT kBarControlCenter = 1461;
constexpr UINT kDockDissolveFolder = 1502;
constexpr UINT kDockEmptyRecycleBin = 1503;
constexpr UINT kDockOpenRecycleBin = 1504;
constexpr UINT kDockRenameFolder = 1506;
constexpr UINT kScaleAuto = 1601;
constexpr UINT kScale110 = 1611;
constexpr UINT kScale125 = 1612;
constexpr UINT kScale150 = 1613;
constexpr UINT kScale175 = 1614;
constexpr UINT kScale200 = 1615;

// ---- DPI 缩放：布局一律用逻辑像素（96dpi 基准），只在窗口尺寸和画布上换算成物理像素 ----
UINT g_uiDpi = 96;
REAL g_uiScale = 1.0f;
// 0 = 按分辨率自动；1 = settings.ini 固定档位；2 = 调试环境变量强制
int g_uiScaleMode = 0;
REAL g_uiScaleOverride = 0.0f;
int g_uiScaleConfigured = 0;  // settings.ini 的 UiScale（0 = 自动），供菜单与保存使用


HWND g_window = nullptr;
HWND g_menuBar = nullptr;
HWND g_dock = nullptr;
ULONG_PTR g_gdiplusToken = 0;
bool g_expanded = false;
bool g_islandTemporarilyTopmost = false;
HWND g_islandPreviousZOrder = nullptr;
bool g_islandPointerInside = false;
bool g_islandHiddenForFullscreen = false;  // 前台全屏应用时隐藏灵动岛，避免遮挡视野
bool g_islandAnimating = false;
bool g_animationTargetExpanded = false;
REAL g_animationFromProgress = 0.0f;
REAL g_animationToProgress = 0.0f;
ULONGLONG g_animationStartTick = 0;
int g_menuBarHoverItem = -1;
std::wstring g_lastMenuBarStatus;  // 顶部栏上次绘制时的状态串，避免每秒整屏重绘
IslandPage g_islandPage = IslandPage::Player;
bool g_islandPageChangedByUser = false;
bool g_mediaWasPlaying = false;
int g_glassLevel = 0;
bool g_menuBarDark = false;   // true -> 顶部栏文字/图标用深色（浅色壁纸下更清楚）
std::wstring g_updateNotifiedVersion;  // 已经弹过应用内更新提醒的新版本
int g_fisheyeLevel = 2;
int g_taskbarEffect = 0;      // 0 系统默认 / 1 透明 / 2 模糊 / 3 亚克力
bool g_taskbarAutoHide = false;
int g_dockHoverX = -1;
int g_dockPressedIndex = -1;
int g_dockDragSource = -1;
int g_dockDragTarget = -1;
POINT g_dockPressPoint{};
int g_dockDragX = -1;
int g_dockDragY = -1;
bool g_dockDragging = false;
bool g_dockDragMoved = false;   // 本次拖拽中指针是否真正离开过按下点
// 自己记左键是否按住：这套环境里 GetAsyncKeyState(VK_LBUTTON) 恒为 0，
// 长按判定和拖动轮询只能靠 DOWN/UP 消息推断。
bool g_dockButtonHeld = false;
int g_pendingFolderRename = -1;  // >=0 表示刚合并出新文件夹，松手后要弹命名框
DWORD64 g_prevIdle = 0;
DWORD64 g_prevKernel = 0;
DWORD64 g_prevUser = 0;
int g_cpuPercent = 0;
MEMORYSTATUSEX g_memory{};
SYSTEM_POWER_STATUS g_power{};
ULONGLONG g_lastMemoryUpdate = 0;
ULONGLONG g_lastNetworkUpdate = 0;
ULONGLONG g_lastNetworkIn = 0;
ULONGLONG g_lastNetworkOut = 0;
ULONGLONG g_networkInPerSecond = 0;
ULONGLONG g_networkOutPerSecond = 0;
bool g_hasNetworkAdapter = false;
std::vector<DockItem> g_dockItems;
std::vector<Bitmap*> g_dockIcons;
Bitmap* g_recycleBinIcon = nullptr;
std::wstring g_picturesPath;
Bitmap* g_albumArt = nullptr;
mi::DeviceEntry g_deviceMouse;
mi::DeviceEntry g_deviceKeyboard;
mi::DeviceEntry g_deviceHeadset;
std::atomic<bool> g_devicesBusy = false;
std::wstring g_clipboardText;     // 面板里显示的预览（超长会截断）
std::wstring g_clipboardFull;     // 完整文本，供"复制当前内容"使用
bool g_clipboardHasText = false;
std::wstring g_trackTitle;
std::wstring g_trackArtist;
std::wstring g_trackAlbum;
bool g_mediaPlaying = false;
std::atomic<bool> g_mediaBusy = false;
ULONGLONG g_lastMediaUpdate = 0;
std::mutex g_weatherMutex;
std::wstring g_weatherText = L"天气城市待配置";
std::wstring g_weatherCity;
bool g_weatherAutoLocation = true;
ULONGLONG g_lastWeatherUpdate = 0;
std::atomic<bool> g_weatherBusy = false;
std::atomic<bool> g_shuttingDown = false;

void StartIslandMorph(bool expand);
std::wstring PromptFolderName(HWND owner, const std::wstring& current);
void KeepIslandAboveMenuBar();

// 根据屏幕分辨率估算额外的界面缩放系数。
// 注意：返回的是"在系统 DPI 之外再乘多少"，所以这里比较的是逻辑分辨率
// （物理像素 / 系统 DPI 缩放）。调用方会用 g_uiScale *= 结果。
REAL ComputeAutoUiScale(HMONITOR monitor = nullptr) {
    if (!monitor) monitor = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{ sizeof(info) };
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return 1.0f;
    const int physicalHeight = info.rcMonitor.bottom - info.rcMonitor.top;
    const int physicalWidth = info.rcMonitor.right - info.rcMonitor.left;
    if (physicalHeight <= 0 || physicalWidth <= 0) return 1.0f;

    // 逻辑高度（系统 DPI 之后）：这才是界面实际拥有的布局空间
    const REAL logicalHeight = static_cast<REAL>(physicalHeight) / g_uiScale;
    // 基准不是 1080，而是 900：WinIsland 的 Dock/顶部栏/岛都是"小而精"的元素，
    // 在 1080 逻辑高度下按 1.0 绘制会显得偏小，取 900 让常规屏也能得到 ~1.1~1.2 的加成。
    REAL factor = logicalHeight / 900.0f;
    // 超宽屏按宽度再压一点，避免 Dock 撑出屏幕
    const REAL aspect = static_cast<REAL>(physicalWidth) / static_cast<REAL>(physicalHeight);
    if (aspect > 2.1f) factor *= 0.92f;
    // 上限压到 1.6：再大 Dock 在 2560 宽屏上会接近满屏
    factor = std::clamp(factor, 1.0f, 1.6f);
    // 向上取到 5% 的整数档，观感更稳定
    const int percent = static_cast<int>(std::lround(factor * 20.0f)) * 5;
    return std::clamp(static_cast<REAL>(percent) / 100.0f, 1.0f, 1.6f);
}

// 按给定 DPI（及所在显示器）重算全局缩放。窗口跨显示器时由 WM_DPICHANGED 调用。
void RecomputeUiScale(UINT dpi, HMONITOR monitor = nullptr) {
    g_uiDpi = dpi ? dpi : 96;
    if (g_uiScaleMode != 0) {
        g_uiScale = g_uiScaleOverride;
        return;
    }
    g_uiScale = static_cast<REAL>(g_uiDpi) / 96.0f;
    g_uiScale *= ComputeAutoUiScale(monitor);
}

std::wstring ExecutableDirectory() {
    wchar_t executable[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L"";
    std::wstring directory(executable, length);
    const size_t separator = directory.find_last_of(L"\\/");
    if (separator == std::wstring::npos) return L"";
    directory.resize(separator + 1);
    return directory;
}

// 配置读写统一走 config.cpp；这里保留同名薄封装，调用方仍按 UI 全局变量使用
void SaveSettings() {
    cfg::Settings settings;
    settings.glass = g_glassLevel;
    settings.fisheye = g_fisheyeLevel;
    settings.autoLocation = g_weatherAutoLocation;
    settings.city = g_weatherCity;
    settings.uiScale = g_uiScaleConfigured;
    settings.menuBarDark = g_menuBarDark;
    settings.updateNotifiedVersion = g_updateNotifiedVersion;
    settings.dockVisible = g_dock ? IsWindowVisible(g_dock) != FALSE : true;
    settings.taskbarEffect = g_taskbarEffect;
    settings.taskbarAutoHide = g_taskbarAutoHide;
    cfg::SaveSettings(settings);
}

void LoadSettings() {
    const cfg::Settings settings = cfg::LoadSettings();
    g_glassLevel = std::clamp(settings.glass, 0, 2);
    g_fisheyeLevel = std::clamp(settings.fisheye, 0, 2);
    g_weatherCity = settings.city;
    g_weatherAutoLocation = settings.autoLocation;
    g_uiScaleConfigured = settings.uiScale;
    g_menuBarDark = settings.menuBarDark;
    g_updateNotifiedVersion = settings.updateNotifiedVersion;
    g_taskbarEffect = std::clamp(settings.taskbarEffect, 0, 3);
    g_taskbarAutoHide = settings.taskbarAutoHide;
    if (!g_weatherCity.empty()) g_weatherText = g_weatherCity + L"  正在获取天气…";
    else if (g_weatherAutoLocation) g_weatherText = L"正在自动定位天气…";
    if (!settings.existed) SaveSettings();
}


void ReleaseAlbumArt() {
    delete g_albumArt;
    g_albumArt = nullptr;
}

void UpdateMediaAsync() {
    g_mediaBusy = true;
    mi::StartMediaWatcher(g_window, WM_APP_MEDIA, g_mediaBusy, g_shuttingDown);
}

void SendMediaCommandAsync(int command) {
    mi::SendMediaCommand(command);
}

void UpdateClipboardText() {
    if (!OpenClipboard(g_window)) return;
    std::wstring text;
    bool hasText = false;
    if (HANDLE clipboardData = GetClipboardData(CF_UNICODETEXT)) {
        const auto* value = static_cast<const wchar_t*>(GlobalLock(clipboardData));
        if (value) {
            text.assign(value);
            GlobalUnlock(clipboardData);
            hasText = !text.empty();
        }
    }
    if (!hasText) {
        if (IsClipboardFormatAvailable(CF_HDROP)) text = L"剪贴板包含文件";
        else if (IsClipboardFormatAvailable(CF_BITMAP)) text = L"剪贴板包含图片";
        else text = L"剪贴板为空或内容格式暂不支持";
    }
    CloseClipboard();
    g_clipboardHasText = hasText;
    g_clipboardFull = hasText ? text : L"";
    // 截断只用于显示；"复制当前内容"必须复制完整原文，否则会把用户剪贴板改短
    if (text.size() > 700) {
        text.resize(700);
        text += L"…";
    }
    g_clipboardText = std::move(text);
}

void CopyClipboardText() {
    if (!g_clipboardHasText || g_clipboardFull.empty()) return;
    const SIZE_T bytes = (g_clipboardFull.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return;
    auto* destination = static_cast<wchar_t*>(GlobalLock(memory));
    if (!destination) {
        GlobalFree(memory);
        return;
    }
    memcpy(destination, g_clipboardFull.c_str(), bytes);
    GlobalUnlock(memory);
    if (!OpenClipboard(g_window)) {
        GlobalFree(memory);
        return;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
    CloseClipboard();
}

std::wstring TempDirectory() {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetTempPathW(static_cast<DWORD>(std::size(path)), path);
    return length > 0 && length < std::size(path) ? std::wstring(path, length) : L"";
}

void FetchWeatherAsync() {
    if ((!g_weatherAutoLocation && g_weatherCity.empty()) || g_weatherBusy.exchange(true)) return;
    const std::wstring city = g_weatherCity;
    const bool autoLocation = g_weatherAutoLocation;
    const HWND owner = g_window;
    std::thread([city, autoLocation, owner]() {
        const std::wstring result = mi::QueryWeatherText(city, autoLocation);
        auto* update = new std::wstring(result);
        if (!g_shuttingDown && owner && PostMessageW(owner, WM_APP_WEATHER, 0,
                                                       reinterpret_cast<LPARAM>(update))) {
            return;
        }
        delete update;
        g_weatherBusy = false;
    }).detach();
}

// 启动时静默查一次 GitHub Releases：有新版本才弹应用内更新提醒，失败不打扰用户。
void CheckForUpdatesAsync() {
    std::thread([]() {
        auto* check = new mi::UpdateCheck(mi::CheckLatestRelease());
        if (!g_shuttingDown && g_window &&
            PostMessageW(g_window, WM_APP_UPDATE, 0,
                         reinterpret_cast<LPARAM>(check))) {
            return;
        }
        delete check;
    }).detach();
}


std::vector<DockItem> DefaultDockItems() {
    return {
        { L"文件", L"explorer.exe", L"explorer.exe", Color(255, 251, 189, 62), L'F' },
        { L"浏览器", L"msedge.exe", L"msedge.exe", Color(255, 31, 170, 178), L'E' },
        { L"设置", L"ms-settings:", L"SystemSettings.exe", Color(255, 99, 112, 132), L'S' },
        { L"记事本", L"notepad.exe", L"notepad.exe", Color(255, 67, 133, 244), L'N' },
        { L"计算器", L"calc.exe", L"calc.exe", Color(255, 76, 82, 95), L'∑' },
        { L"画图", L"mspaint.exe", L"mspaint.exe", Color(255, 229, 91, 106), L'P' },
        { L"终端", L"wt.exe", L"wt.exe", Color(255, 42, 46, 55), L'>' },
    };
}

void SaveDockItems() {
    cfg::SaveDockItems(g_dockItems);
}

void LogLaunch(const wchar_t* format, ...);

// 在目录（含最多两层子目录）里按文件名查找快捷方式
bool FindShortcutInDirectory(const std::wstring& directory, const std::wstring& fileName,
                             std::wstring& found, int depth) {
    const std::wstring candidate = directory + L"\\" + fileName;
    if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) {
        found = candidate;
        return true;
    }
    if (depth <= 0) return false;
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return false;
    bool result = false;
    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
        if (data.dwFileAttributes & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) continue;
        if (FindShortcutInDirectory(directory + L"\\" + data.cFileName, fileName, found,
                                    depth - 1)) {
            result = true;
            break;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return result;
}

// 快捷方式被移动后，到桌面 / 公共桌面按文件名找回
std::wstring FindShortcutOnDesktop(const std::wstring& fileName) {
    const KNOWNFOLDERID* folders[] = { &FOLDERID_Desktop, &FOLDERID_PublicDesktop };
    for (const KNOWNFOLDERID* id : folders) {
        PWSTR raw = nullptr;
        if (FAILED(SHGetKnownFolderPath(*id, KF_FLAG_DEFAULT, nullptr, &raw)) || !raw) continue;
        const std::wstring directory = raw;
        CoTaskMemFree(raw);
        std::wstring found;
        if (FindShortcutInDirectory(directory, fileName, found, 2)) return found;
    }
    return L"";
}

// 配置里记录的快捷方式已不存在时，按文件名在桌面找回并回写
void RelocateMissingShortcuts() {
    bool changed = false;
    auto endsWithLink = [](const std::wstring& path) {
        if (path.size() <= 4) return false;
        const wchar_t* extension = path.c_str() + path.size() - 4;
        return _wcsicmp(extension, L".lnk") == 0 || _wcsicmp(extension, L".url") == 0;
    };
    auto fix = [&](DockItem& item) {
        if (item.type == DockEntryType::Folder) return;
        if (!endsWithLink(item.command)) return;
        if (GetFileAttributesW(item.command.c_str()) != INVALID_FILE_ATTRIBUTES) return;
        const size_t slash = item.command.find_last_of(L"\\/");
        const std::wstring name =
            slash == std::wstring::npos ? item.command : item.command.substr(slash + 1);
        const std::wstring relocated = FindShortcutOnDesktop(name);
        if (relocated.empty()) return;
        LogLaunch(L"relocate [%ls] -> [%ls]", item.command.c_str(), relocated.c_str());
        item.command = relocated;
        if (endsWithLink(item.iconFile)) item.iconFile = relocated;
        changed = true;
    };
    for (DockItem& item : g_dockItems) {
        fix(item);
        for (DockItem& child : item.children) fix(child);
    }
    if (changed) SaveDockItems();
}

void LoadDockItems() {
    g_dockItems = cfg::LoadDockItems();
    if (g_dockItems.empty()) {
        g_dockItems = DefaultDockItems();
        SaveDockItems();
    } else {
        RelocateMissingShortcuts();
    }
}

std::wstring PicturesFolderPath() {
    PWSTR rawPath = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_DEFAULT, nullptr, &rawPath)) ||
        !rawPath) {
        return L"";
    }
    std::wstring result(rawPath);
    CoTaskMemFree(rawPath);
    return result;
}


Bitmap* CreateFolderDockIcon(const DockItem& folder) {
    auto* icon = new Bitmap(kDockIconCacheSize, kDockIconCacheSize, PixelFormat32bppPARGB);
    if (!icon || icon->GetLastStatus() != Ok) {
        delete icon;
        return nullptr;
    }
    Graphics graphics(icon);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.Clear(Color(0, 0, 0, 0));
    // 外层保持原来的白色圆角底板（Dock 上用来表示"这是一个文件夹"）
    GraphicsPath background;
    AddRoundRect(background, 1.0f, 1.0f, 70.0f, 70.0f, 18.0f);
    SolidBrush backgroundFill(Color(156, 237, 235, 231));
    Pen backgroundEdge(Color(170, 255, 255, 255), 1.0f);
    graphics.FillPath(&backgroundFill, &background);
    graphics.DrawPath(&backgroundEdge, &background);

    for (size_t index = 0; index < std::min<size_t>(9, folder.children.size()); ++index) {
        const REAL x = 7.0f + static_cast<REAL>(index % 3) * 19.0f;
        const REAL y = 7.0f + static_cast<REAL>(index / 3) * 19.0f;
        // 子图标不再各自垫一块白色小方块，直接画在文件夹底板上
        if (folder.children[index].type == DockEntryType::Folder) {
            DrawText(graphics, L"•••", x, y, 17.0f, 17.0f, 8.0f,
                     Color(225, 74, 82, 96), StringAlignmentCenter);
            continue;
        }
        std::unique_ptr<Bitmap> childIcon(LoadDockItemIcon(folder.children[index]));
        if (childIcon) {
            graphics.DrawImage(childIcon.get(), RectF(x + 0.5f, y + 0.5f, 16.0f, 16.0f));
        } else {
            DrawText(graphics, std::wstring(1, folder.children[index].glyph),
                     x, y, 17.0f, 17.0f, 9.0f,
                     Color(238, 62, 73, 91), StringAlignmentCenter, true);
        }
    }
    return icon;
}


void LoadDockIcons() {
    g_picturesPath = PicturesFolderPath();
    delete g_recycleBinIcon;
    g_recycleBinIcon = LoadShellIconBitmap(
        L"::{645FF040-5081-101B-9F08-00AA002F954E}", true);
    g_dockIcons.assign(g_dockItems.size(), nullptr);
    for (size_t i = 0; i < g_dockItems.size(); ++i) {
        if (g_dockItems[i].type == DockEntryType::Folder) {
            g_dockIcons[i] = CreateFolderDockIcon(g_dockItems[i]);
        } else {
            g_dockIcons[i] = LoadDockItemIcon(g_dockItems[i]);
        }
    }
}

void ReleaseDockIcons() {
    for (Bitmap*& icon : g_dockIcons) {
        delete icon;
    }
    g_dockIcons.clear();
    delete g_recycleBinIcon;
    g_recycleBinIcon = nullptr;
}

LayeredSurface g_layeredSurface;

void ReloadDockIcons() {
    ReleaseDockIcons();
    LoadDockIcons();
}

BYTE GlassOpacity() {
    // 没有实时模糊可依靠，透明度过低会让顶部栏/Dock 在深色壁纸上"没有底"，
    // 三档整体抬到 72/100/136，仍保留"高透明 → 清晰"的差异。
    static constexpr BYTE levels[] = { 72, 100, 136 };
    return levels[std::clamp(g_glassLevel, 0, 2)];
}

DWORD64 FileTimeValue(const FILETIME& value) {
    ULARGE_INTEGER number{};
    number.LowPart = value.dwLowDateTime;
    number.HighPart = value.dwHighDateTime;
    return number.QuadPart;
}

void UpdateSystemStats() {
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        const DWORD64 i = FileTimeValue(idle);
        const DWORD64 k = FileTimeValue(kernel);
        const DWORD64 u = FileTimeValue(user);
        if (g_prevKernel != 0) {
            const DWORD64 total = (k - g_prevKernel) + (u - g_prevUser);
            const DWORD64 idleDelta = i - g_prevIdle;
            if (total > 0) {
                g_cpuPercent = static_cast<int>(std::clamp<DWORD64>(
                    ((total - std::min(total, idleDelta)) * 100) / total, 0, 100));
            }
        }
        g_prevIdle = i;
        g_prevKernel = k;
        g_prevUser = u;
    }

    const ULONGLONG now = GetTickCount64();
    if (g_lastMemoryUpdate == 0 || now - g_lastMemoryUpdate >= 5000) {
        g_memory.dwLength = sizeof(g_memory);
        GlobalMemoryStatusEx(&g_memory);
        GetSystemPowerStatus(&g_power);
        g_lastMemoryUpdate = now;
    }

    MIB_IF_TABLE2* interfaces = nullptr;
    ULONGLONG wifiIn = 0;
    ULONGLONG wifiOut = 0;
    ULONGLONG anyIn = 0;
    ULONGLONG anyOut = 0;
    bool wifiFound = false;
    bool networkFound = false;
    if (GetIfTable2(&interfaces) == NO_ERROR && interfaces) {
        for (ULONG i = 0; i < interfaces->NumEntries; ++i) {
            const MIB_IF_ROW2& row = interfaces->Table[i];
            if (row.OperStatus != IfOperStatusUp) continue;
            // 只统计物理网卡：排除回环、隧道和虚拟网卡，避免 VPN/虚拟机流量重复计数
            if (!row.InterfaceAndOperStatusFlags.HardwareInterface) continue;
            if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.Type == IF_TYPE_TUNNEL) continue;
            networkFound = true;
            anyIn += row.InOctets;
            anyOut += row.OutOctets;
            if (row.Type == IF_TYPE_IEEE80211) {
                wifiFound = true;
                wifiIn += row.InOctets;
                wifiOut += row.OutOctets;
            }
        }
        FreeMibTable(interfaces);
    }

    // 有 Wi-Fi 时显示 Wi-Fi；纯有线环境回退到全部物理网卡，避免显示"网络未连接"
    const ULONGLONG sampledIn = wifiFound ? wifiIn : anyIn;
    const ULONGLONG sampledOut = wifiFound ? wifiOut : anyOut;
    const bool networkUp = wifiFound || networkFound;
    g_hasNetworkAdapter = networkUp;
    if (!networkUp) {
        g_networkInPerSecond = 0;
        g_networkOutPerSecond = 0;
        g_lastNetworkUpdate = now;
    } else if (g_lastNetworkUpdate != 0 && now > g_lastNetworkUpdate &&
               sampledIn >= g_lastNetworkIn && sampledOut >= g_lastNetworkOut) {
        const ULONGLONG elapsed = now - g_lastNetworkUpdate;
        g_networkInPerSecond = (sampledIn - g_lastNetworkIn) * 1000 / elapsed;
        g_networkOutPerSecond = (sampledOut - g_lastNetworkOut) * 1000 / elapsed;
    } else {
        g_networkInPerSecond = 0;
        g_networkOutPerSecond = 0;
    }
    if (networkUp) {
        g_lastNetworkIn = sampledIn;
        g_lastNetworkOut = sampledOut;
        g_lastNetworkUpdate = now;
    }
}

std::wstring FormatNetworkRate(ULONGLONG bytesPerSecond) {
    wchar_t value[32]{};
    if (bytesPerSecond >= 1024 * 1024) {
        swprintf_s(value, L"%.1f MB/s",
                   static_cast<double>(bytesPerSecond) / (1024.0 * 1024.0));
    } else if (bytesPerSecond >= 1024) {
        swprintf_s(value, L"%llu KB/s",
                   static_cast<unsigned long long>((bytesPerSecond + 512) / 1024));
    } else {
        swprintf_s(value, L"%llu B/s",
                   static_cast<unsigned long long>(bytesPerSecond));
    }
    return value;
}

std::wstring MemoryDetailText() {
    const double usedGiB = static_cast<double>(g_memory.ullTotalPhys - g_memory.ullAvailPhys) /
                           (1024.0 * 1024.0 * 1024.0);
    const double totalGiB = static_cast<double>(g_memory.ullTotalPhys) /
                            (1024.0 * 1024.0 * 1024.0);
    wchar_t text[64]{};
    swprintf_s(text, L"%.1f / %.1f GB", usedGiB, totalGiB);
    return text;
}

// 布局计算在 dock_layout.cpp；这里保留绑定运行时状态的薄封装
REAL DockItemCenter(int index);

int DockLeftSectionWidth() { return ::DockLeftSectionWidth(g_dockItems.size()); }

int DockWidth() { return ::DockWidth(g_dockItems.size()); }

REAL DockItemCenter(int index) { return ::DockItemCenter(g_dockItems.size(), index); }

REAL DockItemScale(int index) {
    return ::DockItemScale(g_fisheyeLevel, g_dockHoverX, g_dockItems.size(), index);
}

REAL DockSpecialCenter(DockSpecial special) {
    return ::DockSpecialCenter(g_dockItems.size(), special);
}

DockSpecial DockSpecialAtX(int x) { return ::DockSpecialAtX(g_dockItems.size(), x); }

int DockEntryAtX(int x) { return ::DockEntryAtX(g_dockItems.size(), x); }

int HoveredDockIndex() { return ::HoveredDockIndex(g_dockItems.size(), g_dockHoverX); }

DockItem MakeDockFolder(std::wstring name, std::vector<DockItem> children) {
    if (name.empty()) name = L"应用文件夹";
    const wchar_t glyph = name.front();
    return { std::move(name), L"", L"", Color(255, 94, 132, 177), glyph,
             DockEntryType::Folder, std::move(children) };
}

void ReorderDockItem(int source, int target) {
    if (source < 0 || source >= static_cast<int>(g_dockItems.size()) ||
        source == target) return;
    DockItem item = std::move(g_dockItems[source]);
    g_dockItems.erase(g_dockItems.begin() + source);
    target = std::clamp(target, 0, static_cast<int>(g_dockItems.size()));
    g_dockItems.insert(g_dockItems.begin() + target, std::move(item));
    // 纯顺序变化：图标数组跟着一起移动即可，不必重新向 Shell 读取全部图标
    if (g_dockIcons.size() == g_dockItems.size()) {
        Bitmap* icon = g_dockIcons[source];
        g_dockIcons.erase(g_dockIcons.begin() + source);
        g_dockIcons.insert(g_dockIcons.begin() + target, icon);
    } else {
        ReloadDockIcons();
    }
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    ControlCenterOnDockChanged();
}

bool DockItemsCanBeCombined(int source, int target) {
    if (source < 0 || target < 0 || source == target ||
        source >= static_cast<int>(g_dockItems.size()) ||
        target >= static_cast<int>(g_dockItems.size())) return false;
    const DockItem& left = g_dockItems[source];
    const DockItem& right = g_dockItems[target];
    const size_t leftCount = left.type == DockEntryType::Folder ? left.children.size() : 1;
    const size_t rightCount = right.type == DockEntryType::Folder ? right.children.size() : 1;
    return leftCount + rightCount <= static_cast<size_t>(cfg::kMaxFolderChildren);
}

void CombineDockItems(int source, int target) {
    if (!DockItemsCanBeCombined(source, target)) return;
    DockItem first = std::move(g_dockItems[target]);
    DockItem second = std::move(g_dockItems[source]);
    auto childrenOf = [](DockItem&& item) {
        if (item.type == DockEntryType::Folder) return std::move(item.children);
        std::vector<DockItem> children;
        children.push_back(std::move(item));
        return children;
    };
    std::vector<DockItem> children = childrenOf(std::move(first));
    std::vector<DockItem> dragged = childrenOf(std::move(second));
    children.insert(children.end(), std::make_move_iterator(dragged.begin()),
                    std::make_move_iterator(dragged.end()));
    DockItem folder = MakeDockFolder(L"应用文件夹", std::move(children));
    const int low = std::min(source, target);
    const int high = std::max(source, target);
    g_dockItems.erase(g_dockItems.begin() + high);
    g_dockItems.erase(g_dockItems.begin() + low);
    g_dockItems.insert(g_dockItems.begin() + low, std::move(folder));
    // 记下刚生成文件夹的位置：拖拽结束后再弹命名框（不能在拖拽处理中间弹模态窗）
    g_pendingFolderRename = low;
    ReloadDockIcons();
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    ControlCenterOnDockChanged();
}

void AddDockItemToFolder(int itemIndex, int folderIndex) {
    if (itemIndex < 0 || folderIndex < 0 || itemIndex == folderIndex ||
        itemIndex >= static_cast<int>(g_dockItems.size()) ||
        folderIndex >= static_cast<int>(g_dockItems.size())) return;
    DockItem& folder = g_dockItems[folderIndex];
    DockItem& item = g_dockItems[itemIndex];
    const size_t itemCount = item.type == DockEntryType::Folder ? item.children.size() : 1;
    if (folder.children.size() + itemCount >
        static_cast<size_t>(cfg::kMaxFolderChildren)) return;

    if (item.type == DockEntryType::Folder) {
        folder.children.insert(folder.children.end(),
            std::make_move_iterator(item.children.begin()),
            std::make_move_iterator(item.children.end()));
    } else {
        folder.children.push_back(std::move(item));
    }
    g_dockItems.erase(g_dockItems.begin() + itemIndex);
    if (itemIndex < folderIndex) --folderIndex;
    // 不再强制改名：往里拖图标时保留用户给文件夹起的名字
    ReloadDockIcons();
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    ControlCenterOnDockChanged();
}

void UpdateWindowPosition(HWND window, WindowKind kind);

void ApplySettings() {
    Render(g_menuBar, WindowKind::MenuBar);
    Render(g_dock, WindowKind::Dock);
    Render(g_window, WindowKind::Island);
}

std::wstring CurrentTime() {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t text[16]{};
    swprintf_s(text, L"%02u:%02u", time.wHour, time.wMinute);
    return text;
}

std::wstring CurrentDate() {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    static const wchar_t* weekdays[] = { L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六" };
    wchar_t text[32]{};
    swprintf_s(text, L"%u月%u日  %s", time.wMonth, time.wDay, weekdays[time.wDayOfWeek]);
    return text;
}

// 仅用于判断状态是否变化（顶部栏现在直接画电池图标）。
// 必须带上"正在充电"标志：插电充满后 BatteryFlag 的充电位会变化，
// 但 ACLineStatus 和电量都不变，否则闪电图标不会及时消失。
std::wstring BatteryText() {
    if (g_power.BatteryFlag == 128 || g_power.BatteryLifePercent == 255) {
        return g_power.ACLineStatus == 1 ? L"接通电源" : L"未检测到电池";
    }
    const bool charging = (g_power.BatteryFlag & 8) != 0;
    const wchar_t* suffix = charging ? L"充电中"
        : (g_power.ACLineStatus == 1 ? L"已充满" : L"使用电池");
    wchar_t text[48]{};
    swprintf_s(text, L"%u%% %s", static_cast<unsigned>(g_power.BatteryLifePercent), suffix);
    return text;
}

REAL IslandMorphProgress() {
    if (!g_islandAnimating) return g_expanded ? 1.0f : 0.0f;
    const ULONGLONG elapsed = GetTickCount64() - g_animationStartTick;
    const REAL linear = std::clamp(static_cast<REAL>(elapsed) /
                                   static_cast<REAL>(kAnimationDurationMs), 0.0f, 1.0f);
    const REAL eased = linear * linear * (3.0f - 2.0f * linear);
    return g_animationFromProgress + (g_animationToProgress - g_animationFromProgress) * eased;
}

void OpenIslandPage(IslandPage page) {
    g_islandPage = page;
    g_islandPageChangedByUser = true;
    if (page == IslandPage::Clipboard) UpdateClipboardText();
    if (!g_expanded) {
        StartIslandMorph(true);
        SetTimer(g_window, kAutoCollapseTimerId, 3500, nullptr);
    }
    else Render(g_window, WindowKind::Island);
}

int MenuBarItemAtX(int x) {
    for (int i = 0; i < kMenuBarItemCount; ++i) {
        const MenuBarItem& item = kMenuBarItems[i];
        if (x >= item.start && x < item.start + item.width) return i;
    }
    return -1;
}

HMENU CreateMenuBarPopup(int item) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return nullptr;
    switch (item) {
    case 0:
        AppendMenuW(menu, MF_STRING, kBarOpenExplorer, L"打开文件资源管理器");
        AppendMenuW(menu, MF_STRING, kBarDownloads, L"打开下载文件夹");
        AppendMenuW(menu, MF_STRING, kBarSettings, L"打开 Windows 设置");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kBarExit, L"退出 WinIsland");
        break;
    case 1:
        AppendMenuW(menu, MF_STRING, kBarClipboard, L"打开剪贴板面板");
        AppendMenuW(menu, MF_STRING, kBarRefreshClipboard, L"刷新剪贴板内容");
        break;
    case 2:
        AppendMenuW(menu, MF_STRING | (g_glassLevel == 0 ? MF_CHECKED : 0),
                    kBarGlassClear, L"玻璃：高透明");
        AppendMenuW(menu, MF_STRING | (g_glassLevel == 1 ? MF_CHECKED : 0),
                    kBarGlassMedium, L"玻璃：平衡");
        AppendMenuW(menu, MF_STRING | (g_glassLevel == 2 ? MF_CHECKED : 0),
                    kBarGlassTinted, L"玻璃：清晰");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kBarToggleDock,
                    IsWindowVisible(g_dock) ? L"隐藏 Dock" : L"显示 Dock");
        break;
    case 3:
        AppendMenuW(menu, MF_STRING, kBarHome, L"个人文件夹");
        AppendMenuW(menu, MF_STRING, kBarDesktop, L"桌面");
        AppendMenuW(menu, MF_STRING, kBarDocuments, L"文档");
        AppendMenuW(menu, MF_STRING, kBarDownloads, L"下载");
        AppendMenuW(menu, MF_STRING, kBarTemp, L"临时文件夹");
        break;
    case 4:
        AppendMenuW(menu, MF_STRING, kBarExpandIsland, L"展开灵动岛");
        AppendMenuW(menu, MF_STRING, kBarCollapseIsland, L"收起灵动岛");
        AppendMenuW(menu, MF_STRING, kBarShowDock, L"显示 Dock");
        break;
    case 5:
        AppendMenuW(menu, MF_STRING, kBarControlCenter, L"控制中心...");
        AppendMenuW(menu, MF_STRING, kBarHelp, L"使用说明");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kBarAbout, L"关于 WinIsland");
        break;
    }
    return menu;
}

void OpenShellLocation(const wchar_t* location) {
    StartLaunchTarget(location);
}

void HandleMenuBarCommand(UINT command) {
    switch (command) {
    case kBarOpenExplorer: OpenShellLocation(L"explorer.exe"); break;
    case kBarDownloads: OpenShellLocation(L"shell:Downloads"); break;
    case kBarSettings: OpenShellLocation(L"ms-settings:"); break;
    case kBarExit: PostMessageW(g_window, WM_APP_EXIT, 0, 0); break;
    case kBarClipboard: OpenIslandPage(IslandPage::Clipboard); break;
    case kBarRefreshClipboard:
        UpdateClipboardText();
        if (g_expanded && g_islandPage == IslandPage::Clipboard) Render(g_window, WindowKind::Island);
        break;
    case kBarGlassClear: g_glassLevel = 0; SaveSettings(); ApplySettings(); break;
    case kBarGlassMedium: g_glassLevel = 1; SaveSettings(); ApplySettings(); break;
    case kBarGlassTinted: g_glassLevel = 2; SaveSettings(); ApplySettings(); break;
    case kBarToggleDock:
        if (IsWindowVisible(g_dock)) ShowWindow(g_dock, SW_HIDE);
        else { UpdateWindowPosition(g_dock, WindowKind::Dock); Render(g_dock, WindowKind::Dock); }
        break;
    case kBarHome: OpenShellLocation(L"shell:Profile"); break;
    case kBarDesktop: OpenShellLocation(L"shell:Desktop"); break;
    case kBarDocuments: OpenShellLocation(L"shell:Personal"); break;
    case kBarTemp: {
        const std::wstring directory = TempDirectory();
        if (!directory.empty()) OpenShellLocation(directory.c_str());
        break;
    }
    case kBarExpandIsland: OpenIslandPage(g_islandPage); break;
    case kBarCollapseIsland:
        g_islandPointerInside = false;
        KillTimer(g_window, kAutoCollapseTimerId);
        StartIslandMorph(false);
        break;
    case kBarShowDock:
        UpdateWindowPosition(g_dock, WindowKind::Dock);
        Render(g_dock, WindowKind::Dock);
        break;
    case kBarControlCenter:
        CollapseIslandForDialog();
        ShowControlCenter(g_menuBar, ControlCenterTab::Dock);
        break;
    case kBarHelp:
        ShowHelpWindow(g_menuBar);
        break;
    case kBarAbout:
        CollapseIslandForDialog();
        ShowControlCenter(g_menuBar, ControlCenterTab::About);
        break;
    }
}

void ShowMenuBarPopup(int item) {
    HMENU menu = CreateMenuBarPopup(item);
    if (!menu) return;
    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(g_menuBar);
    const UINT command = TrackPopupMenu(menu,
        TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        cursor.x, cursor.y, 0, g_menuBar, nullptr);
    DestroyMenu(menu);
    if (command) HandleMenuBarCommand(command);
    KeepIslandAboveMenuBar();
}

void StartIslandMorph(bool expand) {
    if (expand && g_islandHiddenForFullscreen) return;  // 全屏应用时不弹出
    const REAL current = IslandMorphProgress();
    const REAL target = expand ? 1.0f : 0.0f;
    if (!g_islandAnimating && current == target) return;

    g_expanded = expand;
    g_animationTargetExpanded = expand;
    g_islandAnimating = true;
    g_animationFromProgress = current;
    g_animationToProgress = target;
    g_animationStartTick = GetTickCount64();
    SetTimer(g_window, kAnimationTimerId, kAnimationFrameMs, nullptr);
    UpdateWindowPosition(g_window, WindowKind::Island);
    Render(g_window, WindowKind::Island);
}

void UpdateWindowPosition(HWND window, WindowKind kind) {
    if (!window) return;
    // 全屏应用在前台时保持隐藏，避免被展开/动画重新显示出来
    if (kind == WindowKind::Island && g_islandHiddenForFullscreen) {
        ShowWindow(window, SW_HIDE);
        return;
    }
    int width = kCollapsedW;
    int height = kCollapsedH;
    if (kind == WindowKind::Island) {
        const REAL progress = IslandMorphProgress();
        width = static_cast<int>(std::lround(kCollapsedW +
            (kExpandedW - kCollapsedW) * progress));
        height = static_cast<int>(std::lround(kCollapsedH +
            (kExpandedH - kCollapsedH) * progress));
    } else if (kind == WindowKind::MenuBar) {
        width = GetSystemMetrics(SM_CXSCREEN);
        height = kMenuBarH;
    } else {
        width = DockWidth();
        height = kDockH;
    }
    // 布局按逻辑像素算，落到窗口上用物理像素
    const int physicalWidth = ScalePx(width);
    const int physicalHeight = ScalePx(height);
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{ sizeof(info) };
    GetMonitorInfoW(monitor, &info);
    int x = info.rcWork.left + ((info.rcWork.right - info.rcWork.left) - physicalWidth) / 2;
    int y = info.rcWork.top + ScalePx(10);
    if (kind == WindowKind::MenuBar) {
        x = info.rcMonitor.left;
        y = info.rcMonitor.top;
    } else if (kind == WindowKind::Island) {
        x = info.rcMonitor.left + ((info.rcMonitor.right - info.rcMonitor.left) - physicalWidth) / 2;
        y = info.rcMonitor.top;
    } else {
        y = info.rcWork.bottom - physicalHeight - ScalePx(8);
    }
    HWND insertAfter = HWND_TOP;
    if (kind == WindowKind::Island) {
        if (g_expanded || g_islandAnimating) {
            if (!g_islandTemporarilyTopmost) {
                g_islandPreviousZOrder = GetWindow(window, GW_HWNDPREV);
                g_islandTemporarilyTopmost = true;
            }
            insertAfter = HWND_TOPMOST;
        } else if (g_islandTemporarilyTopmost) {
            insertAfter = IsWindow(g_islandPreviousZOrder)
                ? g_islandPreviousZOrder : HWND_BOTTOM;
            g_islandTemporarilyTopmost = false;
        }
    }
    SetWindowPos(window, insertAfter, x, y, physicalWidth, physicalHeight,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);

    // 顶部栏是一条半透明玻璃，一旦它排到灵动岛上面，岛就会被罩住发虚。
    // SetWindowPos 的 hWndInsertAfter 是"排在被移动窗口上面"的窗口，所以
    // 要让顶部栏待在岛下面，这里移动的是顶部栏：SetWindowPos(顶部栏, 岛)。
    if (kind == WindowKind::Island && !g_expanded && !g_islandAnimating &&
        IsWindow(g_menuBar) && IsWindowVisible(g_menuBar)) {
        SetWindowPos(g_menuBar, window, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

// 打开顶部栏菜单时 SetForegroundWindow 会把整条顶部栏升到非置顶层的最上面，
// 收起的灵动岛就落到了半透明玻璃的下面。菜单操作结束后把顶部栏移回岛的下方。
void KeepIslandAboveMenuBar() {
    if (!g_window || !g_menuBar) return;
    if (g_islandHiddenForFullscreen || !IsWindowVisible(g_window)) return;
    if (g_expanded || g_islandAnimating) return;
    SetWindowPos(g_menuBar, g_window, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}


void Render(HWND window, WindowKind kind) {
    if (!window) return;
    if (kind == WindowKind::DockPopup) {
        RenderDockPopup(window);
        return;
    }

    int width = kCollapsedW;
    int height = kCollapsedH;
    if (kind == WindowKind::Island) {
        const REAL progress = IslandMorphProgress();
        width = static_cast<int>(std::lround(kCollapsedW +
            (kExpandedW - kCollapsedW) * progress));
        height = static_cast<int>(std::lround(kCollapsedH +
            (kExpandedH - kCollapsedH) * progress));
    } else if (kind == WindowKind::MenuBar) {
        width = static_cast<int>(std::lround(GetSystemMetrics(SM_CXSCREEN) / g_uiScale));
        height = kMenuBarH;
    } else {
        width = DockWidth();
        height = kDockH;
    }
    const int physicalWidth = ScalePx(width);
    const int physicalHeight = ScalePx(height);
    // 直接画进分层窗口复用的 DIB，省掉每帧新建整张 Bitmap + LockBits 拷贝
    if (!g_layeredSurface.Ensure(physicalWidth, physicalHeight)) return;
    {
    Bitmap canvas(physicalWidth, physicalHeight, g_layeredSurface.width * 4,
                  PixelFormat32bppPARGB, static_cast<BYTE*>(g_layeredSurface.bits));
    if (canvas.GetLastStatus() != Ok) return;
    Graphics graphics(&canvas);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    // Layered windows use alpha blending; ClearType would add colored subpixel fringes.
    // Keep text at its native pixel size throughout the Morph animation.
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.Clear(Color(0, 0, 0, 0));
    // 缩放后所有布局代码仍按 96dpi 的逻辑坐标书写
    if (g_uiScale != 1.0f) graphics.ScaleTransform(g_uiScale, g_uiScale);
    if (kind == WindowKind::Dock) {
        // 分层窗口里 alpha=0 的像素会让鼠标点击穿透到下层。
        // Dock 的玻璃只在中间一条，上下留白是全透明的，点击落到那里就会被桌面接走，
        // 表现为"点图标完全没反应"。这里铺一层 alpha=1 的近透明底色：
        // 肉眼看不出来，但整块窗口都能接收鼠标消息。
        SolidBrush hitArea(Color(1, 0, 0, 0));
        graphics.FillRectangle(&hitArea, 0.0f, 0.0f,
                               static_cast<REAL>(width), static_cast<REAL>(height));
    }

    GraphicsPath capsule;
    REAL islandCapsuleX = 0.0f;
    REAL islandCapsuleWidth = 0.0f;
    if (kind == WindowKind::Island) {
        const REAL progress = IslandMorphProgress();
        // 收起态让胶囊占满窗口宽度、圆角等于高度的一半，读数才像"胶囊"而不是"细条"
        const REAL collapsedWidth = static_cast<REAL>(kCollapsedW);
        const REAL expandedWidth = static_cast<REAL>(kExpandedW - 16);
        const REAL collapsedRadius = static_cast<REAL>(kCollapsedH) / 2.0f;
        islandCapsuleX = 0.0f + (8.0f - 0.0f) * progress;
        islandCapsuleWidth = collapsedWidth + (expandedWidth - collapsedWidth) * progress;
        const REAL radius = collapsedRadius + (24.0f - collapsedRadius) * progress;
        AddRoundRect(capsule, islandCapsuleX, 0.0f, islandCapsuleWidth,
                     static_cast<REAL>(height), radius);
    } else if (kind == WindowKind::Dock) {
        AddRoundRect(capsule, 7.0f, static_cast<REAL>(kDockBackgroundY),
                     static_cast<REAL>(width - 14), static_cast<REAL>(kDockBackgroundH), 22.0f);
    } else {
        capsule.AddRectangle(RectF(0.0f, 0.0f, static_cast<REAL>(width), static_cast<REAL>(height)));
    }
    if (kind == WindowKind::Island) {
        // 深色玻璃：顶部略亮、底部收暗，用渐变 + 顶部内高光代替 1px 描边，去掉"白线"感
        LinearGradientBrush notch(
            RectF(0.0f, 0.0f, static_cast<REAL>(width), static_cast<REAL>(height)),
            Color(248, 18, 20, 28), Color(248, 7, 8, 12), LinearGradientModeVertical);
        graphics.FillPath(&notch, &capsule);
        Pen topLight(Color(30, 255, 255, 255), 1.0f);
        graphics.DrawLine(&topLight, islandCapsuleX + 22.0f, 1.0f,
                          islandCapsuleX + islandCapsuleWidth - 22.0f, 1.0f);
    } else {
        const BYTE backgroundAlpha = kind == WindowKind::MenuBar
            ? static_cast<BYTE>(std::min(190, GlassOpacity() + 24))
            : GlassOpacity();
        SolidBrush liquidGlass(ui::Glass(backgroundAlpha));
        graphics.FillPath(&liquidGlass, &capsule);

        if (kind == WindowKind::MenuBar) {
            // 顶部栏贴屏幕上缘，不需要描边；只在下沿加一根极淡的发丝线分界
            Pen hairline(Color(30, 10, 12, 18), 1.0f);
            graphics.DrawLine(&hairline, 0.0f, static_cast<REAL>(height) - 1.0f,
                              static_cast<REAL>(width), static_cast<REAL>(height) - 1.0f);
        } else {
            Pen border(Color(76, 255, 255, 255), 1.0f);
            graphics.DrawPath(&border, &capsule);
        }
    }

    if (kind == WindowKind::MenuBar) {
        RenderMenuBarContent(graphics, width, height);
    } else if (kind == WindowKind::Dock) {
        RenderDockContent(graphics, width, height);
    } else {
        RenderIslandContent(graphics, width, height, capsule);
    }

    }  // Graphics 析构后再把 DIB 交给分层窗口
    POINT destinationPoint{};
    RECT windowRect{};
    GetWindowRect(window, &windowRect);
    destinationPoint.x = windowRect.left;
    destinationPoint.y = windowRect.top;
    SIZE size{ physicalWidth, physicalHeight };
    POINT sourcePoint{ 0, 0 };
    BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(window, g_layeredSurface.screen, &destinationPoint, &size,
                        g_layeredSurface.memory, &sourcePoint, 0, &blend, ULW_ALPHA);
}

void CloseAllWindows() {
    CloseControlCenter();
    CloseHelpWindow();
    CloseDockPopup();
    const HWND island = g_window;
    const HWND menuBar = g_menuBar;
    const HWND dock = g_dock;
    if (island) DestroyWindow(island);
    if (menuBar) DestroyWindow(menuBar);
    if (dock) DestroyWindow(dock);
}

std::wstring PickApplicationFile(HWND owner) {
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    // .url 是 Steam 等游戏桌面快捷方式的实际格式（指向 steam:// 协议链接），
    // 不放进筛选器的话用户根本选不到这些游戏。
    dialog.lpstrFilter =
        L"应用程序 (*.exe;*.lnk;*.url)\0*.exe;*.lnk;*.url\0"
        L"所有文件 (*.*)\0*.*\0\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = static_cast<DWORD>(std::size(file));
    dialog.lpstrTitle = L"选择要添加到 Dock 的应用";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                   OFN_EXPLORER | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog) ? std::wstring(file) : L"";
}

bool AppendDockItem(const std::wstring& name, const std::wstring& command,
                    const std::wstring& iconFile) {
    if (g_dockItems.size() >= static_cast<size_t>(cfg::kMaxDockItems)) return false;
    CloseDockPopup();
    const wchar_t glyph = name.empty() ? L'A' : name.front();
    g_dockItems.push_back({
        name, command, iconFile, Color(255, 67, 126, 180), glyph
    });
    // 增量：只向 Shell 读新条目的一枚图标，保持 g_dockIcons 与 g_dockItems 平行
    if (g_dockIcons.size() + 1 == g_dockItems.size()) {
        const DockItem& item = g_dockItems.back();
        g_dockIcons.push_back(item.type == DockEntryType::Folder
                                  ? CreateFolderDockIcon(item)
                                  : LoadDockItemIcon(item));
    } else {
        ReloadDockIcons();
    }
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    ControlCenterOnDockChanged();
    return true;
}

void AddDockItemFromPath(const std::wstring& path) {
    if (path.empty()) return;
    std::wstring name;
    SHFILEINFOW info{};
    if (SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_DISPLAYNAME)) {
        name = info.szDisplayName;
    }
    if (name.empty()) {
        const size_t separator = path.find_last_of(L"\\/");
        name = separator == std::wstring::npos ? path : path.substr(separator + 1);
    }
    if (name.size() > 4 && (_wcsicmp(name.c_str() + name.size() - 4, L".lnk") == 0 ||
                            _wcsicmp(name.c_str() + name.size() - 4, L".url") == 0)) {
        name.resize(name.size() - 4);
    }
    AppendDockItem(name, path, path);
}

void AddDockApplication(HWND owner) {
    const std::wstring path = PickApplicationFile(owner);
    if (path.empty()) return;
    AddDockItemFromPath(path);
}

void RemoveDockApplication(int index) {
    if (index < 0 || index >= static_cast<int>(g_dockItems.size())) return;
    g_dockItems.erase(g_dockItems.begin() + index);
    g_dockHoverX = -1;
    // 只释放被删除的那个图标，其余图标不必向 Shell 重新读取
    if (g_dockIcons.size() == g_dockItems.size() + 1) {
        delete g_dockIcons[index];
        g_dockIcons.erase(g_dockIcons.begin() + index);
    } else {
        ReloadDockIcons();
    }
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    ControlCenterOnDockChanged();
}

void DissolveDockFolder(int index) {
    if (index < 0 || index >= static_cast<int>(g_dockItems.size()) ||
        g_dockItems[index].type != DockEntryType::Folder) return;
    std::vector<DockItem> children = std::move(g_dockItems[index].children);
    g_dockItems.erase(g_dockItems.begin() + index);
    g_dockItems.insert(g_dockItems.begin() + index,
        std::make_move_iterator(children.begin()), std::make_move_iterator(children.end()));
    ReloadDockIcons();
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    ControlCenterOnDockChanged();
}

void ShowRecycleBinMenu(HWND owner) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kDockOpenRecycleBin, L"打开回收站");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kDockEmptyRecycleBin, L"清空回收站…");
    POINT cursor{};
    GetCursorPos(&cursor);
    const UINT selected = TrackPopupMenu(menu,
        TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        cursor.x, cursor.y, 0, owner, nullptr);
    DestroyMenu(menu);
    if (selected == kDockOpenRecycleBin) {
        ShellExecuteW(owner, L"open", L"shell:RecycleBinFolder", nullptr, nullptr, SW_SHOWNORMAL);
    } else if (selected == kDockEmptyRecycleBin) {
        SHQUERYRBINFO info{};
        info.cbSize = sizeof(info);
        if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &info)) && info.i64NumItems == 0) {
            MessageBoxW(owner, L"回收站已经是空的。", L"回收站", MB_OK | MB_ICONINFORMATION);
        } else {
            SHEmptyRecycleBinW(owner, nullptr, SHERB_NOSOUND);
        }
    }
}

// ---- 文件夹重命名：一个最小的模态输入窗（Enter 确定 / Esc 取消） ----
HWND g_inputWindow = nullptr;
HWND g_inputEdit = nullptr;
bool g_inputAccepted = false;
std::wstring g_inputText;

LRESULT CALLBACK TextInputProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND:
        if (HIWORD(wParam) == BN_CLICKED) {
            const int id = LOWORD(wParam);
            if (id == IDOK) {
                wchar_t buffer[128]{};
                if (g_inputEdit) GetWindowTextW(g_inputEdit, buffer, 128);
                g_inputText = buffer;
                g_inputAccepted = true;
                DestroyWindow(window);
                return 0;
            }
            if (id == IDCANCEL) {
                g_inputAccepted = false;
                DestroyWindow(window);
                return 0;
            }
        }
        break;
    case WM_CLOSE:
        g_inputAccepted = false;
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        g_inputWindow = nullptr;
        g_inputEdit = nullptr;
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}


// 通用单行输入小窗：标题、上方说明和最大长度可定制。
std::wstring PromptText(HWND owner, const wchar_t* title, const wchar_t* label,
                        const std::wstring& current, int maxLength, bool* accepted) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool classReady = false;
    if (!classReady) {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = TextInputProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = L"WinIslandTextInput";
        classReady = RegisterClassExW(&windowClass) != 0;
        if (!classReady) return current;
    }

    const int dialogWidth = ScalePx(380);
    const int dialogHeight = ScalePx(158);
    HMONITOR monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{ sizeof(info) };
    GetMonitorInfoW(monitor, &info);
    const int x = info.rcWork.left +
        ((info.rcWork.right - info.rcWork.left) - dialogWidth) / 2;
    const int y = info.rcWork.top +
        ((info.rcWork.bottom - info.rcWork.top) - dialogHeight) / 2;

    g_inputAccepted = false;
    g_inputText = current;
    g_inputWindow = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"WinIslandTextInput",
                                   title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                                   x, y, dialogWidth, dialogHeight, owner, nullptr, instance,
                                   nullptr);
    if (!g_inputWindow) return current;

    const HFONT uiFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HWND labelText = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE,
                                     ScalePx(20), ScalePx(12), ScalePx(340), ScalePx(18),
                                     g_inputWindow, nullptr, instance, nullptr);
    g_inputEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", current.c_str(),
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                  ScalePx(20), ScalePx(34), ScalePx(340), ScalePx(26),
                                  g_inputWindow,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(1001)),
                                  instance, nullptr);
    HWND okButton = CreateWindowExW(0, L"BUTTON", L"确定",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                    ScalePx(200), ScalePx(76), ScalePx(76), ScalePx(28),
                                    g_inputWindow,
                                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)),
                                    instance, nullptr);
    HWND cancelButton = CreateWindowExW(0, L"BUTTON", L"取消",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                        ScalePx(286), ScalePx(76), ScalePx(76), ScalePx(28),
                                        g_inputWindow,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDCANCEL)),
                                        instance, nullptr);
    if (uiFont) {
        SendMessageW(labelText, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(g_inputEdit, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(okButton, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(cancelButton, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
    }
    SendMessageW(g_inputEdit, EM_SETLIMITTEXT, static_cast<WPARAM>(maxLength), 0);
    SendMessageW(g_inputEdit, EM_SETSEL, 0, -1);

    ShowWindow(g_inputWindow, SW_SHOW);
    SetForegroundWindow(g_inputWindow);
    SetFocus(g_inputEdit);

    MSG message{};
    while (g_inputWindow && GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (g_inputWindow && IsDialogMessageW(g_inputWindow, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (accepted) *accepted = g_inputAccepted;
    return g_inputAccepted ? g_inputText : current;
}

std::wstring PromptFolderName(HWND owner, const std::wstring& current) {
    return PromptText(owner, L"重命名文件夹", L"文件夹名称", current, 32, nullptr);
}

void ShowContextMenu(HWND owner) {
    HMENU menu = CreatePopupMenu();
    const bool dockMenu = owner == g_dock;
    const DockSpecial special = dockMenu ? DockSpecialAtX(g_dockHoverX) : DockSpecial::None;
    if (dockMenu && special == DockSpecial::RecycleBin) {
        DestroyMenu(menu);
        ShowRecycleBinMenu(owner);
        return;
    }
    const int hovered = dockMenu ? HoveredDockIndex() : -1;
    AppendMenuW(menu, MF_STRING, kOpenControlCenter, L"打开控制中心...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (dockMenu) {
        AppendMenuW(menu, MF_STRING, kAddDockApp, L"添加应用到 Dock...");
        AppendMenuW(menu, MF_STRING, kAddDockFromStartMenu, L"从开始菜单添加应用...");
        if (hovered >= 0) {
            std::wstring removeLabel = L"从 Dock 移除“" + g_dockItems[hovered].name + L"”";
            AppendMenuW(menu, MF_STRING, kRemoveDockApp, removeLabel.c_str());
            if (g_dockItems[hovered].type == DockEntryType::Folder) {
                AppendMenuW(menu, MF_STRING, kDockRenameFolder, L"重命名文件夹...");
                AppendMenuW(menu, MF_STRING, kDockDissolveFolder, L"解散此应用文件夹");
            }
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }

    HMENU glassMenu = CreatePopupMenu();
    AppendMenuW(glassMenu, MF_STRING | (g_glassLevel == 0 ? MF_CHECKED : 0), kGlassClear, L"高透明");
    AppendMenuW(glassMenu, MF_STRING | (g_glassLevel == 1 ? MF_CHECKED : 0), kGlassMedium, L"平衡");
    AppendMenuW(glassMenu, MF_STRING | (g_glassLevel == 2 ? MF_CHECKED : 0), kGlassTinted, L"清晰");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(glassMenu), L"玻璃透明度");

    HMENU fishMenu = CreatePopupMenu();
    AppendMenuW(fishMenu, MF_STRING | (g_fisheyeLevel == 0 ? MF_CHECKED : 0), kFishEyeOff, L"关闭");
    AppendMenuW(fishMenu, MF_STRING | (g_fisheyeLevel == 1 ? MF_CHECKED : 0), kFishEyeSoft, L"柔和鱼眼");
    AppendMenuW(fishMenu, MF_STRING | (g_fisheyeLevel == 2 ? MF_CHECKED : 0), kFishEyeStrong, L"强鱼眼");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(fishMenu), L"Dock 鱼眼效果");

    // 界面缩放：自动（按分辨率）/ 固定几档，重启后生效
    HMENU scaleMenu = CreatePopupMenu();
    const int currentScale = static_cast<int>(std::lround(g_uiScale * 100.0f));
    const int configured = g_uiScaleConfigured;
    AppendMenuW(scaleMenu, MF_STRING | (configured == 0 ? MF_CHECKED : 0),
                kScaleAuto, L"自动（按分辨率）");
    struct { UINT id; int percent; } scaleItems[] = {
        { kScale110, 110 }, { kScale125, 125 }, { kScale150, 150 },
        { kScale175, 175 }, { kScale200, 200 }};
    for (const auto& item : scaleItems) {
        wchar_t label[32]{};
        swprintf_s(label, L"%d%%%s", item.percent,
                   configured == item.percent ? L"  （当前）" : L"");
        AppendMenuW(scaleMenu, MF_STRING | (configured == item.percent ? MF_CHECKED : 0),
                    item.id, label);
    }
    wchar_t scaleLabel[64]{};
    swprintf_s(scaleLabel, L"界面缩放（当前 %d%%）", currentScale);
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(scaleMenu), scaleLabel);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"退出 WinIsland");
    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(owner);
    const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                         cursor.x, cursor.y, 0, owner, nullptr);
    DestroyMenu(menu);
    switch (selected) {
    case kOpenControlCenter:
        CollapseIslandForDialog();
        ShowControlCenter(owner, ControlCenterTab::Dock);
        return;
    case kAddDockApp:
        AddDockApplication(owner);
        return;
    case kAddDockFromStartMenu:
        CollapseIslandForDialog();
        ShowControlCenter(owner, ControlCenterTab::Dock, true);
        return;
    case kRemoveDockApp:
        RemoveDockApplication(hovered);
        return;
    case kDockRenameFolder: {
        if (hovered >= 0 && hovered < static_cast<int>(g_dockItems.size()) &&
            g_dockItems[hovered].type == DockEntryType::Folder) {
            const std::wstring renamed = PromptFolderName(owner, g_dockItems[hovered].name);
            if (!renamed.empty() && renamed != g_dockItems[hovered].name) {
                g_dockItems[hovered].name = renamed;
                SaveDockItems();
                Render(g_dock, WindowKind::Dock);
            }
        }
        return;
    }
    case kDockDissolveFolder:
        DissolveDockFolder(hovered);
        return;
    case kGlassClear: g_glassLevel = 0; break;
    case kGlassMedium: g_glassLevel = 1; break;
    case kGlassTinted: g_glassLevel = 2; break;
    case kFishEyeOff: g_fisheyeLevel = 0; break;
    case kFishEyeSoft: g_fisheyeLevel = 1; break;
    case kFishEyeStrong: g_fisheyeLevel = 2; break;
    // 界面缩放：写进 settings.ini 并立即重建所有窗口与字体，不重启
    case kScaleAuto:
    case kScale110:
    case kScale125:
    case kScale150:
    case kScale175:
    case kScale200: {
        int percent = 0;
        if (selected == kScale110) percent = 110;
        else if (selected == kScale125) percent = 125;
        else if (selected == kScale150) percent = 150;
        else if (selected == kScale175) percent = 175;
        else if (selected == kScale200) percent = 200;
        ApplyUiScaleLive(percent, owner);
        return;
    }
    case kMenuExit:
        PostMessageW(g_window, WM_APP_EXIT, 0, 0);
        return;
    default:
        return;
    }
    SaveSettings();
    ApplySettings();
    ControlCenterOnDockChanged();
}

// 把诊断写入 exe 目录下的 dock-launch.log
void LogLaunch(const wchar_t* format, ...) {
    wchar_t exePath[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    std::wstring log(exePath, n);
    const size_t slash = log.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    log.resize(slash + 1);
    log += L"dock-launch.log";
    // 超过 256KB 轮转一份，避免日志无限增长
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(log.c_str(), GetFileExInfoStandard, &attributes) &&
        attributes.nFileSizeHigh == 0 && attributes.nFileSizeLow > 256 * 1024) {
        const std::wstring previous = log + L".1";
        DeleteFileW(previous.c_str());
        MoveFileExW(log.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, log.c_str(), L"a, ccs=UTF-8") != 0 || !f) return;
    va_list args;
    va_start(args, format);
    vfwprintf(f, format, args);
    va_end(args);
    fwprintf(f, L"\n");
    fclose(f);
}

// 把 .lnk 解析成「目标 exe + 工作目录 + 参数」。
// 不能直接用 ShellExecuteEx 打开 .lnk：实测本机经快捷方式启动微信/企业微信
// 会立刻崩溃（企业微信返回 0x80000003），直接启动目标 exe 则完全正常。
bool ResolveShortcut(const std::wstring& shortcutPath, std::wstring& target,
                     std::wstring& workingDir, std::wstring& arguments) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))) || !link) return false;
    bool ok = false;
    IPersistFile* file = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file))) && file) {
        if (SUCCEEDED(file->Load(shortcutPath.c_str(), STGM_READ))) {
            wchar_t path[MAX_PATH]{};
            WIN32_FIND_DATAW data{};
            if (SUCCEEDED(link->GetPath(path, MAX_PATH, &data, SLGP_UNCPRIORITY)) &&
                path[0] != L'\0') {
                target = path;
                wchar_t dir[MAX_PATH]{};
                if (SUCCEEDED(link->GetWorkingDirectory(dir, MAX_PATH)) && dir[0] != L'\0') {
                    workingDir = dir;
                }
                wchar_t args[1024]{};
                if (SUCCEEDED(link->GetArguments(args, 1024))) arguments = args;
                ok = true;
            }
        }
        file->Release();
    }
    link->Release();
    return ok;
}

void ActivateDockEntry(HWND owner, int index);
void LaunchDockCommandDirect(const std::wstring& command);
void StartLaunchTarget(const std::wstring& target);
int LaunchHelperMain(const std::wstring& target);

// 微信经 shell 快捷方式启动会崩溃（实测 0x80000003），对它优先直接启动目标 exe。
// 企业微信同样会崩，但直接启动也会崩；实测经 Shell.Application COM 启动正常，
// 所以企业微信交给 COM 路径处理。
bool ShortcutPrefersDirectLaunch(const std::wstring& shortcut) {
    std::wstring target, workingDir, arguments;
    if (!ResolveShortcut(shortcut, target, workingDir, arguments)) return false;
    const size_t slash = target.find_last_of(L"\\/");
    const std::wstring name = slash == std::wstring::npos ? target : target.substr(slash + 1);
    return _wcsicmp(name.c_str(), L"Weixin.exe") == 0;
}

void ActivateDockEntry(HWND owner, int index) {
    if (index < 0 || index >= static_cast<int>(g_dockItems.size())) return;
    if (g_dockItems[index].type == DockEntryType::Folder) {
        OpenDockFolderPopup(index, static_cast<int>(DockItemCenter(index)));
        return;
    }

    const std::wstring command = g_dockItems[index].command;
    LogLaunch(L"[%d] %ls -> [%ls]", index, g_dockItems[index].name.c_str(), command.c_str());
    if (command.empty()) return;

    // 所有启动统一交给脱离宿主 job 的助手进程（shell 语义 + 崩溃回退）
    StartLaunchTarget(command);
}

// 解析 .lnk 后直接启动目标 exe（部分程序经 shell 快捷方式启动会崩溃，作为回退路径）
void LaunchDockCommandDirect(const std::wstring& command) {
    if (command.size() > 4 && _wcsicmp(command.c_str() + command.size() - 4, L".lnk") == 0) {
        std::wstring target, workingDir, arguments;
        const bool resolved = ResolveShortcut(command, target, workingDir, arguments);
        LogLaunch(L"  resolve=%d target=[%ls] dir=[%ls]", resolved ? 1 : 0,
                  target.c_str(), workingDir.c_str());
        if (resolved && !target.empty()) {
            if (workingDir.empty()) {
                workingDir = target;
                const size_t slash = workingDir.find_last_of(L"\\/");
                if (slash != std::wstring::npos) workingDir.resize(slash);
            }
            std::wstring cmdLine = L"\"" + target + L"\"";
            if (!arguments.empty()) cmdLine += L" " + arguments;
            STARTUPINFOW startup{ sizeof(startup) };
            PROCESS_INFORMATION process{};
            // CREATE_BREAKAWAY_FROM_JOB：让新进程脱离本进程所在的 job object。
            // 否则宿主进程（或它的 job）结束时，被启动的程序会被系统一并终止。
            // 某些环境不允许 breakaway，失败时退回普通启动。
            DWORD flags = CREATE_BREAKAWAY_FROM_JOB;
            BOOL started = CreateProcessW(target.c_str(), cmdLine.data(), nullptr, nullptr,
                                          FALSE, flags, nullptr, workingDir.empty() ? nullptr
                                                                                   : workingDir.c_str(),
                                          &startup, &process);
            if (!started) {
                started = CreateProcessW(target.c_str(), cmdLine.data(), nullptr, nullptr,
                                         FALSE, 0, nullptr,
                                         workingDir.empty() ? nullptr : workingDir.c_str(),
                                         &startup, &process);
            }
            if (started) {
                LogLaunch(L"  CreateProcess OK pid=%lu", process.dwProcessId);
                CloseHandle(process.hThread);
                // 起一个短命线程观察它是否立刻退出，把退出码记进日志，
                // 便于区分"启动失败"与"启动后自己崩溃"。
                {
                    const DWORD watchedPid = process.dwProcessId;
                    HANDLE watched = process.hProcess;
                    std::thread([watched, watchedPid]() {
                        const DWORD wait = WaitForSingleObject(watched, 5000);
                        if (wait == WAIT_OBJECT_0) {
                            DWORD code = 0;
                            GetExitCodeProcess(watched, &code);
                            LogLaunch(L"  pid=%lu exited early code=0x%08lX",
                                      watchedPid, code);
                        }
                        CloseHandle(watched);
                    }).detach();
                }
                return;
            }
            LogLaunch(L"  CreateProcess FAILED err=%lu", GetLastError());
        }
    }

    const HINSTANCE shellResult = ShellExecuteW(g_dock, L"open", command.c_str(),
                                                nullptr, nullptr, SW_SHOWNORMAL);
    LogLaunch(L"  ShellExecute ret=%lld",
              static_cast<long long>(reinterpret_cast<INT_PTR>(shellResult)));
}

// shellapi.h 把 ShellExecute 宏映射到 ShellExecuteW，会干扰 COM 接口的同名方法
#undef ShellExecute

// 让资源管理器（Shell.Application COM 服务器）自己启动目标：
// 使用 shell 自己的环境与令牌，可避开宿主启动器注入的环境/DLL 问题。
bool ShellExecuteViaCom(const std::wstring& target, HRESULT& resultOut) {
    static const CLSID kShellApplication =
        { 0x13709620, 0xC279, 0x11CE, { 0xA4, 0x9E, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
    IShellDispatch2* shell = nullptr;
    const HRESULT created = CoCreateInstance(kShellApplication, nullptr, CLSCTX_ALL,
                                             IID_IShellDispatch2,
                                             reinterpret_cast<void**>(&shell));
    if (FAILED(created) || !shell) {
        resultOut = created;
        return false;
    }
    VARIANT args, directory, operation, show;
    VariantInit(&args);
    VariantInit(&directory);
    VariantInit(&operation);
    VariantInit(&show);
    args.vt = VT_BSTR; args.bstrVal = SysAllocString(L"");
    directory.vt = VT_BSTR; directory.bstrVal = SysAllocString(L"");
    operation.vt = VT_BSTR; operation.bstrVal = SysAllocString(L"open");
    show.vt = VT_I4; show.lVal = SW_SHOWNORMAL;
    BSTR file = SysAllocString(target.c_str());
    const HRESULT result = shell->ShellExecute(file, args, directory, operation, show);
    SysFreeString(file);
    SysFreeString(args.bstrVal);
    SysFreeString(directory.bstrVal);
    SysFreeString(operation.bstrVal);
    shell->Release();
    resultOut = result;
    return SUCCEEDED(result);
}

// ---- 启动助手：在脱离宿主 job 的小进程里执行 shell 启动 ----
int LaunchHelperMain(const std::wstring& target) {
    LogLaunch(L"[helper] target=[%ls]", target.c_str());
    const bool comInitialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    const bool isShortcut =
        target.size() > 4 && _wcsicmp(target.c_str() + target.size() - 4, L".lnk") == 0;
    if (isShortcut && ShortcutPrefersDirectLaunch(target)) {
        LogLaunch(L"  helper: direct-first");
        LaunchDockCommandDirect(target);
    } else {
        std::wstring effective = target;
        bool isFolderOpen = false;
        if (!isShortcut && _wcsicmp(target.c_str(), L"explorer.exe") == 0) {
            // 不再新起 explorer.exe（会 0xc0000142），改为让 shell 打开用户目录
            isFolderOpen = true;
            PWSTR profile = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, KF_FLAG_DEFAULT,
                                               nullptr, &profile)) && profile) {
                effective = profile;
                CoTaskMemFree(profile);
            } else {
                effective = L"C:\\";
            }
        }
        HRESULT comResult = E_FAIL;
        if (isFolderOpen) {
            // 文件夹走 ShellExecuteEx 的 shell 打开流程（不是进程内 Shell.Application）
            SHELLEXECUTEINFOW info{ sizeof(info) };
            info.fMask = SEE_MASK_FLAG_NO_UI;
            info.lpVerb = L"open";
            info.lpFile = effective.c_str();
            info.nShow = SW_SHOWNORMAL;
            const BOOL ok = ShellExecuteExW(&info);
            LogLaunch(L"  helper: folder open %s target=[%ls] err=%lu",
                      ok ? L"OK" : L"FAILED", effective.c_str(), ok ? 0 : GetLastError());
            if (!ok) {
                comResult = E_FAIL;
                if (ShellExecuteViaCom(effective, comResult)) {
                    LogLaunch(L"  helper: folder fallback COM OK");
                } else {
                    LogLaunch(L"  helper: folder fallback COM FAILED hr=0x%08lX",
                              static_cast<unsigned long>(comResult));
                }
            }
        } else if (ShellExecuteViaCom(effective, comResult)) {
            LogLaunch(L"  helper: shell COM OK target=[%ls]", effective.c_str());
        } else {
            LogLaunch(L"  helper: shell COM FAILED hr=0x%08lX; ShellExecuteEx fallback",
                      static_cast<unsigned long>(comResult));
            SHELLEXECUTEINFOW info{ sizeof(info) };
            info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
            info.lpVerb = L"open";
            info.lpFile = effective.c_str();
            info.nShow = SW_SHOWNORMAL;
            if (ShellExecuteExW(&info)) {
                LogLaunch(L"  helper: ShellExecuteEx OK hProcess=%p", info.hProcess);
                if (info.hProcess) {
                    if (isShortcut) {
                        // 快捷方式：进程若以崩溃码退出，回退到直接启动目标 exe
                        const DWORD wait = WaitForSingleObject(info.hProcess, 3000);
                        if (wait == WAIT_OBJECT_0) {
                            DWORD code = 0;
                            GetExitCodeProcess(info.hProcess, &code);
                            LogLaunch(L"  helper: pid=%lu exited early code=0x%08lX",
                                      GetProcessId(info.hProcess), code);
                            if (code >= 0x80000000u) {
                                LogLaunch(L"  helper: fallback direct");
                                LaunchDockCommandDirect(target);
                            }
                        }
                    }
                    CloseHandle(info.hProcess);
                }
            } else {
                LogLaunch(L"  helper: ShellExecuteEx FAILED err=%lu", GetLastError());
                if (isShortcut) {
                    LogLaunch(L"  helper: fallback direct");
                    LaunchDockCommandDirect(target);
                }
            }
        }
    }
    if (comInitialized) CoUninitialize();
    return 0;
}

// 主进程用 CREATE_BREAKAWAY_FROM_JOB 启动助手，避免子进程继承宿主 job
void StartLaunchTarget(const std::wstring& target) {
    const bool isShortcut =
        target.size() > 4 && _wcsicmp(target.c_str() + target.size() - 4, L".lnk") == 0;
    auto fallback = [&target, isShortcut]() {
        if (isShortcut) {
            LaunchDockCommandDirect(target);
        } else {
            ShellExecuteW(g_dock, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    };

    wchar_t exePath[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        fallback();
        return;
    }
    std::wstring cmdLine =
        L"\"" + std::wstring(exePath, length) + L"\" --launch \"" + target + L"\"";
    // 助手使用一个确定存在的工作目录，避免宿主启动器留下无效 cwd
    std::wstring helperDir(exePath, length);
    const size_t separator = helperDir.find_last_of(L"\\/");
    if (separator != std::wstring::npos) helperDir.resize(separator);
    STARTUPINFOW startup{ sizeof(startup) };
    PROCESS_INFORMATION process{};
    DWORD flags = CREATE_BREAKAWAY_FROM_JOB;
    BOOL started = CreateProcessW(exePath, cmdLine.data(), nullptr, nullptr, FALSE, flags,
                                  nullptr, helperDir.c_str(), &startup, &process);
    if (!started) {
        LogLaunch(L"  helper breakaway failed err=%lu; retry without", GetLastError());
        started = CreateProcessW(exePath, cmdLine.data(), nullptr, nullptr, FALSE, 0,
                                 nullptr, helperDir.c_str(), &startup, &process);
    }
    if (started) {
        LogLaunch(L"  helper started pid=%lu target=[%ls]", process.dwProcessId,
                  target.c_str());
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    } else {
        LogLaunch(L"  helper failed err=%lu; fallback", GetLastError());
        fallback();
    }
}


void ActivateDockSpecial(HWND owner, DockSpecial special) {
    switch (special) {
    case DockSpecial::Stack: OpenDockStackPopup(); break;
    case DockSpecial::WinIsland:
        ShowControlCenter(owner, ControlCenterTab::Dock);
        break;
    case DockSpecial::RecycleBin:
        ShellExecuteW(owner, L"open", L"shell:RecycleBinFolder", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    default: break;
    }
}

void FinishDockDrag(int x) {
    if (g_dockDragSource < 0 || g_dockDragSource >= static_cast<int>(g_dockItems.size())) return;
    const int source = g_dockDragSource;
    // 长按后没动过就松手（没有拖到别的落点）：按一次点击处理，
    // 避免用户按住超过长按阈值再松开时”点了没反应”。
    // 必须用”整个拖拽过程中是否移动过”来判断，不能只看松开时的 x：
    // 竖向拖动（x 不变）或拖走再拖回来时，只比 x 会把拖拽误判成点击、把应用打开。
    if (g_dockDragTarget < 0 && !g_dockDragMoved) {
        ActivateDockEntry(g_dock, source);
        return;
    }
    if (g_dockDragTarget >= 0 && g_dockDragTarget != source &&
        std::abs(x - DockItemCenter(g_dockDragTarget)) <= kDockFolderDropRadius) {
        if (g_dockItems[g_dockDragTarget].type == DockEntryType::Folder) {
            AddDockItemToFolder(source, g_dockDragTarget);
        } else if (DockItemsCanBeCombined(source, g_dockDragTarget)) {
            CombineDockItems(source, g_dockDragTarget);
        }
        return;
    }
    if (g_dockItems.empty()) return;
    const int boundedX = std::clamp(x, 0, DockLeftSectionWidth() - 1);
    int target = static_cast<int>(std::round(
        (static_cast<REAL>(boundedX) - DockItemCenter(0)) / kDockEntrySpacing));
    target = std::clamp(target, 0, static_cast<int>(g_dockItems.size()) - 1);
    ReorderDockItem(source, target);
}

void UpdateDockDragPosition(int x, int y) {
    const int rawX = x;
    g_dockDragX = std::clamp(rawX, 0, DockLeftSectionWidth() - 24);
    g_dockDragY = y;
    g_dockHoverX = g_dockDragX;
    if (std::abs(x - g_dockPressPoint.x) > 6 || std::abs(y - g_dockPressPoint.y) > 6) {
        g_dockDragMoved = true;
    }
    const int candidate = rawX < DockLeftSectionWidth()
        ? DockEntryAtX(g_dockDragX) : -1;
    g_dockDragTarget = candidate >= 0 && candidate != g_dockDragSource &&
        std::abs(rawX - DockItemCenter(candidate)) <= kDockFolderDropRadius &&
        DockItemsCanBeCombined(g_dockDragSource, candidate) ? candidate : -1;
}

void ResetDockDragState() {
    KillTimer(g_dock, kDockLongPressTimerId);
    KillTimer(g_dock, kDockDragPollTimerId);
    g_dockPressedIndex = -1;
    g_dockDragSource = -1;
    g_dockDragTarget = -1;
    g_dockDragging = false;
    g_dockDragMoved = false;
    g_dockButtonHeld = false;
    if (GetCapture() == g_dock) ReleaseCapture();
}

// 顶部栏内容没变（同一分钟、电池与设备电量不变）时不重绘整屏
void RefreshMenuBarStatus() {
    // 设备电量也画在顶部栏右侧，数值变化时要跟着重绘
    const auto deviceKey = [](const mi::DeviceEntry& device) {
        return std::to_wstring(device.present ? 1 : 0) + L":" +
               std::to_wstring(device.battery);
    };
    const std::wstring status = BatteryText() + L"|" + CurrentDate() + L"|" +
                                CurrentTime() + L"|" + deviceKey(g_deviceMouse) +
                                deviceKey(g_deviceKeyboard) + deviceKey(g_deviceHeadset);
    if (status == g_lastMenuBarStatus) return;
    g_lastMenuBarStatus = status;
    Render(g_menuBar, WindowKind::MenuBar);
}

// 前台是否为全屏应用（游戏 / 演示 / 全屏视频等）
bool FullscreenAppInForeground() {
    const HWND foreground = GetForegroundWindow();
    if (!foreground) return false;
    if (foreground == g_window || foreground == g_menuBar || foreground == g_dock ||
        foreground == g_dockPopup) {
        return false;
    }

    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) &&
        (state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN ||
         state == QUNS_PRESENTATION_MODE)) {
        return true;
    }

    // 无边框全屏游戏不一定上报 D3D 全屏状态，再看窗口是否铺满整个显示器
    RECT rect{};
    if (!GetWindowRect(foreground, &rect)) return false;
    const HMONITOR monitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{ sizeof(info) };
    if (!GetMonitorInfoW(monitor, &info)) return false;
    const RECT& bounds = info.rcMonitor;
    if (rect.left > bounds.left + 1 || rect.top > bounds.top + 1 ||
        rect.right < bounds.right - 1 || rect.bottom < bounds.bottom - 1) {
        return false;
    }
    wchar_t className[64]{};
    GetClassNameW(foreground, className, 64);
    return _wcsicmp(className, L"Progman") != 0 &&
           _wcsicmp(className, L"WorkerW") != 0 &&
           _wcsicmp(className, L"Shell_TrayWnd") != 0;
}

// 全屏应用在前台时隐藏灵动岛，退出全屏后恢复
void UpdateIslandFullscreenVisibility() {
    const bool fullscreen = FullscreenAppInForeground();
    if (fullscreen == g_islandHiddenForFullscreen) return;
    g_islandHiddenForFullscreen = fullscreen;
    if (fullscreen) {
        g_islandPointerInside = false;
        KillTimer(g_window, kAutoCollapseTimerId);
        KillTimer(g_window, kAnimationTimerId);
        g_islandAnimating = false;
        g_expanded = false;
        g_animationTargetExpanded = false;
        ShowWindow(g_window, SW_HIDE);
    } else {
        UpdateWindowPosition(g_window, WindowKind::Island);
        Render(g_window, WindowKind::Island);
    }
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_NCHITTEST:
        if (window == g_menuBar) {
            POINT cursor{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            RECT bounds{};
            GetWindowRect(window, &bounds);
            const int localX = UnscalePx(cursor.x - bounds.left);
            const int localY = UnscalePx(cursor.y - bounds.top);
            return localY >= 0 && localY < kMenuBarH && MenuBarItemAtX(localX) >= 0
                ? HTCLIENT : HTTRANSPARENT;
        }
        break;
    case WM_CREATE: {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        const auto kind = static_cast<WindowKind>(reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        SetWindowLongPtrW(window, GWLP_USERDATA, static_cast<LONG_PTR>(kind));
        if (kind == WindowKind::Island) {
            UpdateSystemStats();
            SetTimer(window, kTimerId, kTimerMs, nullptr);
            SetTimer(window, kHoverPollTimerId, kHoverPollMs, nullptr);
            AddClipboardFormatListener(window);
        } else if (kind == WindowKind::Dock) {
            TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, window, 0 };
            TrackMouseEvent(&tracking);
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (window == g_dockPopup) {
            DockPopupHandleMouseMove(UnscalePx(GET_X_LPARAM(lParam)),
                                     UnscalePx(GET_Y_LPARAM(lParam)));
        } else if (window == g_menuBar) {
            const int hover = MenuBarItemAtX(UnscalePx(GET_X_LPARAM(lParam)));
            if (hover != g_menuBarHoverItem) {
                g_menuBarHoverItem = hover;
                Render(g_menuBar, WindowKind::MenuBar);
            }
            TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, window, 0 };
            TrackMouseEvent(&tracking);
        } else if (window == g_window) {
            g_islandPointerInside = true;
            KillTimer(window, kAutoCollapseTimerId);
            if (!g_expanded) {
                if (g_mediaPlaying && !g_islandPageChangedByUser) {
                    g_islandPage = IslandPage::Player;
                }
                StartIslandMorph(true);
            }
            TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, window, 0 };
            TrackMouseEvent(&tracking);
        } else if (static_cast<WindowKind>(GetWindowLongPtrW(window, GWLP_USERDATA)) == WindowKind::Dock) {
            g_dockHoverX = UnscalePx(GET_X_LPARAM(lParam));
            if (g_dockDragging) {
                UpdateDockDragPosition(UnscalePx(GET_X_LPARAM(lParam)),
                                       UnscalePx(GET_Y_LPARAM(lParam)));
            }
            Render(g_dock, WindowKind::Dock);
            TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, window, 0 };
            TrackMouseEvent(&tracking);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (window == g_dockPopup) {
            DockPopupHandleMouseLeave();
        } else if (window == g_menuBar) {
            g_menuBarHoverItem = -1;
            Render(g_menuBar, WindowKind::MenuBar);
        } else if (window == g_dock) {
            g_dockHoverX = -1;
            Render(g_dock, WindowKind::Dock);
        } else if (window == g_window && g_expanded) {
            g_islandPointerInside = false;
            SetTimer(window, kAutoCollapseTimerId, kAutoCollapseDelayMs, nullptr);
        }
        return 0;
    case WM_TIMER:
        if (window == g_dock && wParam == kDockPopupPollTimerId) {
            DockPopupHandleTimer();
            return 0;
        }
        if (window == g_dock && wParam == kDockDragPollTimerId) {
            // 定时器必须按 ID 无条件收口：若拖拽状态已被清掉却让消息落到末尾的
            // 默认分支，就会每秒 60 次全量重绘 + GetIfTable2。
            if (!g_dockDragging) {
                KillTimer(g_dock, kDockDragPollTimerId);
                return 0;
            }
            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(g_dock, &cursor);
            const int logicalX = UnscalePx(cursor.x);
            const int logicalY = UnscalePx(cursor.y);
            UpdateDockDragPosition(logicalX, logicalY);
            if (!g_dockButtonHeld) {
                const int dropX = logicalX;
                KillTimer(g_dock, kDockDragPollTimerId);
                FinishDockDrag(dropX);
                ResetDockDragState();
            }
            Render(g_dock, WindowKind::Dock);
            return 0;
        }
        if (window == g_dock && wParam == kDockLongPressTimerId) {
            KillTimer(g_dock, kDockLongPressTimerId);
            const bool stillDown = g_dockButtonHeld;
            if (g_dockPressedIndex >= 0 && stillDown) {
                POINT cursor{};
                GetCursorPos(&cursor);
                ScreenToClient(g_dock, &cursor);
                cursor.x = UnscalePx(cursor.x);
                cursor.y = UnscalePx(cursor.y);
                g_dockDragging = true;
                g_dockDragMoved = false;
                g_dockDragSource = g_dockPressedIndex;
                g_dockDragTarget = -1;
                g_dockDragX = cursor.x;
                g_dockDragY = cursor.y;
                g_dockHoverX = cursor.x;
                SetTimer(g_dock, kDockDragPollTimerId, kDockDragPollMs, nullptr);
                // 按下时已经捕获；重复 SetCapture 在本机会触发一次 WM_CAPTURECHANGED，
                // 让拖拽刚开始就被取消。
                if (GetCapture() != g_dock) SetCapture(g_dock);
                Render(g_dock, WindowKind::Dock);
            }
            return 0;
        }
        if (wParam == kAnimationTimerId) {
            if (GetTickCount64() - g_animationStartTick >= kAnimationDurationMs) {
                KillTimer(window, kAnimationTimerId);
                g_islandAnimating = false;
                g_expanded = g_animationTargetExpanded;
                UpdateWindowPosition(window, WindowKind::Island);
                Render(window, WindowKind::Island);
            } else {
                UpdateWindowPosition(window, WindowKind::Island);
                Render(window, WindowKind::Island);
            }
            return 0;
        }
        if (wParam == kHoverPollTimerId) {
            UpdateIslandFullscreenVisibility();
            if (g_islandHiddenForFullscreen) return 0;
            POINT cursor{};
            RECT bounds{};
            GetCursorPos(&cursor);
            GetWindowRect(window, &bounds);
            const bool inside = PtInRect(&bounds, cursor) != FALSE;
            if (!g_expanded && inside) {
                g_islandPointerInside = true;
                if (g_mediaPlaying && !g_islandPageChangedByUser) {
                    g_islandPage = IslandPage::Player;
                }
                KillTimer(window, kAutoCollapseTimerId);
                StartIslandMorph(true);
            } else if (g_expanded && inside) {
                g_islandPointerInside = true;
                KillTimer(window, kAutoCollapseTimerId);
            } else if (g_expanded && g_islandPointerInside) {
                g_islandPointerInside = false;
                SetTimer(window, kAutoCollapseTimerId, kAutoCollapseDelayMs, nullptr);
            }
            return 0;
        }
        if (wParam == kAutoCollapseTimerId) {
            KillTimer(window, kAutoCollapseTimerId);
            POINT cursor{};
            RECT bounds{};
            GetCursorPos(&cursor);
            GetWindowRect(window, &bounds);
            if (g_expanded && !PtInRect(&bounds, cursor)) {
                g_islandPageChangedByUser = false;
                g_islandPointerInside = false;
                StartIslandMorph(false);
            } else if (g_expanded) {
                g_islandPointerInside = true;
                TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, window, 0 };
                TrackMouseEvent(&tracking);
            }
            return 0;
        }
        // 走到这里的只应该是每秒的系统状态定时器；其它 id 一旦状态门控失效就收口，
        // 避免落入下面每秒一次的全量刷新。
        if (wParam != kTimerId) return 0;
        UpdateSystemStats();
        TaskbarTick();
        if (!g_mediaBusy && GetTickCount64() - g_lastMediaUpdate >= 1200) {
            g_mediaBusy = true;
            g_lastMediaUpdate = GetTickCount64();
            UpdateMediaAsync();
        }
        if (!g_weatherBusy && GetTickCount64() - g_lastWeatherUpdate >= 15 * 60 * 1000) {
            g_lastWeatherUpdate = GetTickCount64();
            FetchWeatherAsync();
        }
        if (!g_islandHiddenForFullscreen) Render(g_window, WindowKind::Island);
        // 顶部栏只显示到分钟、电池变化也很慢：状态串没变就不必每秒重绘整屏。
        // Dock 的内容与时间无关，只在交互/配置变化时由各自路径重绘。
        RefreshMenuBarStatus();
        return 0;
    case WM_LBUTTONDOWN: {
        if (window == g_dockPopup) {
            DockPopupHandleLButtonDown(UnscalePx(GET_X_LPARAM(lParam)),
                                       UnscalePx(GET_Y_LPARAM(lParam)));
            return 0;
        }
        if (window == g_dock) {
            CloseDockPopup();
            // 上一次拖拽若因捕获丢失而卡住，16ms 轮询可能还在跑：新按下时先停掉
            KillTimer(g_dock, kDockDragPollTimerId);
            const int x = UnscalePx(GET_X_LPARAM(lParam));
            const int y = UnscalePx(GET_Y_LPARAM(lParam));
            g_dockPressedIndex = y >= 20 && y <= kDockH - 3 ? DockEntryAtX(x) : -1;
            g_dockButtonHeld = true;
            g_dockPressPoint = POINT{ x, y };
            g_dockDragging = false;
            g_dockDragMoved = false;
            g_dockDragSource = -1;
            g_dockDragTarget = -1;
            if (g_dockPressedIndex >= 0) {
                SetTimer(g_dock, kDockLongPressTimerId, kDockLongPressDelayMs, nullptr);
                SetCapture(g_dock);
            }
            return 0;
        }
        break;
    }
    case WM_LBUTTONUP: {
        if (window == g_dockPopup) {
            DockPopupHandleLButtonUp(UnscalePx(GET_X_LPARAM(lParam)),
                                     UnscalePx(GET_Y_LPARAM(lParam)));
        } else if (window == g_menuBar) {
            const int item = MenuBarItemAtX(UnscalePx(GET_X_LPARAM(lParam)));
            if (item >= 0) ShowMenuBarPopup(item);
        } else if (window == g_window && g_expanded && !g_islandAnimating) {
            const int x = UnscalePx(GET_X_LPARAM(lParam));
            const int y = UnscalePx(GET_Y_LPARAM(lParam));
            if (y >= 38 && y <= 66 && x >= 12 && x <= 448) {
                const int tab = std::min(2, (x - 12) / 145);
                if (tab >= 0 && tab <= 2) {
                    g_islandPage = static_cast<IslandPage>(tab);
                    g_islandPageChangedByUser = true;
                    if (g_islandPage == IslandPage::Clipboard) UpdateClipboardText();
                    Render(window, WindowKind::Island);
                }
            } else if (y >= 86 && y <= 151 && x >= 342 && x <= 448) {
                const int command = x < 378 ? 0 : (x < 414 ? 1 : 2);
                SendMediaCommandAsync(command);
            } else if (g_islandPage == IslandPage::Clipboard && y >= 230 && x >= 326) {
                CopyClipboardText();
            } else if (g_islandPage == IslandPage::Devices && y >= 168 && y <= 262) {
                // 设备行没有可展开的详情：点一下交给系统的「蓝牙和设备」页
                ShellExecuteW(window, L"open", L"ms-settings:bluetooth", nullptr, nullptr,
                              SW_SHOWNORMAL);
            }
        } else if (window == g_dock) {
            g_dockButtonHeld = false;
            KillTimer(g_dock, kDockLongPressTimerId);
            const int x = UnscalePx(GET_X_LPARAM(lParam));
            const int y = UnscalePx(GET_Y_LPARAM(lParam));
            // 只有"按下和松开几乎在同一位置"才算点击：按下某个图标后拖到右侧固定项
            // 再松手（未触发长按拖动）不该打开 Stack / 下载 / 回收站。
            const bool pressedHere = std::abs(x - g_dockPressPoint.x) <= 6 &&
                                     std::abs(y - g_dockPressPoint.y) <= 6;
            if (g_dockDragging) {
                // 用松开时的真实位置刷新一次拖拽状态，避免最后一段移动还没被
                // WM_MOUSEMOVE / 轮询记录就松手，导致"移动过"被漏记
                UpdateDockDragPosition(x, y);
                FinishDockDrag(x);
            } else if (g_dockPressedIndex >= 0 && pressedHere &&
                       DockEntryAtX(x) == g_dockPressedIndex && y >= 20 && y <= kDockH - 3) {
                ActivateDockEntry(window, g_dockPressedIndex);
            } else if (g_dockPressedIndex < 0 && pressedHere &&
                       y >= 20 && y <= kDockH - 3) {
                ActivateDockSpecial(window, DockSpecialAtX(x));
            }
            ResetDockDragState();
            Render(g_dock, WindowKind::Dock);
            // 刚合并出的文件夹：直接打开弹层并进入标题改名状态，不另弹对话框
            if (g_pendingFolderRename >= 0 &&
                g_pendingFolderRename < static_cast<int>(g_dockItems.size())) {
                const int index = g_pendingFolderRename;
                g_pendingFolderRename = -1;
                OpenDockFolderPopup(index, static_cast<int>(DockItemCenter(index)));
                BeginInlineTitleEdit();
            }
        }
        return 0;
    }
    case WM_RBUTTONUP:
        if (window == g_dockPopup) {
            CloseDockPopup();
            return 0;
        }
        if (window == g_dock) {
            CloseDockPopup();
            g_dockHoverX = UnscalePx(GET_X_LPARAM(lParam));
            Render(g_dock, WindowKind::Dock);
        }
        ShowContextMenu(window);
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLIPBOARDUPDATE:
        UpdateClipboardText();
        if (g_expanded && g_islandPage == IslandPage::Clipboard) {
            Render(g_window, WindowKind::Island);
        }
        return 0;
    case WM_APP_EXIT:
        g_shuttingDown = true;
        CloseAllWindows();
        return 0;
    case kShowControlCenter:
        ShowControlCenter(g_window, ControlCenterTab::Dock);
        return 0;
    case WM_APP_WEATHER: {
        std::unique_ptr<std::wstring> update(reinterpret_cast<std::wstring*>(lParam));
        {
            std::lock_guard<std::mutex> lock(g_weatherMutex);
            g_weatherText = std::move(*update);
        }
        g_weatherBusy = false;
        g_lastWeatherUpdate = GetTickCount64();
        if (g_expanded) Render(g_window, WindowKind::Island);
        return 0;
    }
    case WM_APP_UPDATE: {
        std::unique_ptr<mi::UpdateCheck> check(
            reinterpret_cast<mi::UpdateCheck*>(lParam));
        // 自动检查的结果同步给控制中心：关于页开着时直接显示状态
        ControlCenterOnUpdateChecked(check->ok, check->newer, check->latest,
                                     check->url, check->setupUrl,
                                     check->setupFallbackUrl);
        if (check->ok && check->newer && check->latest != g_updateNotifiedVersion) {
            const std::wstring latest = check->latest;
            const std::wstring url = check->url;
            const std::wstring setup = check->setupUrl;
            const std::wstring fallback = check->setupFallbackUrl;
            const bool shown = ShowUpdateDialog(
                g_window, latest, check->notes, url,
                [latest, setup, fallback, url]() {
                    ControlCenterDownloadUpdate(latest, setup, fallback, url);
                });
            // 弹窗建不出来（例如桌面会话异常）时退回托盘通知
            if (!shown) {
                TrayShowNotification(
                    L"WinIsland 有新版本",
                    L"v" + latest + L" 已发布，点击此通知查看更新方式。");
            }
            g_updateNotifiedVersion = latest;
            SaveSettings();
        }
        return 0;
    }
    case WM_APP_MEDIA: {
        std::unique_ptr<MediaSnapshot> snapshot(reinterpret_cast<MediaSnapshot*>(lParam));
        const bool trackChanged = snapshot->trackChanged;
        g_trackTitle = std::move(snapshot->title);
        g_trackArtist = std::move(snapshot->artist);
        g_trackAlbum = std::move(snapshot->album);
        g_mediaPlaying = snapshot->playing;
        if (trackChanged) {
            ReleaseAlbumArt();
            g_albumArt = BitmapFromBytes(snapshot->artwork);
        }
        if (g_mediaPlaying && !g_mediaWasPlaying && !g_islandPageChangedByUser &&
            !g_islandHiddenForFullscreen) {
            g_islandPage = IslandPage::Player;
            if (!g_expanded) {
                StartIslandMorph(true);
                SetTimer(g_window, kAutoCollapseTimerId, 3500, nullptr);
            }
        }
        g_mediaWasPlaying = g_mediaPlaying;
        if (g_expanded) Render(g_window, WindowKind::Island);
        return 0;
    }
    case WM_APP_DEVICES: {
        std::unique_ptr<mi::DeviceSnapshot> snapshot(
            reinterpret_cast<mi::DeviceSnapshot*>(lParam));
        g_deviceMouse = std::move(snapshot->mouse);
        g_deviceKeyboard = std::move(snapshot->keyboard);
        g_deviceHeadset = std::move(snapshot->headset);
        if (g_expanded && g_islandPage == IslandPage::Devices) {
            Render(g_window, WindowKind::Island);
        }
        ControlCenterOnDeviceSnapshot();
        return 0;
    }
    case WM_DISPLAYCHANGE:
        UpdateWindowPosition(g_menuBar, WindowKind::MenuBar);
        UpdateWindowPosition(g_dock, WindowKind::Dock);
        UpdateWindowPosition(g_window, WindowKind::Island);
        Render(g_menuBar, WindowKind::MenuBar);
        Render(g_dock, WindowKind::Dock);
        Render(g_window, WindowKind::Island);
        if (g_dockPopup) {
            ShowDockPopupWindow();
        }
        ControlCenterOnUiScaleChanged();
        RefreshHelpWindowForScale();
        return 0;
    case WM_DPICHANGED: {
        // 按新显示器 DPI 重算缩放并重排重绘：PMv2 下系统不会替我们拉伸窗口
        const UINT dpi = HIWORD(wParam);
        RecomputeUiScale(dpi, MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST));
        UpdateWindowPosition(g_menuBar, WindowKind::MenuBar);
        UpdateWindowPosition(g_dock, WindowKind::Dock);
        UpdateWindowPosition(g_window, WindowKind::Island);
        Render(g_menuBar, WindowKind::MenuBar);
        Render(g_dock, WindowKind::Dock);
        Render(g_window, WindowKind::Island);
        if (g_dockPopup) ShowDockPopupWindow();
        ControlCenterOnUiScaleChanged();
        RefreshHelpWindowForScale();
        return 0;
    }
    case WM_CLOSE:
        g_shuttingDown = true;
        CloseAllWindows();
        return 0;
    case WM_CAPTURECHANGED:
        if (window == g_dockPopup) {
            // 拖拽已改由光标轮询驱动，不再依赖鼠标捕获，这里不再做拖拽收尾，
            // 否则会和轮询重复提交同一次拖动。
            return 0;
        }
        if (window == g_dock) {
            // 左键已松开时的捕获变化（正常松手后的自动释放）只做清理；
            // 按住期间不要因为捕获变化取消拖拽——本机重复 SetCapture 会误触发这里。
            if (!g_dockButtonHeld) {
                const bool wasDragging = g_dockDragging;
                ResetDockDragState();
                if (wasDragging) Render(g_dock, WindowKind::Dock);
            }
        }
        return 0;
    case WM_DESTROY:
        KillTimer(window, kTimerId);
        KillTimer(window, kAutoCollapseTimerId);
        KillTimer(window, kHoverPollTimerId);
        KillTimer(window, kAnimationTimerId);
        KillTimer(window, kDockLongPressTimerId);
        KillTimer(window, kDockDragPollTimerId);
        if (window == g_window) {
            g_shuttingDown = true;
            RemoveClipboardFormatListener(window);
            ReleaseAlbumArt();
            g_window = nullptr;
        }
        if (window == g_menuBar) g_menuBar = nullptr;
        if (window == g_dock) g_dock = nullptr;
        if (window == g_dockPopup) DockPopupOnDestroy();
        if (!g_window && !g_menuBar && !g_dock) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool IsProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = sizeof(elevation);
    const bool elevated =
        GetTokenInformation(token, TokenElevation, &elevation, size, &size) &&
        elevation.TokenIsElevated != 0;
    CloseHandle(token);
    return elevated;
}

// 以资源管理器（普通权限）的令牌重新启动自己。
// 提权进程启动 explorer.exe 会报 0xc0000142，Electron/企业微信等也常在提权下崩溃。
bool RelaunchSelfUnelevated(const std::wstring& executable) {
    const HWND shell = GetShellWindow();
    if (!shell) return false;
    DWORD shellPid = 0;
    GetWindowThreadProcessId(shell, &shellPid);
    if (!shellPid) return false;
    HANDLE shellProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, shellPid);
    if (!shellProcess) return false;
    HANDLE shellToken = nullptr;
    if (!OpenProcessToken(shellProcess, TOKEN_DUPLICATE | TOKEN_QUERY, &shellToken)) {
        CloseHandle(shellProcess);
        return false;
    }
    HANDLE primaryToken = nullptr;
    const bool duplicated = DuplicateTokenEx(
        shellToken, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary,
        &primaryToken) != FALSE;
    CloseHandle(shellToken);
    CloseHandle(shellProcess);
    if (!duplicated) return false;

    std::wstring directory = executable;
    const size_t separator = directory.find_last_of(L"\\/");
    if (separator != std::wstring::npos) directory.resize(separator);

    STARTUPINFOW startup{ sizeof(startup) };
    PROCESS_INFORMATION process{};
    const BOOL started = CreateProcessWithTokenW(
        primaryToken, LOGON_WITH_PROFILE, executable.c_str(), nullptr, 0, nullptr,
        directory.empty() ? nullptr : directory.c_str(), &startup, &process);
    const DWORD error = started ? 0 : GetLastError();
    CloseHandle(primaryToken);
    if (started) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    SetLastError(error);
    return started != FALSE;
}

// 诊断：工作目录、令牌完整性/沙箱/受限令牌、父进程名
void LogProcessDiagnostics() {
    wchar_t cwd[MAX_PATH]{};
    const DWORD cwdLength = GetCurrentDirectoryW(MAX_PATH, cwd);
    DWORD integrity = 0xFFFFFFFF;
    bool appContainer = false;
    bool restricted = false;
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        BYTE buffer[256]{};
        DWORD size = 0;
        if (GetTokenInformation(token, TokenIntegrityLevel, buffer, sizeof(buffer), &size) &&
            size >= sizeof(TOKEN_MANDATORY_LABEL)) {
            auto* label = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer);
            if (label->Label.Sid) {
                const UCHAR count = *GetSidSubAuthorityCount(label->Label.Sid);
                if (count > 0) integrity = *GetSidSubAuthority(label->Label.Sid, count - 1);
            }
        }
        DWORD value = 0;
        if (GetTokenInformation(token, TokenIsAppContainer, &value, sizeof(value), &size)) {
            appContainer = value != 0;
        }
        if (GetTokenInformation(token, TokenIsRestricted, &value, sizeof(value), &size)) {
            restricted = value != 0;
        }
        CloseHandle(token);
    }

    std::wstring parentName;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        DWORD parentPid = 0;
        if (Process32FirstW(snapshot, &entry)) {
            do {
                if (entry.th32ProcessID == GetCurrentProcessId()) {
                    parentPid = entry.th32ParentProcessID;
                    break;
                }
            } while (Process32NextW(snapshot, &entry));
        }
        if (parentPid) {
            entry.dwSize = sizeof(entry);
            if (Process32FirstW(snapshot, &entry)) {
                do {
                    if (entry.th32ProcessID == parentPid) {
                        parentName = entry.szExeFile;
                        break;
                    }
                } while (Process32NextW(snapshot, &entry));
            }
        }
        CloseHandle(snapshot);
    }

    LogLaunch(L"startup: cwd=[%ls] integrity=0x%08lX appContainer=%d restricted=%d parent=[%ls]",
              cwdLength ? cwd : L"<invalid>", integrity, appContainer ? 1 : 0,
              restricted ? 1 : 0, parentName.c_str());
}

// ---------------------------------------------------------------- app_settings.h
int CurrentUiScalePercent() {
    return static_cast<int>(std::lround(g_uiScale * 100.0f));
}

int ConfiguredUiScalePercent() { return g_uiScaleConfigured; }

int CurrentGlassLevel() { return g_glassLevel; }

void SetGlassLevel(int level) {
    g_glassLevel = std::clamp(level, 0, 2);
    SaveSettings();
    ApplySettings();
    ControlCenterOnDockChanged();  // 让控制中心的色卡 / 预览立即跟上
}

bool MenuBarDarkText() { return g_menuBarDark; }

void SetMenuBarDarkText(bool dark) {
    g_menuBarDark = dark;
    SaveSettings();
    ApplySettings();
    ControlCenterOnDockChanged();
}

int CurrentFisheyeLevel() { return g_fisheyeLevel; }

void SetFisheyeLevel(int level) {
    g_fisheyeLevel = std::clamp(level, 0, 2);
    SaveSettings();
    ApplySettings();
    ControlCenterOnDockChanged();
}

int CurrentTaskbarEffect() { return g_taskbarEffect; }

void SetTaskbarEffect(int effect) {
    effect = std::clamp(effect, 0, 3);
    if (effect == g_taskbarEffect) return;
    g_taskbarEffect = effect;
    SaveSettings();
    TaskbarApplyEffect(effect);
}

bool TaskbarAutoHideEnabled() { return g_taskbarAutoHide; }

void SetTaskbarAutoHideEnabled(bool enabled) {
    if (enabled == g_taskbarAutoHide) return;
    g_taskbarAutoHide = enabled;
    SaveSettings();
    TaskbarSetAutoHide(enabled);
}

// 运行期切换缩放：所有窗口与字体都按 g_uiScale 重建，不重启。
void ApplyUiScaleLive(int percent, HWND anchorWindow) {
    if (percent != 0) percent = std::clamp(percent, 100, 200);
    CloseDockPopup();
    ResetDockDragState();
    if (g_window) {
        KillTimer(g_window, kAnimationTimerId);
        g_islandAnimating = false;
        g_animationTargetExpanded = g_expanded;
    }
    g_uiScaleConfigured = percent;
    g_uiScaleMode = percent ? 1 : 0;
    g_uiScaleOverride = percent ? static_cast<REAL>(percent) / 100.0f : 0.0f;
    const UINT dpi = anchorWindow ? GetDpiForWindow(anchorWindow) : g_uiDpi;
    const HMONITOR monitor = MonitorFromWindow(
        anchorWindow ? anchorWindow : g_window, MONITOR_DEFAULTTONEAREST);
    RecomputeUiScale(dpi, monitor);
    SaveSettings();

    // 同一轮里连续重排重绘三次：布局 / 缓存 / 顶部栏状态都依赖新缩放，
    // 第一次可能仍带着上一帧的窗口尺寸，后两次保证稳定。
    for (int pass = 0; pass < 3; ++pass) {
        UpdateWindowPosition(g_menuBar, WindowKind::MenuBar);
        UpdateWindowPosition(g_dock, WindowKind::Dock);
        UpdateWindowPosition(g_window, WindowKind::Island);
        Render(g_menuBar, WindowKind::MenuBar);
        Render(g_dock, WindowKind::Dock);
        Render(g_window, WindowKind::Island);
    }
    RefreshMenuBarStatus();
    RefreshHelpWindowForScale();
    ControlCenterOnUiScaleChanged();
}

void SetWeatherPreference(const std::wstring& city, bool autoLocation) {
    g_weatherCity = city;
    g_weatherAutoLocation = autoLocation;
    SaveSettings();
    {
        std::lock_guard<std::mutex> lock(g_weatherMutex);
        g_weatherText = city.empty() ? (autoLocation ? L"正在自动定位天气…" : L"天气城市待配置")
                                     : city + L"  正在获取天气…";
    }
    FetchWeatherAsync();
    if (g_expanded) Render(g_window, WindowKind::Island);
    ControlCenterOnDockChanged();
}

bool WeatherAutoLocation() { return g_weatherAutoLocation; }
std::wstring WeatherCity() { return g_weatherCity; }

bool DockVisible() { return g_dock && IsWindowVisible(g_dock); }

void SetDockVisible(bool visible) {
    if (!g_dock) return;
    if (visible) {
        UpdateWindowPosition(g_dock, WindowKind::Dock);
        Render(g_dock, WindowKind::Dock);
    } else {
        CloseDockPopup();
        ShowWindow(g_dock, SW_HIDE);
    }
    SaveSettings();
    ControlCenterOnDockChanged();
}

void CollapseIslandForDialog() {
    CloseDockPopup();
    if (!g_window) return;
    KillTimer(g_window, kAutoCollapseTimerId);
    g_islandPointerInside = false;
    if (g_expanded) StartIslandMorph(false);
}

void RequestAppExit() {
    if (g_window) PostMessageW(g_window, WM_APP_EXIT, 0, 0);
    else PostQuitMessage(0);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    // 快捷方式启动助手模式：不建窗口、不抢单实例，只在后台完成 shell 启动后退出
    {
        int helperArgc = 0;
        wchar_t** helperArgs = CommandLineToArgvW(GetCommandLineW(), &helperArgc);
        if (helperArgs) {
            if (helperArgc >= 3 && _wcsicmp(helperArgs[1], L"--launch") == 0) {
                const std::wstring target = helperArgs[2];
                LocalFree(helperArgs);
                return LaunchHelperMain(target);
            }
            LocalFree(helperArgs);
        }
    }

    // 诊断：提权/作业对象状态。提权运行会让 explorer.exe（0xc0000142）、
    // Electron 应用、企业微信等子进程异常，检测到提权时改用普通令牌重启。
    BOOL inJob = FALSE;
    IsProcessInJob(GetCurrentProcess(), nullptr, &inJob);
    LogLaunch(L"startup: elevated=%d inJob=%d",
              IsProcessElevated() ? 1 : 0, inJob ? 1 : 0);
    if (inJob) {
        JOBOBJECT_BASIC_UI_RESTRICTIONS restrictions{};
        if (QueryInformationJobObject(nullptr, JobObjectBasicUIRestrictions,
                                      &restrictions, sizeof(restrictions), nullptr)) {
            LogLaunch(L"startup: job uiRestrictions=0x%08lX",
                      restrictions.UIRestrictionsClass);
        }
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        if (QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation,
                                      &limits, sizeof(limits), nullptr)) {
            LogLaunch(L"startup: job limits=0x%08lX active=%lu procMem=%llu jobMem=%llu",
                      limits.BasicLimitInformation.LimitFlags,
                      limits.BasicLimitInformation.ActiveProcessLimit,
                      static_cast<unsigned long long>(limits.ProcessMemoryLimit),
                      static_cast<unsigned long long>(limits.JobMemoryLimit));
        }
    }
    LogProcessDiagnostics();
    if (IsProcessElevated()) {
        wchar_t exePath[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            LogLaunch(L"startup: relaunching with shell token");
            if (RelaunchSelfUnelevated(std::wstring(exePath, length))) return 0;
            LogLaunch(L"startup: relaunch failed err=%lu", GetLastError());
        }
    }

    // 单实例：两份程序会同时写 dock.ini 并各自叠一套顶部栏/Dock
    // MACISLAND_NO_SINGLETON 仅用于调试/自动化测试时并行运行第二份
    wchar_t noSingleton[8]{};
    const bool skipSingleton =
        GetEnvironmentVariableW(L"MACISLAND_NO_SINGLETON", noSingleton, 8) > 0;
    HANDLE singleInstance = skipSingleton ? nullptr :
        CreateMutexW(nullptr, FALSE, L"Local\\WinIsland.SingleInstance");
    if (singleInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(singleInstance);
        // 已有实例：把「打开控制中心」转发给它，而不是弹一个「已经在运行」的框。
        // 首份实例可能还在创建窗口，最多等 2 秒。
        for (int attempt = 0; attempt < 10; ++attempt) {
            if (HWND existing = FindWindowW(L"WinIslandNativeWindow", L"WinIsland Island")) {
                DWORD_PTR result = 0;
                if (SendMessageTimeoutW(existing, kShowControlCenter, 0, 0,
                                        SMTO_ABORTIFHUNG, 1500, &result)) {
                    return 0;
                }
                break;
            }
            Sleep(200);
        }
        MessageBoxW(nullptr, L"WinIsland 已经在运行。", L"WinIsland",
                    MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    int argumentCount = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const UINT systemDpi = GetDpiForSystem();
    g_uiDpi = systemDpi ? systemDpi : 96;
    LoadSettings();  // 先读配置：缩放档位来自 g_uiScaleConfigured
    // 缩放优先级：调试环境变量 > settings.ini 固定档位 > 按分辨率自动
    g_uiScaleMode = 0;
    g_uiScaleOverride = 0.0f;
    wchar_t scaleOverride[32]{};
    if (GetEnvironmentVariableW(L"MACISLAND_UI_SCALE", scaleOverride, 32) > 0) {
        const double value = _wtof(scaleOverride);
        if (value >= 0.5 && value <= 4.0) {
            g_uiScaleMode = 2;
            g_uiScaleOverride = static_cast<REAL>(value);
        }
    }
    if (g_uiScaleMode == 0 && g_uiScaleConfigured >= 100 && g_uiScaleConfigured <= 200) {
        g_uiScaleMode = 1;
        g_uiScaleOverride = static_cast<REAL>(g_uiScaleConfigured) / 100.0f;
    }
    RecomputeUiScale(g_uiDpi);
    LoadDockItems();

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 3;
    GdiplusStartupInput gdiplusInput{};
    if (GdiplusStartup(&g_gdiplusToken, &gdiplusInput, nullptr) != Ok) {
        CoUninitialize();
        if (singleInstance) CloseHandle(singleInstance);
        return 1;
    }
    LoadDockIcons();

    const wchar_t* className = L"WinIslandNativeWindow";
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.lpszClassName = className;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&windowClass);

    const DWORD windowStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_menuBar = CreateWindowExW(windowStyle, className, L"WinIsland Menu Bar",
        WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), kMenuBarH, nullptr, nullptr, instance,
        reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::MenuBar)));
    g_dock = CreateWindowExW(windowStyle, className, L"WinIsland Dock", WS_POPUP,
        0, 0, DockWidth(), kDockH, nullptr, nullptr, instance,
        reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::Dock)));
    g_window = CreateWindowExW(windowStyle, className, L"WinIsland Island", WS_POPUP,
        0, 0, kCollapsedW, kCollapsedH, nullptr, nullptr, instance,
        reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::Island)));
    if (!g_window || !g_menuBar || !g_dock) {
        CloseAllWindows();
        ClearTextCache();
        g_layeredSurface.Release();
        GdiplusShutdown(g_gdiplusToken);
        if (singleInstance) CloseHandle(singleInstance);
        return 2;
    }

    UpdateWindowPosition(g_menuBar, WindowKind::MenuBar);
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    UpdateWindowPosition(g_window, WindowKind::Island);
    TaskbarStart(g_taskbarEffect, g_taskbarAutoHide);
    UpdateClipboardText();
    FetchWeatherAsync();
    g_mediaBusy = true;
    g_lastMediaUpdate = GetTickCount64();
    UpdateMediaAsync();
    g_devicesBusy = true;
    mi::StartDeviceWatcher(g_window, WM_APP_DEVICES, g_devicesBusy, g_shuttingDown);
    Render(g_menuBar, WindowKind::MenuBar);
    Render(g_dock, WindowKind::Dock);
    Render(g_window, WindowKind::Island);

    // Dock 的显隐是持久设置：上次在控制中心隐藏后，启动时保持隐藏
    if (!cfg::LoadSettings().dockVisible) ShowWindow(g_dock, SW_HIDE);

    InitTrayIcon(instance);
    CheckForUpdatesAsync();

    if (arguments && HelpRequested(argumentCount, arguments)) {
        ShowHelpWindow(g_menuBar);
    }
    if (arguments && ControlCenterRequested(argumentCount, arguments)) {
        ShowControlCenter(g_menuBar, ControlCenterTab::Dock);
    }
    if (arguments) LocalFree(arguments);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    TaskbarShutdown();
    CloseUpdateDialog();
    CloseControlCenter();
    CloseHelpWindow();
    ShutdownTrayIcon();
    ReleaseDockIcons();
    ClearTextCache();
    g_layeredSurface.Release();
    GdiplusShutdown(g_gdiplusToken);
    CoUninitialize();
    if (singleInstance) CloseHandle(singleInstance);
    return static_cast<int>(message.wParam);
}
