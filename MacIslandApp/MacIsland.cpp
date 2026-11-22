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
#include <string>
#include <vector>
#include <cwchar>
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

using namespace Gdiplus;

namespace {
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
constexpr UINT_PTR kDockPopupPollTimerId = 7;
constexpr UINT kDockPopupPollMs = 60;
constexpr int kDockPopupFolderWidth = 316;
constexpr int kDockPopupStackWidth = 550;
constexpr int kDockPopupArrowHeight = 18;
constexpr UINT kAnimationFrameMs = 16;
constexpr ULONGLONG kAnimationDurationMs = 260;
constexpr int kCollapsedW = 232;
constexpr int kCollapsedH = 34;  // 与顶部栏 kMenuBarH 等高，收起时读作"刘海"
constexpr int kExpandedW = 460;
constexpr int kExpandedH = 290;
constexpr int kMenuBarH = 34;
constexpr int kDefaultDockW = 530;
constexpr int kDockH = 102;
constexpr int kDockIconSize = 44;
constexpr int kDockIconCacheSize = 72;
constexpr int kDockBackgroundY = 30;
constexpr int kDockBackgroundH = 58;
constexpr int kDockBaseY =
    kDockBackgroundY + (kDockBackgroundH + kDockIconSize) / 2;
constexpr UINT kMenuExit = 1001;
constexpr UINT kGlassClear = 1101;
constexpr UINT kGlassMedium = 1102;
constexpr UINT kGlassTinted = 1103;
constexpr UINT kFishEyeOff = 1201;
constexpr UINT kFishEyeSoft = 1202;
constexpr UINT kFishEyeStrong = 1203;
constexpr UINT kAddDockApp = 1301;
constexpr UINT kRemoveDockApp = 1302;
constexpr UINT WM_APP_EXIT = WM_APP + 1;
constexpr UINT WM_APP_WEATHER = WM_APP + 2;
constexpr UINT WM_APP_MEDIA = WM_APP + 3;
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
constexpr UINT kDockDissolveFolder = 1502;
constexpr UINT kDockEmptyRecycleBin = 1503;
constexpr UINT kDockOpenRecycleBin = 1504;
constexpr UINT kDockRenameFolder = 1506;
constexpr int kDockEntrySpacing = 64;
constexpr int kDockFolderDropRadius = 22;
constexpr int kDockSpecialSpacing = 58;
constexpr int kDockSpecialCount = 3;
constexpr int kDockSpecialWidth = 194;

// 三块组件（顶部栏 / 灵动岛 / Dock）共用同一套视觉规范：
// 字号、圆角、颜色只在这里定义一次，避免再出现"一个组件一个样"。
namespace ui {
constexpr REAL TextTitle = 15.0f;
constexpr REAL TextBody = 12.5f;
constexpr REAL TextSmall = 11.0f;
constexpr REAL TextTiny = 10.0f;
constexpr REAL RadiusCard = 14.0f;
constexpr REAL RadiusChip = 10.0f;

inline Color TextPrimary() { return Color(248, 250, 252, 255); }
inline Color TextSecondary() { return Color(204, 232, 238, 246); }
inline Color TextTertiary() { return Color(142, 198, 206, 218); }
inline Color Accent() { return Color(220, 137, 170, 255); }
inline Color Glass(BYTE alpha) { return Color(alpha, 72, 83, 101); }
}  // namespace ui

// ---- DPI 缩放：布局一律用逻辑像素（96dpi 基准），只在窗口尺寸和画布上换算成物理像素 ----
UINT g_uiDpi = 96;
REAL g_uiScale = 1.0f;

inline int ScalePx(int value) { return static_cast<int>(std::lround(value * g_uiScale)); }
inline REAL ScaleF(REAL value) { return value * g_uiScale; }
inline int UnscalePx(int value) {
    return static_cast<int>(std::lround(value / g_uiScale));
}

enum class WindowKind : LONG_PTR { Island = 1, MenuBar = 2, Dock = 3, DockPopup = 4 };
enum class IslandPage { Player, Clipboard, TempFiles };
enum class DockEntryType { Application, Folder };
enum class DockSpecial { None = -1, Stack = 0, Downloads = 1, RecycleBin = 2 };
enum class DockPopupType { None, Folder, Stack };

struct DockItem {
    std::wstring name;
    std::wstring command;
    std::wstring iconFile;
    Color color;
    wchar_t glyph;
    DockEntryType type = DockEntryType::Application;
    std::vector<DockItem> children;
};

struct DockPopupEntry {
    std::wstring name;
    std::wstring path;
    Bitmap* icon = nullptr;
    bool isFolder = false;
    bool isDirectory = false;
    std::vector<DockItem> children;
};

struct MediaSnapshot {
    std::wstring title;
    std::wstring artist;
    std::wstring album;
    std::wstring source;
    std::vector<uint8_t> artwork;
    bool trackChanged = false;
    bool playing = false;
};

HWND g_window = nullptr;
HWND g_menuBar = nullptr;
HWND g_dock = nullptr;
HWND g_dockPopup = nullptr;
ULONG_PTR g_gdiplusToken = 0;
bool g_expanded = false;
bool g_islandTemporarilyTopmost = false;
HWND g_islandPreviousZOrder = nullptr;
bool g_islandPointerInside = false;
bool g_islandAnimating = false;
bool g_animationTargetExpanded = false;
REAL g_animationFromProgress = 0.0f;
REAL g_animationToProgress = 0.0f;
ULONGLONG g_animationStartTick = 0;
int g_menuBarHoverItem = -1;
IslandPage g_islandPage = IslandPage::Player;
bool g_islandPageChangedByUser = false;
bool g_mediaWasPlaying = false;
int g_glassLevel = 0;
int g_fisheyeLevel = 2;
int g_dockHoverX = -1;
int g_dockPressedIndex = -1;
int g_dockDragSource = -1;
int g_dockDragTarget = -1;
POINT g_dockPressPoint{};
int g_dockDragX = -1;
int g_dockDragY = -1;
bool g_dockDragging = false;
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
bool g_hasWifiAdapter = false;
std::vector<DockItem> g_dockItems;
std::vector<Bitmap*> g_dockIcons;
Bitmap* g_downloadsIcon = nullptr;
Bitmap* g_recycleBinIcon = nullptr;
std::wstring g_downloadsPath;
DockPopupType g_dockPopupType = DockPopupType::None;
std::wstring g_dockPopupTitle;
std::vector<DockPopupEntry> g_dockPopupEntries;
std::vector<DockItem> g_dockPopupFolderContents;
std::vector<std::pair<std::wstring, std::vector<DockItem>>> g_dockPopupFolderTrail;
std::vector<RECT> g_dockPopupEntryRects;
RECT g_dockPopupFooterRect{};
RECT g_dockPopupMoreRect{};
int g_dockPopupWidth = 0;
int g_dockPopupHeight = 0;
int g_dockPopupAnchorX = 0;
int g_dockPopupArrowX = 0;
int g_dockPopupPage = 0;
int g_dockPopupHoverIndex = -1;
bool g_dockPopupOpenDownloadsHover = false;
int g_dockPopupFolderIndex = -1;  // 弹层当前展示的是 Dock 上第几个文件夹（用于点标题重命名）
Bitmap* g_albumArt = nullptr;
std::vector<std::wstring> g_tempFiles;
std::wstring g_clipboardText;
std::wstring g_trackTitle;
std::wstring g_trackArtist;
std::wstring g_trackAlbum;
bool g_mediaPlaying = false;
std::atomic<bool> g_mediaBusy = false;
ULONGLONG g_lastMediaUpdate = 0;
ULONGLONG g_lastTempUpdate = 0;
std::mutex g_weatherMutex;
std::wstring g_weatherText = L"天气城市待配置";
std::wstring g_weatherCity;
bool g_weatherAutoLocation = true;
ULONGLONG g_lastWeatherUpdate = 0;
std::atomic<bool> g_weatherBusy = false;
std::atomic<bool> g_shuttingDown = false;

void Render(HWND window, WindowKind kind);
void RenderDockPopup(HWND window);
void CloseDockPopup();
void OpenDockFolderPopup(int folderIndex, int anchorX);
void OpenDockStackPopup();
void AddRoundRect(GraphicsPath& path, REAL x, REAL y, REAL width, REAL height, REAL radius);
void DrawText(Graphics& graphics, const std::wstring& text, REAL x, REAL y, REAL width,
              REAL height, REAL size, Color color, StringAlignment alignment,
              bool bold = false, bool wrap = false);
void StartIslandMorph(bool expand);
void UpdateWindowPosition(HWND window, WindowKind kind);
std::wstring PromptFolderName(HWND owner, const std::wstring& current);

std::wstring SettingsFile() {
    wchar_t executable[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L"";
    std::wstring path(executable, length);
    const size_t separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos) return L"";
    path.resize(separator + 1);
    path += L"settings.ini";
    return path;
}

void SaveSettings();

void LoadSettings() {
    const std::wstring path = SettingsFile();
    if (path.empty()) return;
    const bool hadSettings = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    g_glassLevel = std::clamp<int>(GetPrivateProfileIntW(L"Appearance", L"Glass", 0, path.c_str()), 0, 2);
    g_fisheyeLevel = std::clamp<int>(GetPrivateProfileIntW(L"Dock", L"Fisheye", 2, path.c_str()), 0, 2);
    wchar_t city[128]{};
    GetPrivateProfileStringW(L"Weather", L"City", L"", city,
                             static_cast<DWORD>(std::size(city)), path.c_str());
    g_weatherCity = city;
    g_weatherAutoLocation = GetPrivateProfileIntW(L"Weather", L"AutoLocation", 1,
                                                     path.c_str()) != 0;
    if (!g_weatherCity.empty()) g_weatherText = g_weatherCity + L"  正在获取天气…";
    else if (g_weatherAutoLocation) g_weatherText = L"正在自动定位天气…";
    if (!hadSettings) SaveSettings();
}

void SaveSettings() {
    const std::wstring path = SettingsFile();
    if (path.empty()) return;
    wchar_t value[8]{};
    swprintf_s(value, L"%d", g_glassLevel);
    WritePrivateProfileStringW(L"Appearance", L"Glass", value, path.c_str());
    swprintf_s(value, L"%d", g_fisheyeLevel);
    WritePrivateProfileStringW(L"Dock", L"Fisheye", value, path.c_str());
    WritePrivateProfileStringW(L"Weather", L"City", g_weatherCity.c_str(), path.c_str());
    swprintf_s(value, L"%d", g_weatherAutoLocation ? 1 : 0);
    WritePrivateProfileStringW(L"Weather", L"AutoLocation", value, path.c_str());
}

std::wstring FindPackagedIcon(const wchar_t* filename) {
    const wchar_t* packagePrefix = nullptr;
    const wchar_t* packageAsset = nullptr;
    if (wcscmp(filename, L"mspaint.exe") == 0) {
        packagePrefix = L"Microsoft.Paint_";
        packageAsset = L"Assets\\PaintAppList.targetsize-256.png";
    } else if (wcscmp(filename, L"calc.exe") == 0) {
        packagePrefix = L"Microsoft.WindowsCalculator_";
        packageAsset = L"Assets\\CalculatorAppList.targetsize-256.png";
    } else if (wcscmp(filename, L"wt.exe") == 0) {
        packagePrefix = L"Microsoft.WindowsTerminal_";
        packageAsset = L"Images\\Square44x44Logo.targetsize-256.png";
    }
    if (!packagePrefix || !packageAsset) return L"";

    constexpr wchar_t packagesKey[] =
        L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages";
    HKEY packages = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, packagesKey, 0, KEY_READ, &packages) != ERROR_SUCCESS) {
        return L"";
    }

    std::wstring result;
    for (DWORD index = 0; ; ++index) {
        wchar_t packageName[256]{};
        DWORD packageNameLength = static_cast<DWORD>(std::size(packageName));
        const LSTATUS enumerated = RegEnumKeyExW(
            packages, index, packageName, &packageNameLength,
            nullptr, nullptr, nullptr, nullptr);
        if (enumerated == ERROR_NO_MORE_ITEMS) break;
        if (enumerated != ERROR_SUCCESS) continue;
        if (wcsncmp(packageName, packagePrefix, wcslen(packagePrefix)) != 0) continue;

        HKEY package = nullptr;
        if (RegOpenKeyExW(packages, packageName, 0, KEY_READ, &package) != ERROR_SUCCESS) {
            continue;
        }
        wchar_t packageRoot[32768]{};
        DWORD packageRootBytes = static_cast<DWORD>(sizeof(packageRoot));
        DWORD type = 0;
        if (RegQueryValueExW(package, L"PackageRootFolder", nullptr, &type,
                             reinterpret_cast<BYTE*>(packageRoot),
                             &packageRootBytes) == ERROR_SUCCESS &&
            type == REG_SZ) {
            std::wstring candidate = packageRoot;
            candidate += L"\\";
            candidate += packageAsset;
            if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) {
                result = candidate;
            }
        }
        RegCloseKey(package);
        if (!result.empty()) break;
    }
    RegCloseKey(packages);
    return result;
}

std::wstring ResolveExecutable(const wchar_t* filename) {
    const std::wstring packagedIcon = FindPackagedIcon(filename);
    if (!packagedIcon.empty()) return packagedIcon;

    wchar_t found[32768]{};
    const DWORD foundLength = SearchPathW(nullptr, filename, nullptr,
                                          static_cast<DWORD>(std::size(found)), found, nullptr);
    if (foundLength > 0 && foundLength < std::size(found)) return found;

    wchar_t windowsDirectory[MAX_PATH]{};
    if (GetWindowsDirectoryW(windowsDirectory, MAX_PATH) > 0) {
        std::wstring candidate = windowsDirectory;
        candidate += L"\\System32\\";
        candidate += filename;
        if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) return candidate;
    }

    if (wcscmp(filename, L"msedge.exe") == 0) {
        wchar_t programFilesX86[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"ProgramFiles(x86)", programFilesX86, MAX_PATH) > 0) {
            std::wstring candidate = programFilesX86;
            candidate += L"\\Microsoft\\Edge\\Application\\msedge.exe";
            if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) return candidate;
        }
    }

    if (wcscmp(filename, L"SystemSettings.exe") == 0) {
        std::wstring candidate = windowsDirectory;
        candidate += L"\\ImmersiveControlPanel\\SystemSettings.exe";
        if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) return candidate;
    }

    return L"";
}

std::wstring ResolveShortcutTarget(const std::wstring& shortcutPath) {
    IShellLinkW* shellLink = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&shellLink)))) {
        return L"";
    }

    std::wstring target;
    IPersistFile* persistFile = nullptr;
    if (SUCCEEDED(shellLink->QueryInterface(IID_PPV_ARGS(&persistFile)))) {
        if (SUCCEEDED(persistFile->Load(shortcutPath.c_str(), STGM_READ))) {
            wchar_t path[MAX_PATH * 4]{};
            WIN32_FIND_DATAW findData{};
            if (SUCCEEDED(shellLink->GetPath(path, static_cast<int>(std::size(path)),
                                             &findData, 0)) && path[0] != L'\0') {
                const DWORD expandedLength = ExpandEnvironmentStringsW(path, nullptr, 0);
                if (expandedLength > 0) {
                    std::wstring expanded(expandedLength, L'\0');
                    const DWORD written = ExpandEnvironmentStringsW(
                        path, expanded.data(), expandedLength);
                    if (written > 0 && written <= expandedLength) {
                        expanded.resize(written - 1);
                        target = std::move(expanded);
                    }
                }
                if (target.empty()) target = path;
                if (GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    target.clear();
                }
            }
        }
        persistFile->Release();
    }
    shellLink->Release();
    return target;
}

Bitmap* CacheDockIcon(Bitmap* source) {
    if (!source || source->GetLastStatus() != Ok) return nullptr;

    Bitmap* cached = new Bitmap(kDockIconCacheSize, kDockIconCacheSize,
                                PixelFormat32bppPARGB);
    if (!cached || cached->GetLastStatus() != Ok) {
        delete cached;
        return nullptr;
    }

    Graphics graphics(cached);
    graphics.Clear(Color(0, 0, 0, 0));
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    const Status drawStatus = graphics.DrawImage(source,
        RectF(0.0f, 0.0f, static_cast<REAL>(kDockIconCacheSize),
              static_cast<REAL>(kDockIconCacheSize)),
        0.0f, 0.0f, static_cast<REAL>(source->GetWidth()),
        static_cast<REAL>(source->GetHeight()), UnitPixel);
    if (drawStatus != Ok || graphics.GetLastStatus() != Ok) {
        delete cached;
        return nullptr;
    }
    return cached;
}

Bitmap* BitmapFromHICONAlpha(HICON icon) {
    ICONINFO iconInfo{};
    if (!icon || !GetIconInfo(icon, &iconInfo) || !iconInfo.hbmColor) {
        if (iconInfo.hbmColor) DeleteObject(iconInfo.hbmColor);
        if (iconInfo.hbmMask) DeleteObject(iconInfo.hbmMask);
        return nullptr;
    }

    BITMAP colorDescription{};
    if (GetObjectW(iconInfo.hbmColor, sizeof(colorDescription), &colorDescription) == 0 ||
        colorDescription.bmWidth <= 0 || colorDescription.bmHeight <= 0) {
        DeleteObject(iconInfo.hbmColor);
        if (iconInfo.hbmMask) DeleteObject(iconInfo.hbmMask);
        return nullptr;
    }

    const int width = colorDescription.bmWidth;
    const int height = colorDescription.bmHeight;
    const size_t pixelCount = static_cast<size_t>(width) * height;
    std::vector<DWORD> colorPixels(pixelCount);
    BITMAPINFO colorInfo{};
    colorInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    colorInfo.bmiHeader.biWidth = width;
    colorInfo.bmiHeader.biHeight = -height;
    colorInfo.bmiHeader.biPlanes = 1;
    colorInfo.bmiHeader.biBitCount = 32;
    colorInfo.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr);
    int colorRows = 0;
    DIBSECTION colorSection{};
    if (GetObjectW(iconInfo.hbmColor, sizeof(colorSection), &colorSection) >=
            static_cast<int>(sizeof(DIBSECTION)) && colorSection.dsBm.bmBits &&
        colorSection.dsBm.bmBitsPixel == 32) {
        const size_t sourceStride = static_cast<size_t>(std::abs(colorSection.dsBm.bmWidthBytes));
        const auto* sourceBits = static_cast<const BYTE*>(colorSection.dsBm.bmBits);
        const bool sourceTopDown = colorSection.dsBmih.biHeight < 0;
        for (int y = 0; y < height; ++y) {
            const int sourceY = sourceTopDown ? y : (height - 1 - y);
            memcpy(colorPixels.data() + static_cast<size_t>(y) * width,
                   sourceBits + static_cast<size_t>(sourceY) * sourceStride,
                   static_cast<size_t>(width) * sizeof(DWORD));
        }
        colorRows = height;
    } else if (screen) {
        colorRows = GetDIBits(screen, iconInfo.hbmColor, 0, height,
                              colorPixels.data(), &colorInfo, DIB_RGB_COLORS);
    }

    std::vector<BYTE> maskPixels;
    int maskStride = 0;
    if (colorRows == height && iconInfo.hbmMask) {
        BITMAP maskDescription{};
        if (GetObjectW(iconInfo.hbmMask, sizeof(maskDescription), &maskDescription) != 0 &&
            maskDescription.bmBitsPixel == 1 && maskDescription.bmHeight >= height) {
            maskStride = ((width + 31) / 32) * 4;
            maskPixels.resize(static_cast<size_t>(maskStride) * height);
            struct MonoBitmapInfo {
                BITMAPINFOHEADER header;
                RGBQUAD colors[2];
            } maskInfo{};
            maskInfo.header.biSize = sizeof(BITMAPINFOHEADER);
            maskInfo.header.biWidth = width;
            maskInfo.header.biHeight = -height;
            maskInfo.header.biPlanes = 1;
            maskInfo.header.biBitCount = 1;
            maskInfo.header.biCompression = BI_RGB;
            maskInfo.header.biClrUsed = 2;
            maskInfo.colors[0] = RGBQUAD{ 0, 0, 0, 0 };
            maskInfo.colors[1] = RGBQUAD{ 255, 255, 255, 0 };
            if (!screen || GetDIBits(screen, iconInfo.hbmMask, 0, height,
                    maskPixels.data(), reinterpret_cast<BITMAPINFO*>(&maskInfo),
                    DIB_RGB_COLORS) != height) {
                maskPixels.clear();
                maskStride = 0;
            }
        }
    }
    if (screen) ReleaseDC(nullptr, screen);
    DeleteObject(iconInfo.hbmColor);
    if (iconInfo.hbmMask) DeleteObject(iconInfo.hbmMask);
    if (colorRows != height) return nullptr;

    BYTE minimumAlpha = 255;
    BYTE maximumAlpha = 0;
    for (DWORD pixel : colorPixels) {
        const BYTE alpha = static_cast<BYTE>(pixel >> 24);
        minimumAlpha = std::min(minimumAlpha, alpha);
        maximumAlpha = std::max(maximumAlpha, alpha);
    }
    const bool hasUsefulAlpha = maximumAlpha > 0 && minimumAlpha < maximumAlpha;
    Bitmap* bitmap = new Bitmap(width, height, PixelFormat32bppARGB);
    if (!bitmap || bitmap->GetLastStatus() != Ok) {
        delete bitmap;
        return nullptr;
    }
    BitmapData data{};
    Rect bounds(0, 0, width, height);
    if (bitmap->LockBits(&bounds, ImageLockModeWrite, PixelFormat32bppARGB, &data) != Ok) {
        delete bitmap;
        return nullptr;
    }
    for (int y = 0; y < height; ++y) {
        auto* row = reinterpret_cast<DWORD*>(
            static_cast<BYTE*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride);
        for (int x = 0; x < width; ++x) {
            const size_t index = static_cast<size_t>(y) * width + x;
            const DWORD color = colorPixels[index];
            BYTE alpha = hasUsefulAlpha ? static_cast<BYTE>(color >> 24) : 255;
            if (!hasUsefulAlpha && maskStride > 0 &&
                (maskPixels[static_cast<size_t>(y) * maskStride + x / 8] &
                 (0x80u >> (x % 8))) != 0) {
                alpha = 0;
            }
            row[x] = (static_cast<DWORD>(alpha) << 24) | (color & 0x00FFFFFFu);
        }
    }
    bitmap->UnlockBits(&data);
    return bitmap;
}

void ReleaseAlbumArt() {
    delete g_albumArt;
    g_albumArt = nullptr;
}

Bitmap* BitmapFromBytes(const std::vector<uint8_t>& bytes) {
    if (bytes.empty()) return nullptr;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
    if (!memory) return nullptr;
    void* destination = GlobalLock(memory);
    if (!destination) {
        GlobalFree(memory);
        return nullptr;
    }
    memcpy(destination, bytes.data(), bytes.size());
    GlobalUnlock(memory);
    IStream* imageStream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(memory, TRUE, &imageStream))) {
        GlobalFree(memory);
        return nullptr;
    }
    Bitmap* source = Bitmap::FromStream(imageStream, FALSE);
    Bitmap* result = CacheDockIcon(source);
    delete source;
    imageStream->Release();
    return result;
}

void UpdateMediaAsync() {
    const HWND owner = g_window;
    std::thread([owner]() {
        std::wstring previousTitle;
        std::wstring previousArtist;
        std::wstring previousAlbum;
        std::wstring previousSource;
        bool previousSession = false;
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            using namespace winrt::Windows::Media::Control;
            GlobalSystemMediaTransportControlsSessionManager manager{ nullptr };
            while (!g_shuttingDown) {
                auto* snapshot = new MediaSnapshot;
                try {
                    if (!manager) manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
                    auto session = manager.GetCurrentSession();
                    if (session) {
                        auto properties = session.TryGetMediaPropertiesAsync().get();
                        snapshot->title = properties.Title().c_str();
                        snapshot->artist = properties.Artist().c_str();
                        snapshot->album = properties.AlbumTitle().c_str();
                        snapshot->source = session.SourceAppUserModelId().c_str();
                        snapshot->playing = session.GetPlaybackInfo().PlaybackStatus() ==
                            GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
                        snapshot->trackChanged = !previousSession ||
                            snapshot->title != previousTitle || snapshot->artist != previousArtist ||
                            snapshot->album != previousAlbum || snapshot->source != previousSource;
                        if (snapshot->trackChanged) {
                            auto thumbnail = properties.Thumbnail();
                            if (thumbnail) {
                                auto stream = thumbnail.OpenReadAsync().get();
                                const uint64_t size = stream.Size();
                                if (size > 0 && size <= 2 * 1024 * 1024) {
                                    winrt::Windows::Storage::Streams::DataReader reader(
                                        stream.GetInputStreamAt(0));
                                    const uint32_t byteCount = static_cast<uint32_t>(size);
                                    reader.LoadAsync(byteCount).get();
                                    snapshot->artwork.resize(byteCount);
                                    reader.ReadBytes(snapshot->artwork);
                                }
                            }
                        }
                        previousSession = true;
                        previousTitle = snapshot->title;
                        previousArtist = snapshot->artist;
                        previousAlbum = snapshot->album;
                        previousSource = snapshot->source;
                    } else {
                        snapshot->trackChanged = previousSession;
                        previousSession = false;
                        previousTitle.clear();
                        previousArtist.clear();
                        previousAlbum.clear();
                        previousSource.clear();
                    }
                } catch (...) {
                    manager = nullptr;
                }
                if (g_shuttingDown || !owner ||
                    !PostMessageW(owner, WM_APP_MEDIA, 0, reinterpret_cast<LPARAM>(snapshot))) {
                    delete snapshot;
                    break;
                }
            Sleep(1500);
            }
            manager = nullptr;
            winrt::uninit_apartment();
        } catch (...) {
            try { winrt::uninit_apartment(); } catch (...) {}
        }
        g_mediaBusy = false;
    }).detach();
}

void SendMediaCommandAsync(int command) {
    std::thread([command]() {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            using namespace winrt::Windows::Media::Control;
            auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
            auto session = manager.GetCurrentSession();
            if (session) {
                if (command == 0) session.TrySkipPreviousAsync().get();
                else if (command == 1) session.TryTogglePlayPauseAsync().get();
                else if (command == 2) session.TrySkipNextAsync().get();
            }
            session = nullptr;
            manager = nullptr;
            winrt::uninit_apartment();
        } catch (...) {
            try { winrt::uninit_apartment(); } catch (...) {}
        }
    }).detach();
}

void UpdateClipboardText() {
    if (!OpenClipboard(g_window)) return;
    std::wstring text;
    if (HANDLE clipboardData = GetClipboardData(CF_UNICODETEXT)) {
        const auto* value = static_cast<const wchar_t*>(GlobalLock(clipboardData));
        if (value) {
            text.assign(value);
            GlobalUnlock(clipboardData);
            if (text.size() > 700) {
                text.resize(700);
                text += L"…";
            }
        }
    }
    if (text.empty()) {
        if (IsClipboardFormatAvailable(CF_HDROP)) text = L"剪贴板包含文件";
        else if (IsClipboardFormatAvailable(CF_BITMAP)) text = L"剪贴板包含图片";
        else text = L"剪贴板为空或内容格式暂不支持";
    }
    CloseClipboard();
    g_clipboardText = std::move(text);
}

void CopyClipboardText() {
    if (g_clipboardText.empty()) return;
    const SIZE_T bytes = (g_clipboardText.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return;
    auto* destination = static_cast<wchar_t*>(GlobalLock(memory));
    if (!destination) {
        GlobalFree(memory);
        return;
    }
    memcpy(destination, g_clipboardText.c_str(), bytes);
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

void RefreshTempFiles() {
    const std::wstring directory = TempDirectory();
    if (directory.empty()) return;
    std::vector<std::pair<FILETIME, std::wstring>> newest;
    newest.reserve(3);
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
            const auto position = std::find_if(newest.begin(), newest.end(), [&](const auto& item) {
                return CompareFileTime(&data.ftLastWriteTime, &item.first) > 0;
            });
            newest.insert(position, { data.ftLastWriteTime, data.cFileName });
            if (newest.size() > 3) newest.pop_back();
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    g_tempFiles.clear();
    for (size_t i = 0; i < std::min<size_t>(3, newest.size()); ++i) {
        g_tempFiles.push_back(newest[i].second);
    }
    g_lastTempUpdate = GetTickCount64();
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
             Color(246, 250, 252, 255), StringAlignmentNear, true);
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

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0,
                                            nullptr, nullptr);
    if (length <= 1) return {};
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, result.data(), length,
                        nullptr, nullptr);
    result.resize(static_cast<size_t>(length - 1));
    return result;
}

std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(),
                                            static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                        result.data(), length);
    return result;
}

std::string UrlEncodeUtf8(const std::wstring& text) {
    const std::string utf8 = WideToUtf8(text);
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    for (unsigned char value : utf8) {
        if ((value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') || value == '-' || value == '_' ||
            value == '.' || value == '~') {
            result.push_back(static_cast<char>(value));
        } else {
            result.push_back('%');
            result.push_back(hex[value >> 4]);
            result.push_back(hex[value & 15]);
        }
    }
    return result;
}

std::wstring HttpGetJson(const std::wstring& url) {
    URL_COMPONENTSW parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return L"";

    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    HINTERNET session = WinHttpOpen(L"MacIsland/1.0",
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return L"";
    WinHttpSetTimeouts(session, 2500, 2500, 3000, 3000);
    HINTERNET connection = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(
        connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    std::string response;
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                      WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD available = 0;
        while (WinHttpQueryDataAvailable(request, &available) && available > 0 &&
               response.size() < 1024 * 1024) {
            const DWORD readSize = static_cast<DWORD>(std::min<size_t>(
                available, 1024 * 1024 - response.size()));
            const size_t oldSize = response.size();
            response.resize(oldSize + readSize);
            DWORD read = 0;
            if (!WinHttpReadData(request, response.data() + oldSize, readSize, &read)) break;
            response.resize(oldSize + read);
            if (read == 0) break;
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return Utf8ToWide(response);
}

std::wstring JsonValue(const std::wstring& json, const std::wstring& key) {
    const std::wstring token = L"\"" + key + L"\"";
    size_t position = json.find(token);
    if (position == std::wstring::npos) return L"";
    position = json.find(L':', position + token.size());
    if (position == std::wstring::npos) return L"";
    position = json.find_first_not_of(L" \t\r\n", position + 1);
    if (position == std::wstring::npos) return L"";
    if (json[position] == L'\"') {
        const size_t end = json.find(L'\"', position + 1);
        return end == std::wstring::npos ? L"" : json.substr(position + 1, end - position - 1);
    }
    const size_t end = json.find_first_of(L",}\r\n", position);
    return json.substr(position, end == std::wstring::npos ? end : end - position);
}

std::wstring WeatherDescription(int code) {
    if (code == 0) return L"晴朗";
    if (code <= 3) return L"多云";
    if (code == 45 || code == 48) return L"有雾";
    if (code >= 51 && code <= 67) return L"小雨";
    if (code >= 71 && code <= 77) return L"降雪";
    if (code >= 80 && code <= 82) return L"阵雨";
    if (code >= 95) return L"雷雨";
    return L"天气已更新";
}

void FetchWeatherAsync() {
    if ((!g_weatherAutoLocation && g_weatherCity.empty()) || g_weatherBusy.exchange(true)) return;
    const std::wstring city = g_weatherCity;
    const bool autoLocation = g_weatherAutoLocation;
    const HWND owner = g_window;
    std::thread([city, autoLocation, owner]() {
        std::wstring result = L"天气数据暂不可用";
        try {
            std::wstring latitude;
            std::wstring longitude;
            std::wstring displayCity = city;
            if (autoLocation) {
                const std::wstring location = HttpGetJson(L"https://ipwho.is/");
                if (JsonValue(location, L"success") == L"true") {
                    displayCity = JsonValue(location, L"city");
                    if (displayCity.empty()) displayCity = JsonValue(location, L"region");
                    latitude = JsonValue(location, L"latitude");
                    longitude = JsonValue(location, L"longitude");
                }
            } else {
                const std::wstring geoUrl = L"https://geocoding-api.open-meteo.com/v1/search?name=" +
                    Utf8ToWide(UrlEncodeUtf8(city)) + L"&count=1&language=zh&format=json";
                const std::wstring geo = HttpGetJson(geoUrl);
                const size_t results = geo.find(L"\"results\"");
                if (results != std::wstring::npos) {
                    const std::wstring place = geo.substr(results);
                    latitude = JsonValue(place, L"latitude");
                    longitude = JsonValue(place, L"longitude");
                    displayCity = JsonValue(place, L"name");
                }
            }
            if (!latitude.empty() && !longitude.empty() && latitude != L"null" &&
                longitude != L"null") {
                const std::wstring forecastUrl = L"https://api.open-meteo.com/v1/forecast?latitude=" +
                    latitude + L"&longitude=" + longitude +
                    L"&current=temperature_2m,weather_code&timezone=auto";
                const std::wstring forecast = HttpGetJson(forecastUrl);
                const size_t current = forecast.find(L"\"current\"");
                const std::wstring currentValues = current == std::wstring::npos
                    ? L"" : forecast.substr(current);
                const std::wstring temperature = JsonValue(currentValues, L"temperature_2m");
                const std::wstring code = JsonValue(currentValues, L"weather_code");
                if (!temperature.empty() && !code.empty()) {
                    result = (displayCity.empty() ? L"当前位置" : displayCity) + L"  " +
                        temperature + L"°  " + WeatherDescription(_wtoi(code.c_str()));
                }
            }
        } catch (...) {
        }
        auto* update = new std::wstring(std::move(result));
        if (!g_shuttingDown && owner && PostMessageW(owner, WM_APP_WEATHER, 0,
                                                       reinterpret_cast<LPARAM>(update))) {
            return;
        }
        delete update;
        g_weatherBusy = false;
    }).detach();
}

std::wstring DockConfigFile() {
    const std::wstring settings = SettingsFile();
    if (settings.empty()) return L"";
    const size_t separator = settings.find_last_of(L"\\/");
    return settings.substr(0, separator + 1) + L"dock.ini";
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

std::wstring ReadIniString(const wchar_t* section, const wchar_t* key,
                           const std::wstring& path) {
    wchar_t value[32768]{};
    GetPrivateProfileStringW(section, key, L"", value,
                             static_cast<DWORD>(std::size(value)), path.c_str());
    return value;
}

void SaveDockItems() {
    const std::wstring path = DockConfigFile();
    if (path.empty()) return;
    // 先写临时文件再整体替换：否则删应用/解散文件夹后，旧的 [AppN] 段和
    // Child* 键会留在 ini 里（只写不清），文件越用越脏。
    const std::wstring temp = path + L".tmp";
    DeleteFileW(temp.c_str());
    wchar_t value[16]{};
    swprintf_s(value, L"%zu", g_dockItems.size());
    WritePrivateProfileStringW(L"Dock", L"Count", value, temp.c_str());
    for (size_t i = 0; i < g_dockItems.size(); ++i) {
        wchar_t section[32]{};
        swprintf_s(section, L"App%zu", i);
        WritePrivateProfileStringW(section, L"Type",
            g_dockItems[i].type == DockEntryType::Folder ? L"Folder" : L"Application",
            temp.c_str());
        WritePrivateProfileStringW(section, L"Name", g_dockItems[i].name.c_str(), temp.c_str());
        WritePrivateProfileStringW(section, L"Command", g_dockItems[i].command.c_str(), temp.c_str());
        WritePrivateProfileStringW(section, L"Icon", g_dockItems[i].iconFile.c_str(), temp.c_str());
        swprintf_s(value, L"%zu", g_dockItems[i].children.size());
        WritePrivateProfileStringW(section, L"ChildCount", value, temp.c_str());
        for (size_t child = 0; child < g_dockItems[i].children.size(); ++child) {
            wchar_t key[48]{};
            swprintf_s(key, L"Child%zuName", child);
            WritePrivateProfileStringW(section, key,
                g_dockItems[i].children[child].name.c_str(), temp.c_str());
            swprintf_s(key, L"Child%zuCommand", child);
            WritePrivateProfileStringW(section, key,
                g_dockItems[i].children[child].command.c_str(), temp.c_str());
            swprintf_s(key, L"Child%zuIcon", child);
            WritePrivateProfileStringW(section, key,
                g_dockItems[i].children[child].iconFile.c_str(), temp.c_str());
        }
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
    }
}

void LoadDockItems() {
    g_dockItems.clear();
    const std::wstring path = DockConfigFile();
    const int count = path.empty() ? 0 :
        std::clamp<int>(GetPrivateProfileIntW(L"Dock", L"Count", 0, path.c_str()), 0, 64);

    for (int i = 0; i < count; ++i) {
        wchar_t section[32]{};
        swprintf_s(section, L"App%d", i);
        std::wstring name = ReadIniString(section, L"Name", path);
        std::wstring command = ReadIniString(section, L"Command", path);
        std::wstring icon = ReadIniString(section, L"Icon", path);
        const std::wstring type = ReadIniString(section, L"Type", path);
        if (type == L"Folder") {
            const int childCount = std::clamp<int>(GetPrivateProfileIntW(
                section, L"ChildCount", 0, path.c_str()), 0, 32);
            DockItem folder{
                name.empty() ? L"文件夹" : name, L"", L"", Color(255, 98, 133, 180), L'F',
                DockEntryType::Folder, {}
            };
            for (int child = 0; child < childCount; ++child) {
                wchar_t key[48]{};
                swprintf_s(key, L"Child%dName", child);
                std::wstring childName = ReadIniString(section, key, path);
                swprintf_s(key, L"Child%dCommand", child);
                std::wstring childCommand = ReadIniString(section, key, path);
                swprintf_s(key, L"Child%dIcon", child);
                std::wstring childIcon = ReadIniString(section, key, path);
                if (childCommand.empty()) continue;
                if (childName.empty()) childName = L"应用";
                if (childIcon.empty()) childIcon = childCommand;
                folder.children.push_back({
                    childName, childCommand, childIcon, Color(255, 76, 98, 128),
                    childName.front()
                });
            }
            if (folder.children.size() >= 2) g_dockItems.push_back(std::move(folder));
            else if (folder.children.size() == 1) g_dockItems.push_back(folder.children.front());
            continue;
        }
        if (command.empty()) continue;
        if (name.empty()) name = L"应用";
        if (icon.empty()) icon = command;
        const wchar_t glyph = name.empty() ? L'A' : name.front();
        g_dockItems.push_back({
            name, command, icon, Color(255, 76, 98, 128), glyph
        });
    }

    if (g_dockItems.empty()) {
        g_dockItems = DefaultDockItems();
        SaveDockItems();
    }
}

std::wstring DownloadsFolderPath() {
    PWSTR rawPath = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_DEFAULT, nullptr, &rawPath)) ||
        !rawPath) {
        return L"";
    }
    std::wstring result(rawPath);
    CoTaskMemFree(rawPath);
    return result;
}

Bitmap* LoadShellIconBitmap(const std::wstring& path, bool parsingName = false) {
    PIDLIST_ABSOLUTE pidl = nullptr;
    const wchar_t* sourcePath = path.c_str();
    UINT flags = SHGFI_SYSICONINDEX | SHGFI_LARGEICON;
    if (parsingName) {
        if (FAILED(SHParseDisplayName(path.c_str(), nullptr, &pidl, 0, nullptr)) || !pidl) {
            return nullptr;
        }
        sourcePath = reinterpret_cast<const wchar_t*>(pidl);
        flags |= SHGFI_PIDL;
    }

    SHFILEINFOW info{};
    const bool hasIcon = SHGetFileInfoW(sourcePath, 0, &info, sizeof(info), flags) != 0;
    if (pidl) CoTaskMemFree(pidl);
    if (!hasIcon) return nullptr;

    Bitmap* result = nullptr;
    for (const int imageListSize : { SHIL_JUMBO, SHIL_EXTRALARGE }) {
        IImageList* imageList = nullptr;
        if (FAILED(SHGetImageList(imageListSize, __uuidof(IImageList),
                                  reinterpret_cast<void**>(&imageList)))) continue;
        HICON iconHandle = nullptr;
        const HRESULT iconResult = imageList->GetIcon(info.iIcon, ILD_TRANSPARENT, &iconHandle);
        imageList->Release();
        if (FAILED(iconResult) || !iconHandle) continue;
        Bitmap* source = BitmapFromHICONAlpha(iconHandle);
        DestroyIcon(iconHandle);
        result = CacheDockIcon(source);
        delete source;
        if (result) break;
    }
    return result;
}

Bitmap* LoadDockItemIcon(const DockItem& item) {
    if (item.type == DockEntryType::Folder) return nullptr;
    std::wstring path = item.iconFile;
    if (path.size() > 4 && _wcsicmp(path.c_str() + path.size() - 4, L".lnk") == 0) {
        const std::wstring target = ResolveShortcutTarget(path);
        if (!target.empty()) path = target;
    }
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        path = ResolveExecutable(path.c_str());
    }
    if (path.empty()) return nullptr;
    if (path.size() > 4 && _wcsicmp(path.c_str() + path.size() - 4, L".png") == 0) {
        Bitmap* source = Bitmap::FromFile(path.c_str(), FALSE);
        Bitmap* icon = source && source->GetLastStatus() == Ok
            ? CacheDockIcon(source) : nullptr;
        delete source;
        return icon;
    }
    return LoadShellIconBitmap(path);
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

Bitmap* LoadStackPreview(const std::wstring& path, bool isDirectory) {
    if (!isDirectory) {
        IShellItemImageFactory* factory = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr,
                IID_PPV_ARGS(&factory))) && factory) {
            HBITMAP thumbnail = nullptr;
            const SIZE desired{ 144, 82 };
            if (SUCCEEDED(factory->GetImage(desired, SIIGBF_BIGGERSIZEOK, &thumbnail)) &&
                thumbnail) {
                Bitmap* source = Bitmap::FromHBITMAP(thumbnail, nullptr);
                Bitmap* preview = nullptr;
                if (source && source->GetLastStatus() == Ok) {
                    preview = new Bitmap(desired.cx, desired.cy, PixelFormat32bppPARGB);
                    if (!preview || preview->GetLastStatus() != Ok) {
                        delete preview;
                        preview = nullptr;
                    } else {
                        Graphics graphics(preview);
                        graphics.Clear(Color(0, 0, 0, 0));
                        graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                        graphics.DrawImage(source, RectF(0.0f, 0.0f,
                            static_cast<REAL>(desired.cx), static_cast<REAL>(desired.cy)));
                    }
                }
                delete source;
                DeleteObject(thumbnail);
                factory->Release();
                if (preview && preview->GetLastStatus() == Ok) return preview;
                delete preview;
            } else {
                factory->Release();
            }
        }
    }
    return LoadShellIconBitmap(path);
}

void LoadDockIcons() {
    g_downloadsPath = DownloadsFolderPath();
    delete g_downloadsIcon;
    g_downloadsIcon = g_downloadsPath.empty() ? nullptr : LoadShellIconBitmap(g_downloadsPath);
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
    delete g_downloadsIcon;
    g_downloadsIcon = nullptr;
    delete g_recycleBinIcon;
    g_recycleBinIcon = nullptr;
}

// ---- 分层窗口的 DIB 复用：原来每次 Render 都要 GetDC/CreateCompatibleDC/
// CreateDIBSection/DeleteObject 一遍，动画期间每秒几十次。尺寸不变时复用同一块。
struct LayeredSurface {
    HDC screen = nullptr;
    HDC memory = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ previous = nullptr;
    void* bits = nullptr;
    int width = 0;
    int height = 0;

    bool Ensure(int w, int h) {
        // 只增不减：岛的 Morph 动画每帧尺寸都在变，按当前尺寸重建等于没复用。
        // 分配够大之后，小窗口只用到左上角，交给 UpdateLayeredWindow 的 prcSize 裁。
        if (memory && dib && bits && width >= w && height >= h) return true;
        Release();
        const int allocWidth = std::max(w, width);
        const int allocHeight = std::max(h, height);
        screen = GetDC(nullptr);
        if (!screen) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = allocWidth;
        info.bmiHeader.biHeight = -allocHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        memory = CreateCompatibleDC(screen);
        dib = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!memory || !dib || !bits) {
            Release();
            return false;
        }
        previous = SelectObject(memory, dib);
        width = allocWidth;
        height = allocHeight;
        return true;
    }

    void Release() {
        if (memory && previous) SelectObject(memory, previous);
        if (dib) DeleteObject(dib);
        if (memory) DeleteDC(memory);
        if (screen) ReleaseDC(nullptr, screen);
        screen = nullptr;
        memory = nullptr;
        dib = nullptr;
        previous = nullptr;
        bits = nullptr;
        width = 0;
        height = 0;
    }
};

LayeredSurface g_layeredSurface;

void ReloadDockIcons() {
    ReleaseDockIcons();
    LoadDockIcons();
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
    bool wifiFound = false;
    if (GetIfTable2(&interfaces) == NO_ERROR && interfaces) {
        for (ULONG i = 0; i < interfaces->NumEntries; ++i) {
            const MIB_IF_ROW2& row = interfaces->Table[i];
            if (row.Type != IF_TYPE_IEEE80211 || row.OperStatus != IfOperStatusUp) continue;
            wifiFound = true;
            wifiIn += row.InOctets;
            wifiOut += row.OutOctets;
        }
        FreeMibTable(interfaces);
    }

    g_hasWifiAdapter = wifiFound;
    if (!wifiFound) {
        g_networkInPerSecond = 0;
        g_networkOutPerSecond = 0;
        g_lastNetworkUpdate = now;
    } else if (g_lastNetworkUpdate != 0 && now > g_lastNetworkUpdate &&
               wifiIn >= g_lastNetworkIn && wifiOut >= g_lastNetworkOut) {
        const ULONGLONG elapsed = now - g_lastNetworkUpdate;
        g_networkInPerSecond = (wifiIn - g_lastNetworkIn) * 1000 / elapsed;
        g_networkOutPerSecond = (wifiOut - g_lastNetworkOut) * 1000 / elapsed;
    } else {
        g_networkInPerSecond = 0;
        g_networkOutPerSecond = 0;
    }
    if (wifiFound) {
        g_lastNetworkIn = wifiIn;
        g_lastNetworkOut = wifiOut;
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

void AddRoundRect(GraphicsPath& path, REAL x, REAL y, REAL width, REAL height, REAL radius) {
    const REAL d = radius * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + width - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + width - d, y + height - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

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

    // GDI+ 对象必须在 GdiplusShutdown 之前释放
    void Clear() {
        fonts.clear();
        formats.clear();
        family.reset();
    }
};

TextStyleCache g_textCache;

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

REAL DockItemCenter(int index);

int DockLeftSectionWidth() {
    return std::max(320, static_cast<int>(g_dockItems.size()) * kDockEntrySpacing + 40);
}

REAL DockItemScale(int index) {
    if (g_fisheyeLevel == 0 || g_dockHoverX < 0) return 1.0f;
    const REAL center = DockItemCenter(index);
    const REAL distance = std::abs(static_cast<REAL>(g_dockHoverX) - center) / 64.0f;
    const REAL influence = std::max(0.0f, 1.0f - distance / (g_fisheyeLevel == 1 ? 2.8f : 2.1f));
    return 1.0f + influence * (g_fisheyeLevel == 1 ? 0.28f : 0.55f);
}

int DockWidth() {
    return std::max(kDefaultDockW, DockLeftSectionWidth() + kDockSpecialWidth);
}

REAL DockItemCenter(int index) {
    const size_t count = g_dockItems.size();
    const REAL span = count > 1 ? static_cast<REAL>(count - 1) * 64.0f : 0.0f;
    return (static_cast<REAL>(DockLeftSectionWidth()) - span) / 2.0f +
           static_cast<REAL>(index) * kDockEntrySpacing;
}

REAL DockSpecialCenter(DockSpecial special) {
    return static_cast<REAL>(DockLeftSectionWidth()) + 34.0f +
           static_cast<int>(special) * kDockSpecialSpacing;
}

DockSpecial DockSpecialAtX(int x) {
    for (int index = 0; index < kDockSpecialCount; ++index) {
        const auto special = static_cast<DockSpecial>(index);
        if (std::abs(static_cast<REAL>(x) - DockSpecialCenter(special)) <= 26.0f) return special;
    }
    return DockSpecial::None;
}

int DockEntryAtX(int x) {
    if (g_dockItems.empty() || x >= DockLeftSectionWidth()) return -1;
    const int index = static_cast<int>(std::round(
        (static_cast<REAL>(x) - DockItemCenter(0)) / kDockEntrySpacing));
    if (index < 0 || index >= static_cast<int>(g_dockItems.size())) return -1;
    return std::abs(static_cast<REAL>(x) - DockItemCenter(index)) <= 34.0f ? index : -1;
}

int HoveredDockIndex() {
    if (g_dockHoverX < 0) return -1;
    return DockEntryAtX(g_dockHoverX);
}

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
    ReloadDockIcons();
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
}

bool DockItemsCanBeCombined(int source, int target) {
    if (source < 0 || target < 0 || source == target ||
        source >= static_cast<int>(g_dockItems.size()) ||
        target >= static_cast<int>(g_dockItems.size())) return false;
    const DockItem& left = g_dockItems[source];
    const DockItem& right = g_dockItems[target];
    const size_t leftCount = left.type == DockEntryType::Folder ? left.children.size() : 1;
    const size_t rightCount = right.type == DockEntryType::Folder ? right.children.size() : 1;
    return leftCount + rightCount <= 32;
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
}

void AddDockItemToFolder(int itemIndex, int folderIndex) {
    if (itemIndex < 0 || folderIndex < 0 || itemIndex == folderIndex ||
        itemIndex >= static_cast<int>(g_dockItems.size()) ||
        folderIndex >= static_cast<int>(g_dockItems.size())) return;
    DockItem& folder = g_dockItems[folderIndex];
    DockItem& item = g_dockItems[itemIndex];
    const size_t itemCount = item.type == DockEntryType::Folder ? item.children.size() : 1;
    if (folder.children.size() + itemCount > 32) return;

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

std::wstring BatteryText() {
    if (g_power.BatteryFlag == 128 || g_power.BatteryLifePercent == 255) {
        return L"未检测到电池";
    }
    wchar_t text[48]{};
    swprintf_s(text, L"%u%%  %s", static_cast<unsigned>(g_power.BatteryLifePercent),
               g_power.ACLineStatus == 1 ? L"正在充电 / 接通电源" : L"使用电池");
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
    if (page == IslandPage::TempFiles) RefreshTempFiles();
    if (!g_expanded) {
        StartIslandMorph(true);
        SetTimer(g_window, kAutoCollapseTimerId, 3500, nullptr);
    }
    else Render(g_window, WindowKind::Island);
}

int MenuBarItemAtX(int x) {
    static constexpr int starts[] = { 42, 94, 146, 198, 250, 312 };
    static constexpr int widths[] = { 52, 52, 52, 52, 62, 52 };
    for (int i = 0; i < 6; ++i) {
        if (x >= starts[i] && x < starts[i] + widths[i]) return i;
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
        AppendMenuW(menu, MF_STRING, kBarExit, L"退出 MacIsland");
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
        AppendMenuW(menu, MF_STRING, kBarHelp, L"打开中文使用说明");
        AppendMenuW(menu, MF_STRING, kBarAbout, L"关于 MacIsland");
        break;
    }
    return menu;
}

void OpenShellLocation(const wchar_t* location) {
    ShellExecuteW(g_menuBar, L"open", location, nullptr, nullptr, SW_SHOWNORMAL);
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
    case kBarHelp: {
        const std::wstring settings = SettingsFile();
        const size_t separator = settings.find_last_of(L"\\/");
        const std::wstring readme = settings.substr(0, separator + 1) + L"README.md";
        ShellExecuteW(g_menuBar, L"open", readme.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        break;
    }
    case kBarAbout:
        MessageBoxW(g_menuBar,
            L"MacIsland\nWindows 桌面风格组件\n\n使用右键菜单调整外观和 Dock。",
            L"关于 MacIsland", MB_OK | MB_ICONINFORMATION);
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
}

void StartIslandMorph(bool expand) {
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
}

int DockPopupBodyHeight() {
    return g_dockPopupType == DockPopupType::Stack ? 342 : 330;
}

int DockPopupPageSize() {
    return g_dockPopupType == DockPopupType::Stack ? 6 : 9;
}

void ReleaseDockPopupIcons() {
    for (DockPopupEntry& entry : g_dockPopupEntries) {
        delete entry.icon;
        entry.icon = nullptr;
    }
}

void LoadDockPopupPageIcons() {
    ReleaseDockPopupIcons();
    const size_t first = static_cast<size_t>(g_dockPopupPage * DockPopupPageSize());
    const size_t last = std::min(g_dockPopupEntries.size(), first + DockPopupPageSize());
    for (size_t index = first; index < last; ++index) {
        DockPopupEntry& entry = g_dockPopupEntries[index];
        if (g_dockPopupType == DockPopupType::Stack) {
            entry.icon = LoadStackPreview(entry.path, entry.isDirectory);
        } else if (entry.isFolder) {
            DockItem folder{ entry.name, L"", L"", Color(255, 98, 133, 180), L'F',
                             DockEntryType::Folder, entry.children };
            entry.icon = CreateFolderDockIcon(folder);
        } else {
            DockItem item{ entry.name, entry.path, entry.path, Color(255, 76, 98, 128),
                           entry.name.empty() ? L'A' : entry.name.front() };
            entry.icon = LoadDockItemIcon(item);
        }
    }
}

void ShowDockPopupWindow() {
    if (g_dockPopupType == DockPopupType::None || !g_dock) return;
    const int width = g_dockPopupType == DockPopupType::Stack
        ? kDockPopupStackWidth : kDockPopupFolderWidth;
    const int height = DockPopupBodyHeight() + kDockPopupArrowHeight;
    RECT dockRect{};
    if (!GetWindowRect(g_dock, &dockRect)) return;
    HMONITOR monitor = MonitorFromWindow(g_dock, MONITOR_DEFAULTTONEAREST);
    MONITORINFO monitorInfo{ sizeof(monitorInfo) };
    GetMonitorInfoW(monitor, &monitorInfo);
    const RECT work = monitorInfo.rcWork;
    const int physicalWidth = ScalePx(width);
    const int physicalHeight = ScalePx(height);
    int x = static_cast<int>(dockRect.left) + ScalePx(g_dockPopupAnchorX) - physicalWidth / 2;
    const int minX = static_cast<int>(work.left) + ScalePx(8);
    const int maxX = std::max(minX, static_cast<int>(work.right) - physicalWidth - ScalePx(8));
    x = std::clamp(x, minX, maxX);
    const int arrowTipY = static_cast<int>(dockRect.top) +
                          ScalePx(kDockBaseY - kDockIconSize - 3);
    int y = std::max(static_cast<int>(work.top) + ScalePx(4), arrowTipY - physicalHeight);
    g_dockPopupArrowX = std::clamp(
        UnscalePx(static_cast<int>(dockRect.left) + ScalePx(g_dockPopupAnchorX) - x),
        24, width - 24);
    g_dockPopupWidth = width;
    g_dockPopupHeight = height;

    if (!g_dockPopup) {
        const DWORD extendedStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        g_dockPopup = CreateWindowExW(extendedStyle, L"MacIslandNativeWindow",
            L"MacIsland Dock Popup", WS_POPUP, x, y, physicalWidth, physicalHeight,
            g_dock, nullptr, GetModuleHandleW(nullptr),
            reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::DockPopup)));
    }
    if (!g_dockPopup) return;
    // 弹层是临时浮层：Dock 本身留在桌面层，但弹层必须盖在普通应用窗口之上，
    // 否则打开文件夹时会被前台窗口挡住。
    SetWindowPos(g_dockPopup, HWND_TOPMOST, x, y, physicalWidth, physicalHeight,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(g_dock, kDockPopupPollTimerId, kDockPopupPollMs, nullptr);
    RenderDockPopup(g_dockPopup);
}

void SetDockPopupFolderContents(const std::vector<DockItem>& children,
                                const std::wstring& title) {
    ReleaseDockPopupIcons();
    g_dockPopupEntries.clear();
    g_dockPopupFolderContents = children;
    g_dockPopupType = DockPopupType::Folder;
    g_dockPopupTitle = title.empty() ? L"应用文件夹" : title;
    g_dockPopupPage = 0;
    g_dockPopupHoverIndex = -1;
    g_dockPopupOpenDownloadsHover = false;
    for (const DockItem& child : children) {
        DockPopupEntry entry;
        entry.name = child.name;
        entry.path = child.command;
        entry.isFolder = child.type == DockEntryType::Folder;
        entry.children = child.children;
        g_dockPopupEntries.push_back(std::move(entry));
    }
    LoadDockPopupPageIcons();
}

void OpenDockFolderPopup(int folderIndex, int anchorX) {
    if (folderIndex < 0 || folderIndex >= static_cast<int>(g_dockItems.size()) ||
        g_dockItems[folderIndex].type != DockEntryType::Folder) return;
    const DockItem& folder = g_dockItems[folderIndex];
    CloseDockPopup();
    g_dockPopupFolderTrail.clear();
    g_dockPopupAnchorX = anchorX;
    g_dockPopupFolderIndex = folderIndex;
    SetDockPopupFolderContents(folder.children, folder.name);
    ShowDockPopupWindow();
}

void OpenDockStackPopup() {
    CloseDockPopup();
    g_dockPopupType = DockPopupType::Stack;
    g_dockPopupTitle = L"下载";
    g_dockPopupPage = 0;
    g_dockPopupAnchorX = static_cast<int>(DockSpecialCenter(DockSpecial::Stack));
    if (!g_downloadsPath.empty()) {
        WIN32_FIND_DATAW data{};
        const std::wstring pattern = g_downloadsPath + L"\\*";
        HANDLE find = FindFirstFileW(pattern.c_str(), &data);
        std::vector<std::pair<FILETIME, WIN32_FIND_DATAW>> recent;
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
                const auto position = std::find_if(recent.begin(), recent.end(), [&](const auto& entry) {
                    return CompareFileTime(&data.ftLastWriteTime, &entry.first) > 0;
                });
                recent.insert(position, { data.ftLastWriteTime, data });
                if (recent.size() > 18) recent.pop_back();
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        for (const auto& item : recent) {
            DockPopupEntry entry;
            entry.name = item.second.cFileName;
            entry.path = g_downloadsPath + L"\\" + entry.name;
            entry.isDirectory = (item.second.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            g_dockPopupEntries.push_back(std::move(entry));
        }
    }
    LoadDockPopupPageIcons();
    ShowDockPopupWindow();
}

void CloseDockPopup() {
    KillTimer(g_dock, kDockPopupPollTimerId);
    HWND popup = g_dockPopup;
    g_dockPopup = nullptr;
    ReleaseDockPopupIcons();
    g_dockPopupEntries.clear();
    g_dockPopupEntryRects.clear();
    g_dockPopupFolderContents.clear();
    g_dockPopupFolderTrail.clear();
    g_dockPopupType = DockPopupType::None;
    g_dockPopupTitle.clear();
    g_dockPopupPage = 0;
    g_dockPopupHoverIndex = -1;
    g_dockPopupOpenDownloadsHover = false;
    g_dockPopupFolderIndex = -1;
    g_dockPopupWidth = 0;
    g_dockPopupHeight = 0;
    g_dockPopupArrowX = 0;
    if (popup && IsWindow(popup)) DestroyWindow(popup);
}

// ---- 弹层标题原地重命名：用无边框输入框盖住标题条，回车确认 / Esc 取消 ----
HWND g_inlineEditHost = nullptr;
HWND g_inlineEdit = nullptr;
WNDPROC g_inlineEditOldProc = nullptr;
bool g_inlineEditClosing = false;
bool g_dockPopupTitleEditing = false;
int g_inlineEditFolderIndex = -1;
constexpr COLORREF kInlineFieldColor = RGB(246, 244, 247);

void CommitInlineTitleEdit(bool accept);
void BeginInlineTitleEdit();

LRESULT CALLBACK InlineTitleHostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_CTLCOLOREDIT) {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetBkColor(dc, kInlineFieldColor);
        SetTextColor(dc, RGB(37, 39, 46));
        static HBRUSH fieldBrush = CreateSolidBrush(kInlineFieldColor);
        return reinterpret_cast<LRESULT>(fieldBrush);
    }
    if (message == WM_CLOSE) {
        CommitInlineTitleEdit(false);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

LRESULT CALLBACK InlineTitleEditProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_KEYDOWN) {
        if (wParam == VK_RETURN) { CommitInlineTitleEdit(true); return 0; }
        if (wParam == VK_ESCAPE) { CommitInlineTitleEdit(false); return 0; }
    }
    if (message == WM_KILLFOCUS) {
        CommitInlineTitleEdit(true);
        return 0;
    }
    return CallWindowProcW(g_inlineEditOldProc, window, message, wParam, lParam);
}

void BeginInlineTitleEdit() {
    if (g_dockPopupTitleEditing || !g_dockPopup ||
        g_dockPopupType != DockPopupType::Folder || !g_dockPopupFolderTrail.empty()) return;
    const int index = g_dockPopupFolderIndex;
    if (index < 0 || index >= static_cast<int>(g_dockItems.size()) ||
        g_dockItems[index].type != DockEntryType::Folder) return;

    KillTimer(g_dock, kDockPopupPollTimerId);
    g_dockPopupTitleEditing = true;
    g_inlineEditFolderIndex = index;
    RenderDockPopup(g_dockPopup);

    RECT popupRect{};
    if (!GetWindowRect(g_dockPopup, &popupRect)) {
        g_dockPopupTitleEditing = false;
        return;
    }
    const int fieldX = ScalePx(14);
    const int fieldY = ScalePx(4);
    const int fieldWidth = std::max(ScalePx(60), ScalePx(g_dockPopupWidth) - ScalePx(28));
    const int fieldHeight = ScalePx(34);

    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool hostClassReady = false;
    if (!hostClassReady) {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = InlineTitleHostProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
        windowClass.lpszClassName = L"MacIslandInlineEdit";
        hostClassReady = RegisterClassExW(&windowClass) != 0;
        if (!hostClassReady) {
            g_dockPopupTitleEditing = false;
            return;
        }
    }
    g_inlineEditHost = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MacIslandInlineEdit", L"",
                                       WS_POPUP, popupRect.left + fieldX, popupRect.top + fieldY,
                                       fieldWidth, fieldHeight, g_dockPopup, nullptr, instance, nullptr);
    if (!g_inlineEditHost) {
        g_dockPopupTitleEditing = false;
        return;
    }
    g_inlineEdit = CreateWindowExW(0, L"EDIT", g_dockItems[index].name.c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_CENTER | ES_AUTOHSCROLL,
                                   ScalePx(2), ScalePx(2), fieldWidth - ScalePx(4),
                                   fieldHeight - ScalePx(4), g_inlineEditHost, nullptr,
                                   instance, nullptr);
    if (g_inlineEdit) {
        static HFONT titleFont = CreateFontW(-ScalePx(18), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                             DEFAULT_PITCH, L"Microsoft YaHei UI");
        if (titleFont) SendMessageW(g_inlineEdit, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont), TRUE);
        SendMessageW(g_inlineEdit, EM_SETLIMITTEXT, 32, 0);
        SendMessageW(g_inlineEdit, EM_SETSEL, 0, -1);
        g_inlineEditOldProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            g_inlineEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(InlineTitleEditProc)));
    }
    ShowWindow(g_inlineEditHost, SW_SHOW);
    // 弹层本身是 WS_EX_NOACTIVATE，直接 SetForegroundWindow 常被拒；
    // 临时挂到前台线程的输入队列上，才能把键盘焦点交给输入框（中文输入法也依赖它）。
    HWND foreground = GetForegroundWindow();
    const DWORD foregroundThread = foreground
        ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD currentThread = GetCurrentThreadId();
    const bool attached = foregroundThread != 0 && foregroundThread != currentThread &&
        AttachThreadInput(foregroundThread, currentThread, TRUE) != FALSE;
    SetForegroundWindow(g_inlineEditHost);
    BringWindowToTop(g_inlineEditHost);
    SetFocus(g_inlineEdit);
    if (attached) AttachThreadInput(foregroundThread, currentThread, FALSE);
}

void CommitInlineTitleEdit(bool accept) {
    if (!g_inlineEditHost || g_inlineEditClosing) return;
    g_inlineEditClosing = true;
    wchar_t buffer[128]{};
    if (g_inlineEdit) GetWindowTextW(g_inlineEdit, buffer, 128);
    const int index = g_inlineEditFolderIndex;
    if (g_inlineEdit && g_inlineEditOldProc) {
        SetWindowLongPtrW(g_inlineEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_inlineEditOldProc));
    }
    DestroyWindow(g_inlineEditHost);
    g_inlineEditHost = nullptr;
    g_inlineEdit = nullptr;
    g_inlineEditOldProc = nullptr;
    g_inlineEditFolderIndex = -1;
    if (accept && buffer[0] != L'\0' && index >= 0 &&
        index < static_cast<int>(g_dockItems.size()) &&
        g_dockItems[index].name != buffer) {
        g_dockItems[index].name = buffer;
        g_dockPopupTitle = g_dockItems[index].name;
        SaveDockItems();
    }
    g_inlineEditClosing = false;
    g_dockPopupTitleEditing = false;
    if (g_dockPopup) {
        SetTimer(g_dock, kDockPopupPollTimerId, kDockPopupPollMs, nullptr);
        RenderDockPopup(g_dockPopup);
    }
    Render(g_dock, WindowKind::Dock);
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

void HandleDockPopupClick(int x, int y) {
    if (!g_dockPopup || g_dockPopupType == DockPopupType::None) return;
    // 标题正在原地编辑时，点击弹层其它位置视为"确认并结束编辑"，不触发跳转
    if (g_dockPopupTitleEditing) {
        CommitInlineTitleEdit(true);
        return;
    }
    const int bodyHeight = DockPopupBodyHeight();
    if (g_dockPopupType == DockPopupType::Folder &&
        !g_dockPopupFolderTrail.empty() && y < 42 && x < 48) {
        auto previous = std::move(g_dockPopupFolderTrail.back());
        g_dockPopupFolderTrail.pop_back();
        SetDockPopupFolderContents(previous.second, previous.first);
        RenderDockPopup(g_dockPopup);
        return;
    }
    // 点弹层顶部标题条即原地改名（子文件夹视图里标题是导航标题，不改）
    if (g_dockPopupType == DockPopupType::Folder && g_dockPopupFolderTrail.empty() &&
        !g_dockPopupTitleEditing && g_dockPopupFolderIndex >= 0 &&
        g_dockPopupFolderIndex < static_cast<int>(g_dockItems.size()) &&
        g_dockItems[g_dockPopupFolderIndex].type == DockEntryType::Folder &&
        y >= 0 && y <= 42 && x >= 16 && x <= g_dockPopupWidth - 16) {
        BeginInlineTitleEdit();
        return;
    }
    if (g_dockPopupType == DockPopupType::Stack &&
        PtInRect(&g_dockPopupMoreRect, POINT{ x, y })) {
        const std::wstring downloads = g_downloadsPath;
        CloseDockPopup();
        if (!downloads.empty()) ShellExecuteW(g_dock, L"open", downloads.c_str(),
                                               nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }

    if (y >= bodyHeight - 34 && y < bodyHeight) {
        const int pageCount = std::max(1, static_cast<int>(
            (g_dockPopupEntries.size() + DockPopupPageSize() - 1) / DockPopupPageSize()));
        int newPage = g_dockPopupPage;
        if (g_dockPopupType == DockPopupType::Folder) {
            if (x >= 98 && x < 132) newPage = std::max(0, newPage - 1);
            else if (x >= 180 && x < 218) newPage = std::min(pageCount - 1, newPage + 1);
        } else {
            if (x < 42) newPage = std::max(0, newPage - 1);
            else if (x >= 99 && x < 140) newPage = std::min(pageCount - 1, newPage + 1);
        }
        if (newPage != g_dockPopupPage) {
            g_dockPopupPage = newPage;
            g_dockPopupHoverIndex = -1;
            LoadDockPopupPageIcons();
            RenderDockPopup(g_dockPopup);
        }
        return;
    }

    for (size_t index = 0; index < g_dockPopupEntryRects.size(); ++index) {
        if (!PtInRect(&g_dockPopupEntryRects[index], POINT{ x, y })) continue;
        DockPopupEntry& entry = g_dockPopupEntries[index];
        if (g_dockPopupType == DockPopupType::Folder && entry.isFolder) {
            const std::vector<DockItem> children = entry.children;
            const std::wstring title = entry.name;
            g_dockPopupFolderTrail.emplace_back(g_dockPopupTitle, g_dockPopupFolderContents);
            SetDockPopupFolderContents(children, title);
            ShowDockPopupWindow();
        } else {
            const std::wstring path = entry.path;
            CloseDockPopup();
            if (!path.empty()) ShellExecuteW(g_dock, L"open", path.c_str(),
                                              nullptr, nullptr, SW_SHOWNORMAL);
        }
        return;
    }
}

void RenderDockPopup(HWND window) {
    if (!window || g_dockPopupType == DockPopupType::None) return;
    const int width = g_dockPopupWidth;
    const int height = g_dockPopupHeight;
    const int bodyHeight = DockPopupBodyHeight();
    if (width <= 0 || height <= 0) return;
    const int physicalWidth = ScalePx(width);
    const int physicalHeight = ScalePx(height);
    Bitmap canvas(physicalWidth, physicalHeight, PixelFormat32bppPARGB);
    Graphics graphics(&canvas);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.Clear(Color(0, 0, 0, 0));
    if (g_uiScale != 1.0f) graphics.ScaleTransform(g_uiScale, g_uiScale);

    GraphicsPath shadow;
    AddRoundRect(shadow, 4.0f, 7.0f, static_cast<REAL>(width - 8),
                 static_cast<REAL>(bodyHeight - 5), 24.0f);
    SolidBrush shadowFill(Color(36, 25, 27, 34));
    graphics.FillPath(&shadowFill, &shadow);

    GraphicsPath panel;
    AddRoundRect(panel, 3.0f, 3.0f, static_cast<REAL>(width - 6),
                 static_cast<REAL>(bodyHeight - 5), 23.0f);
    PointF arrowPoints[] = {
        PointF(static_cast<REAL>(g_dockPopupArrowX - 16), static_cast<REAL>(bodyHeight - 8)),
        PointF(static_cast<REAL>(g_dockPopupArrowX), static_cast<REAL>(height - 2)),
        PointF(static_cast<REAL>(g_dockPopupArrowX + 16), static_cast<REAL>(bodyHeight - 8))
    };
    panel.AddPolygon(arrowPoints, 3);
    // 弹层是置顶浮层，会盖在应用窗口上：225 的太透，底下的文字会透上来，
    // 这里用 246 的近实心玻璃保证可读性，仍留一点通透感。
    SolidBrush glass(Color(246, 233, 226, 231));
    Pen border(Color(178, 255, 255, 255), 1.0f);
    graphics.FillPath(&glass, &panel);
    graphics.DrawPath(&border, &panel);
    if (g_dockPopupType == DockPopupType::Folder &&
        !g_dockPopupFolderTrail.empty()) {
        DrawText(graphics, L"‹", 10.0f, 8.0f, 30.0f, 28.0f, 19.0f,
                 Color(228, 53, 61, 73), StringAlignmentCenter);
    }
    if (g_dockPopupTitleEditing) {
        // 原地编辑时，标题位置画成一块浅色输入底板，真实输入框盖在上面
        GraphicsPath field;
        AddRoundRect(field, 14.0f, 4.0f, static_cast<REAL>(width - 28), 34.0f, 10.0f);
        SolidBrush fieldBrush(Color(255, 246, 244, 247));
        graphics.FillPath(&fieldBrush, &field);
    } else {
        DrawText(graphics, g_dockPopupTitle, 18.0f, 9.0f,
                 static_cast<REAL>(width - 36), 27.0f, 17.0f,
                 Color(242, 37, 39, 46), StringAlignmentCenter);
    }

    g_dockPopupEntryRects.assign(g_dockPopupEntries.size(), RECT{});
    const size_t first = static_cast<size_t>(g_dockPopupPage * DockPopupPageSize());
    const size_t last = std::min(g_dockPopupEntries.size(), first + DockPopupPageSize());
    if (g_dockPopupType == DockPopupType::Folder) {
        for (size_t index = first; index < last; ++index) {
            const int local = static_cast<int>(index - first);
            const int column = local % 3;
            const int row = local / 3;
            const REAL cellX = 14.0f + static_cast<REAL>(column) * 96.0f;
            const REAL cellY = 44.0f + static_cast<REAL>(row) * 82.0f;
            g_dockPopupEntryRects[index] = RECT{
                static_cast<LONG>(cellX), static_cast<LONG>(cellY),
                static_cast<LONG>(cellX + 90.0f), static_cast<LONG>(cellY + 80.0f) };
            if (static_cast<int>(index) == g_dockPopupHoverIndex) {
                GraphicsPath hover;
                AddRoundRect(hover, cellX + 5.0f, cellY + 1.0f, 80.0f, 78.0f, 17.0f);
                SolidBrush hoverFill(Color(66, 255, 255, 255));
                graphics.FillPath(&hoverFill, &hover);
            }
            const REAL iconX = cellX + 18.0f;
            const REAL iconY = cellY + 2.0f;
            // 文件夹弹层里的图标直接画在玻璃上，不加白色底板（原生图标自带圆角与透明像素）
            DrawPopupBitmapFit(graphics, g_dockPopupEntries[index].icon,
                RectF(iconX, iconY, 54.0f, 54.0f));
            DrawText(graphics, g_dockPopupEntries[index].name,
                cellX + 2.0f, cellY + 57.0f, 86.0f, 22.0f, 10.5f,
                Color(228, 48, 47, 53), StringAlignmentCenter);
        }
    } else {
        for (size_t index = first; index < last; ++index) {
            const int local = static_cast<int>(index - first);
            const int column = local % 3;
            const int row = local / 3;
            const REAL cellX = 10.0f + static_cast<REAL>(column) * 176.0f;
            const REAL cellY = 45.0f + static_cast<REAL>(row) * 130.0f;
            g_dockPopupEntryRects[index] = RECT{
                static_cast<LONG>(cellX), static_cast<LONG>(cellY),
                static_cast<LONG>(cellX + 172.0f), static_cast<LONG>(cellY + 126.0f) };
            if (static_cast<int>(index) == g_dockPopupHoverIndex) {
                GraphicsPath hover;
                AddRoundRect(hover, cellX, cellY, 172.0f, 126.0f, 13.0f);
                SolidBrush hoverFill(Color(68, 255, 255, 255));
                graphics.FillPath(&hoverFill, &hover);
            }
            GraphicsPath thumbnailFrame;
            AddRoundRect(thumbnailFrame, cellX + 11.0f, cellY + 3.0f,
                         150.0f, 82.0f, 5.0f);
            SolidBrush frameFill(Color(225, 253, 252, 251));
            Pen frameEdge(Color(104, 89, 88, 96), 1.0f);
            graphics.FillPath(&frameFill, &thumbnailFrame);
            DrawPopupBitmapFit(graphics, g_dockPopupEntries[index].icon,
                RectF(cellX + 15.0f, cellY + 7.0f, 142.0f, 74.0f));
            graphics.DrawPath(&frameEdge, &thumbnailFrame);
            DrawText(graphics, g_dockPopupEntries[index].name,
                cellX + 5.0f, cellY + 89.0f, 162.0f, 27.0f, 11.0f,
                Color(235, 45, 44, 51), StringAlignmentCenter);
        }
    }

    g_dockPopupFooterRect = RECT{ 0, bodyHeight - 34, width, bodyHeight };
    if (g_dockPopupType == DockPopupType::Stack) {
        const int pageCount = std::max(1, static_cast<int>(
            (g_dockPopupEntries.size() + 5) / 6));
        DrawText(graphics, L"‹", 12.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 18.0f, Color(225, 63, 65, 73), StringAlignmentCenter);
        DrawText(graphics, std::to_wstring(g_dockPopupPage + 1) + L" / " +
                 std::to_wstring(pageCount), 43.0f, static_cast<REAL>(bodyHeight - 32),
                 56.0f, 28.0f, 10.0f, Color(207, 73, 74, 81), StringAlignmentCenter);
        DrawText(graphics, L"›", 100.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 18.0f, Color(225, 63, 65, 73), StringAlignmentCenter);
        g_dockPopupMoreRect = RECT{ width - 184, bodyHeight - 32, width - 10, bodyHeight - 4 };
        if (g_dockPopupOpenDownloadsHover) {
            GraphicsPath more;
            AddRoundRect(more, static_cast<REAL>(g_dockPopupMoreRect.left),
                static_cast<REAL>(g_dockPopupMoreRect.top),
                static_cast<REAL>(g_dockPopupMoreRect.right - g_dockPopupMoreRect.left),
                static_cast<REAL>(g_dockPopupMoreRect.bottom - g_dockPopupMoreRect.top), 9.0f);
            SolidBrush moreFill(Color(62, 255, 255, 255));
            graphics.FillPath(&moreFill, &more);
        }
        DrawText(graphics, L"在下载文件夹中显示", static_cast<REAL>(g_dockPopupMoreRect.left),
                 static_cast<REAL>(g_dockPopupMoreRect.top),
                 static_cast<REAL>(g_dockPopupMoreRect.right - g_dockPopupMoreRect.left),
                 static_cast<REAL>(g_dockPopupMoreRect.bottom - g_dockPopupMoreRect.top),
                 10.0f, Color(232, 55, 75, 109), StringAlignmentCenter);
    } else {
        const int pageCount = std::max(1, static_cast<int>(
            (g_dockPopupEntries.size() + 8) / 9));
        DrawText(graphics, L"‹", 101.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 17.0f, Color(220, 63, 65, 73), StringAlignmentCenter);
        DrawText(graphics, std::to_wstring(g_dockPopupPage + 1) + L" / " +
                 std::to_wstring(pageCount), 131.0f, static_cast<REAL>(bodyHeight - 32),
                 54.0f, 28.0f, 10.0f, Color(207, 73, 74, 81), StringAlignmentCenter);
        DrawText(graphics, L"›", 185.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 17.0f, Color(220, 63, 65, 73), StringAlignmentCenter);
    }

    if (g_dockPopupType == DockPopupType::Stack && g_dockPopupEntries.empty()) {
        DrawText(graphics, L"下载文件夹为空", 30.0f, 110.0f,
                 static_cast<REAL>(width - 60), 60.0f, 15.0f,
                 Color(192, 73, 74, 81), StringAlignmentCenter);
    }

    BitmapData data{};
    Rect rect(0, 0, physicalWidth, physicalHeight);
    if (canvas.LockBits(&rect, ImageLockModeRead, PixelFormat32bppPARGB, &data) != Ok) return;
    if (g_layeredSurface.Ensure(physicalWidth, physicalHeight)) {
        auto* destination = static_cast<unsigned char*>(g_layeredSurface.bits);
        auto* source = static_cast<unsigned char*>(data.Scan0);
        const int rowBytes = physicalWidth * 4;
        const int destinationStride = g_layeredSurface.width * 4;
        for (int row = 0; row < physicalHeight; ++row) {
            memcpy(destination + row * destinationStride, source + row * data.Stride, rowBytes);
        }
        RECT windowRect{};
        GetWindowRect(window, &windowRect);
        POINT destinationPoint{ windowRect.left, windowRect.top };
        SIZE size{ physicalWidth, physicalHeight };
        POINT sourcePoint{};
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(window, g_layeredSurface.screen, &destinationPoint, &size,
                            g_layeredSurface.memory, &sourcePoint, 0, &blend, ULW_ALPHA);
    }
    canvas.UnlockBits(&data);
}

// 顶部栏内容：只负责绘制，画布与胶囊路径由 Render 提供
void RenderMenuBarContent(Graphics& graphics, int width, int height) {
        DrawWindowsLogo(graphics, 15.0f, 9.0f, 16.0f, Color(238, 36, 126, 245));
        static constexpr wchar_t* labels[] = {
            L"文件", L"编辑", L"查看", L"前往", L"窗口", L"帮助"
        };
        static constexpr REAL starts[] = { 42, 94, 146, 198, 250, 312 };
        static constexpr REAL widths[] = { 52, 52, 52, 52, 62, 52 };
        for (int i = 0; i < 6; ++i) {
            if (i == g_menuBarHoverItem) {
                GraphicsPath highlight;
                AddRoundRect(highlight, starts[i], 4.0f, widths[i] - 3.0f, 26.0f, 9.0f);
                SolidBrush highlightBrush(Color(42, 255, 255, 255));
                graphics.FillPath(&highlightBrush, &highlight);
            }
            DrawText(graphics, labels[i], starts[i] + 7.0f, 1.0f,
                     widths[i] - 14.0f, 30.0f, ui::TextBody,
                     ui::TextPrimary(), StringAlignmentCenter);
        }
        // 右侧状态用同一个字号和圆点分隔；窄屏只留时间，避免和菜单文字挤在一起
        std::wstring status = BatteryText();
        status += L"   ·   " + CurrentDate() + L"   ·   " + CurrentTime();
        if (width < 1200) status = CurrentTime();
        DrawText(graphics, status, static_cast<REAL>(width) - 476.0f, 1.0f, 460.0f, 30.0f,
                 ui::TextBody, ui::TextSecondary(), StringAlignmentFar);
}

// Dock 内容
void RenderDockContent(Graphics& graphics, int width, int height) {
        const REAL separatorX = static_cast<REAL>(DockLeftSectionWidth());
        Pen separator(Color(92, 255, 255, 255), 1.0f);
        graphics.DrawLine(&separator, separatorX, 42.0f,
                          separatorX, static_cast<REAL>(kDockBackgroundY + kDockBackgroundH - 8));

        for (int i = 0; i < static_cast<int>(g_dockItems.size()); ++i) {
            if (g_dockDragging && i == g_dockDragSource) continue;
            const REAL scale = DockItemScale(i);
            const REAL size = static_cast<REAL>(kDockIconSize) * scale;
            const REAL center = DockItemCenter(i);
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
            g_dockDragSource < static_cast<int>(g_dockItems.size())) {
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
        const REAL stackCenter = DockSpecialCenter(DockSpecial::Stack);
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
        if (g_dockHoverX >= DockLeftSectionWidth() &&
            DockSpecialAtX(g_dockHoverX) == DockSpecial::Stack) {
            const RECT iconRect{ static_cast<LONG>(stackCenter - 25),
                static_cast<LONG>(iconY), static_cast<LONG>(stackCenter + 25),
                static_cast<LONG>(iconY + kDockIconSize) };
            GraphicsPath selected;
            AddRoundRect(selected, static_cast<REAL>(iconRect.left),
                         static_cast<REAL>(iconRect.top), 50, 50, 12);
            Pen selectedEdge(Color(84, 255, 255, 255), 1.0f);
            graphics.DrawPath(&selectedEdge, &selected);
        }

        const REAL downloadsCenter = DockSpecialCenter(DockSpecial::Downloads);
        if (g_downloadsIcon) {
            graphics.DrawImage(g_downloadsIcon,
                RectF(downloadsCenter - 23.0f, iconY - 1.0f, 46.0f, 46.0f));
        } else {
            DrawWindowsLogo(graphics, downloadsCenter - 15, iconY + 5, 30,
                            Color(238, 124, 187, 255));
        }
        if (g_dockHoverX >= DockLeftSectionWidth() &&
            DockSpecialAtX(g_dockHoverX) == DockSpecial::Downloads) {
            Pen selectedEdge(Color(84, 255, 255, 255), 1.0f);
            GraphicsPath selected;
            AddRoundRect(selected, downloadsCenter - 25, iconY - 2, 50, 50, 12);
            graphics.DrawPath(&selectedEdge, &selected);
        }

        const REAL recycleCenter = DockSpecialCenter(DockSpecial::RecycleBin);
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

        const int hovered = HoveredDockIndex();
        if (hovered >= 0) {
            DrawDockTooltip(graphics, DockItemCenter(hovered), g_dockItems[hovered].name);
        }
        const DockSpecial hoveredSpecial = DockSpecialAtX(g_dockHoverX);
        if (hoveredSpecial != DockSpecial::None) {
            std::wstring name = hoveredSpecial == DockSpecial::Stack ? L"叠放" :
                (hoveredSpecial == DockSpecial::Downloads ? L"下载" : L"回收站");
            DrawDockTooltip(graphics, DockSpecialCenter(hoveredSpecial), name);
        }
        if (g_dockDragging && g_dockDragTarget >= 0) {
            const REAL center = DockItemCenter(g_dockDragTarget);
            GraphicsPath target;
            AddRoundRect(target, center - 25.0f, 4.0f, 50.0f, 50.0f, 12.0f);
            Pen targetBorder(Color(210, 128, 205, 255), 2.0f);
            graphics.DrawPath(&targetBorder, &target);
        }
        if (g_dockDragging && g_dockDragTarget < 0 &&
            g_dockDragX >= 0 && g_dockDragX < DockLeftSectionWidth()) {
            const REAL slotCenter = DockItemCenter(0) +
                std::round((static_cast<REAL>(g_dockDragX) - DockItemCenter(0)) /
                           kDockEntrySpacing) * kDockEntrySpacing;
            Pen insertMark(Color(220, 159, 220, 255), 3.0f);
            graphics.DrawLine(&insertMark, slotCenter, 34.0f, slotCenter, 86.0f);
        }
}

// 灵动岛内容：收起态 / 展开态，以及 Morph 期间的错峰合成
void RenderIslandContent(Graphics& graphics, int width, int height, const GraphicsPath& capsule) {
    if ((!g_expanded && !g_islandAnimating) || IslandMorphProgress() < 0.08f) {
        // 收起态只留 Wi-Fi 上下行：箭头固定在单元格左端，数值右对齐在等宽单元格里，
        // 速率位数变化时整行不会左右抖动；未连接 Wi-Fi 时退化为单行居中提示。
        if (!g_hasWifiAdapter) {
            DrawText(graphics, L"Wi-Fi 未连接", 16.0f, 0.0f,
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
                 Color(252, 250, 250, 252), StringAlignmentNear, true);
        DrawText(graphics, CurrentDate() + L"  " + CurrentTime(), 240, 3, 208, 30, 11.5f,
                 Color(158, 226, 232, 242), StringAlignmentFar);

        // 分段控件：三等分铺满内容宽度，消除右侧空白；选中段只提亮，不再用蓝色药丸
        static constexpr wchar_t* tabs[] = { L"总览", L"剪贴板", L"临时文件" };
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
                     selected ? Color(250, 252, 254, 255) : Color(156, 236, 240, 246),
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
                 98, 80, 248, 22, 13.5f, Color(250, 252, 254, 255),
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
            const std::wstring label = g_tempFiles.empty()
                ? L"临时目录中没有可显示的文件"
                : L"最近更新的临时文件（点击打开）";
            DrawText(graphics, label, 25, 173, 300, 16, 10.5f,
                     Color(148, 255, 255, 255), StringAlignmentNear);
            for (size_t i = 0; i < std::min<size_t>(2, g_tempFiles.size()); ++i) {
                DrawText(graphics, g_tempFiles[i], 25, 191 + static_cast<REAL>(i) * 20,
                         392, 18, 10.5f, Color(232, 246, 249, 255), StringAlignmentNear);
            }
            DrawPillButton(graphics, 318.0f, 234.0f, 118.0f, 26.0f, L"打开临时文件夹");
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
    Bitmap canvas(physicalWidth, physicalHeight, PixelFormat32bppPARGB);
    Graphics graphics(&canvas);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    // Layered windows use alpha blending; ClearType would add colored subpixel fringes.
    // Keep text at its native pixel size throughout the Morph animation.
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.Clear(Color(0, 0, 0, 0));
    // 缩放后所有布局代码仍按 96dpi 的逻辑坐标书写
    if (g_uiScale != 1.0f) graphics.ScaleTransform(g_uiScale, g_uiScale);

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

    BitmapData data{};
    Rect rect(0, 0, physicalWidth, physicalHeight);
    if (canvas.LockBits(&rect, ImageLockModeRead, PixelFormat32bppPARGB, &data) != Ok) return;

    if (g_layeredSurface.Ensure(physicalWidth, physicalHeight)) {
        auto* destination = static_cast<unsigned char*>(g_layeredSurface.bits);
        auto* source = static_cast<unsigned char*>(data.Scan0);
        const int rowBytes = physicalWidth * 4;
        const int destinationStride = g_layeredSurface.width * 4;
        for (int row = 0; row < physicalHeight; ++row) {
            memcpy(destination + row * destinationStride, source + row * data.Stride, rowBytes);
        }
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
    canvas.UnlockBits(&data);
}

void CloseAllWindows() {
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
    dialog.lpstrFilter =
        L"应用程序 (*.exe;*.lnk)\0*.exe;*.lnk\0"
        L"所有文件 (*.*)\0*.*\0\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = static_cast<DWORD>(std::size(file));
    dialog.lpstrTitle = L"选择要添加到 Dock 的应用";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                   OFN_EXPLORER | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog) ? std::wstring(file) : L"";
}

void AddDockApplication(HWND owner) {
    const std::wstring path = PickApplicationFile(owner);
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
    if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".lnk") == 0) {
        name.resize(name.size() - 4);
    }

    const wchar_t glyph = name.empty() ? L'A' : name.front();
    g_dockItems.push_back({
        name, path, path, Color(255, 67, 126, 180), glyph
    });
    ReloadDockIcons();
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
}

void RemoveDockApplication(int index) {
    if (index < 0 || index >= static_cast<int>(g_dockItems.size())) return;
    g_dockItems.erase(g_dockItems.begin() + index);
    g_dockHoverX = -1;
    ReloadDockIcons();
    SaveDockItems();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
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

std::wstring PromptFolderName(HWND owner, const std::wstring& current) {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool classReady = false;
    if (!classReady) {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = TextInputProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = L"MacIslandTextInput";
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
    g_inputWindow = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"MacIslandTextInput",
                                   L"重命名文件夹", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                                   x, y, dialogWidth, dialogHeight, owner, nullptr, instance,
                                   nullptr);
    if (!g_inputWindow) return current;

    const HFONT uiFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HWND label = CreateWindowExW(0, L"STATIC", L"文件夹名称", WS_CHILD | WS_VISIBLE,
                                 ScalePx(20), ScalePx(12), ScalePx(200), ScalePx(18),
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
        SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(g_inputEdit, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(okButton, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(cancelButton, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
    }
    SendMessageW(g_inputEdit, EM_SETLIMITTEXT, 32, 0);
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
    return g_inputAccepted ? g_inputText : current;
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
    if (dockMenu) {
        AppendMenuW(menu, MF_STRING, kAddDockApp, L"添加应用到 Dock...");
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
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"退出 MacIsland");
    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(owner);
    const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                         cursor.x, cursor.y, 0, owner, nullptr);
    DestroyMenu(menu);
    switch (selected) {
    case kAddDockApp:
        AddDockApplication(owner);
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
    case kMenuExit:
        PostMessageW(g_window, WM_APP_EXIT, 0, 0);
        return;
    default:
        return;
    }
    SaveSettings();
    ApplySettings();
}

void ActivateDockEntry(HWND owner, int index) {
    if (index < 0 || index >= static_cast<int>(g_dockItems.size())) return;
    if (g_dockItems[index].type == DockEntryType::Folder) {
        OpenDockFolderPopup(index, static_cast<int>(DockItemCenter(index)));
    } else {
        ShellExecuteW(owner, L"open", g_dockItems[index].command.c_str(),
                      nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void ActivateDockSpecial(HWND owner, DockSpecial special) {
    switch (special) {
    case DockSpecial::Stack: OpenDockStackPopup(); break;
    case DockSpecial::Downloads:
        if (!g_downloadsPath.empty()) {
            ShellExecuteW(owner, L"open", g_downloadsPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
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
    g_dockButtonHeld = false;
    if (GetCapture() == g_dock) ReleaseCapture();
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
    case WM_MOUSEMOVE:
        if (window == g_dockPopup) {
            const int x = UnscalePx(GET_X_LPARAM(lParam));
            const int y = UnscalePx(GET_Y_LPARAM(lParam));
            int hovered = -1;
            for (size_t index = 0; index < g_dockPopupEntryRects.size(); ++index) {
                if (PtInRect(&g_dockPopupEntryRects[index], POINT{ x, y })) {
                    hovered = static_cast<int>(index);
                    break;
                }
            }
            const bool openDownloadsHover = g_dockPopupType == DockPopupType::Stack &&
                PtInRect(&g_dockPopupMoreRect, POINT{ x, y });
            if (hovered != g_dockPopupHoverIndex ||
                openDownloadsHover != g_dockPopupOpenDownloadsHover) {
                g_dockPopupHoverIndex = hovered;
                g_dockPopupOpenDownloadsHover = openDownloadsHover;
                RenderDockPopup(g_dockPopup);
            }
            TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, window, 0 };
            TrackMouseEvent(&tracking);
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
    case WM_MOUSELEAVE:
        if (window == g_dockPopup) {
            g_dockPopupHoverIndex = -1;
            g_dockPopupOpenDownloadsHover = false;
            RenderDockPopup(g_dockPopup);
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
        if (window == g_dock && wParam == kDockPopupPollTimerId && g_dockPopup) {
            POINT cursor{};
            RECT popupRect{};
            RECT dockRect{};
            GetCursorPos(&cursor);
            GetWindowRect(g_dockPopup, &popupRect);
            GetWindowRect(g_dock, &dockRect);
            if (!PtInRect(&popupRect, cursor) && !PtInRect(&dockRect, cursor)) {
                CloseDockPopup();
            }
            return 0;
        }
        if (window == g_dock && wParam == kDockDragPollTimerId && g_dockDragging) {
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
                g_dockDragSource = g_dockPressedIndex;
                g_dockDragTarget = -1;
                g_dockDragX = cursor.x;
                g_dockDragY = cursor.y;
                g_dockHoverX = cursor.x;
                SetTimer(g_dock, kDockDragPollTimerId, kDockDragPollMs, nullptr);
                SetCapture(g_dock);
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
        UpdateSystemStats();
        if (g_expanded && GetTickCount64() - g_lastTempUpdate >= 60000) {
            RefreshTempFiles();
            if (g_islandPage == IslandPage::TempFiles) Render(g_window, WindowKind::Island);
        }
        if (!g_mediaBusy && GetTickCount64() - g_lastMediaUpdate >= 1200) {
            g_mediaBusy = true;
            g_lastMediaUpdate = GetTickCount64();
            UpdateMediaAsync();
        }
        if (!g_weatherBusy && GetTickCount64() - g_lastWeatherUpdate >= 15 * 60 * 1000) {
            g_lastWeatherUpdate = GetTickCount64();
            FetchWeatherAsync();
        }
        Render(g_window, WindowKind::Island);
        Render(g_menuBar, WindowKind::MenuBar);
        Render(g_dock, WindowKind::Dock);
        return 0;
    case WM_LBUTTONDOWN:
        if (window == g_dock) {
            CloseDockPopup();
            const int x = UnscalePx(GET_X_LPARAM(lParam));
            const int y = UnscalePx(GET_Y_LPARAM(lParam));
            g_dockPressedIndex = y >= 20 && y <= kDockH - 3 ? DockEntryAtX(x) : -1;
            g_dockButtonHeld = true;
            g_dockPressPoint = POINT{ x, y };
            g_dockDragging = false;
            g_dockDragSource = -1;
            g_dockDragTarget = -1;
            if (g_dockPressedIndex >= 0) {
                SetTimer(g_dock, kDockLongPressTimerId, kDockLongPressDelayMs, nullptr);
                SetCapture(g_dock);
            }
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (window == g_dockPopup) {
            HandleDockPopupClick(UnscalePx(GET_X_LPARAM(lParam)),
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
                    if (g_islandPage == IslandPage::TempFiles) RefreshTempFiles();
                    Render(window, WindowKind::Island);
                }
            } else if (y >= 86 && y <= 151 && x >= 342 && x <= 448) {
                const int command = x < 378 ? 0 : (x < 414 ? 1 : 2);
                SendMediaCommandAsync(command);
            } else if (g_islandPage == IslandPage::Clipboard && y >= 230 && x >= 326) {
                CopyClipboardText();
            } else if (g_islandPage == IslandPage::TempFiles && y >= 186 && y < 230 && !g_tempFiles.empty()) {
                const size_t index = std::min<size_t>(g_tempFiles.size() - 1,
                    static_cast<size_t>((y - 186) / 20));
                const std::wstring path = TempDirectory() + g_tempFiles[index];
                ShellExecuteW(window, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            } else if (g_islandPage == IslandPage::TempFiles && y >= 230) {
                const std::wstring directory = TempDirectory();
                ShellExecuteW(window, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        } else if (window == g_dock) {
            g_dockButtonHeld = false;
            KillTimer(g_dock, kDockLongPressTimerId);
            const int x = UnscalePx(GET_X_LPARAM(lParam));
            const int y = UnscalePx(GET_Y_LPARAM(lParam));
            if (g_dockDragging) {
                FinishDockDrag(x);
            } else if (g_dockPressedIndex >= 0 &&
                       DockEntryAtX(x) == g_dockPressedIndex && y >= 20 && y <= kDockH - 3) {
                ActivateDockEntry(window, g_dockPressedIndex);
            } else if (y >= 20 && y <= kDockH - 3) {
                ActivateDockSpecial(window, DockSpecialAtX(x));
            }
            ResetDockDragState();
            Render(g_dock, WindowKind::Dock);
            if (g_pendingFolderRename >= 0 &&
                g_pendingFolderRename < static_cast<int>(g_dockItems.size())) {
                const int index = g_pendingFolderRename;
                g_pendingFolderRename = -1;
                const std::wstring renamed = PromptFolderName(window, g_dockItems[index].name);
                if (!renamed.empty() && renamed != g_dockItems[index].name) {
                    g_dockItems[index].name = renamed;
                    SaveDockItems();
                }
                Render(g_dock, WindowKind::Dock);
            }
        }
        return 0;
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
        if (g_mediaPlaying && !g_mediaWasPlaying && !g_islandPageChangedByUser) {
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
        return 0;
    case WM_CLOSE:
        g_shuttingDown = true;
        CloseAllWindows();
        return 0;
    case WM_CAPTURECHANGED:
        if (window == g_dock) {
            if (!g_dockButtonHeld && g_dockDragging) {
                POINT cursor{};
                GetCursorPos(&cursor);
                ScreenToClient(g_dock, &cursor);
                cursor.x = UnscalePx(cursor.x);
                cursor.y = UnscalePx(cursor.y);
                UpdateDockDragPosition(cursor.x, cursor.y);
                FinishDockDrag(cursor.x);
                ResetDockDragState();
                Render(g_dock, WindowKind::Dock);
            } else if (!g_dockButtonHeld) {
                ResetDockDragState();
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
        if (window == g_dockPopup) {
            g_dockPopup = nullptr;
            KillTimer(g_dock, kDockPopupPollTimerId);
            ReleaseDockPopupIcons();
            g_dockPopupEntries.clear();
            g_dockPopupType = DockPopupType::None;
        }
        if (!g_window && !g_menuBar && !g_dock) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const UINT systemDpi = GetDpiForSystem();
    g_uiDpi = systemDpi ? systemDpi : 96;
    g_uiScale = static_cast<REAL>(g_uiDpi) / 96.0f;
    // 调试用：MACISLAND_UI_SCALE 可强制缩放倍数，方便在 100% 的屏幕上验证高 DPI 布局
    wchar_t scaleOverride[32]{};
    if (GetEnvironmentVariableW(L"MACISLAND_UI_SCALE", scaleOverride, 32) > 0) {
        const double value = _wtof(scaleOverride);
        if (value >= 0.5 && value <= 4.0) g_uiScale = static_cast<REAL>(value);
    }
    LoadSettings();
    LoadDockItems();

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 3;
    GdiplusStartupInput gdiplusInput{};
    if (GdiplusStartup(&g_gdiplusToken, &gdiplusInput, nullptr) != Ok) {
        CoUninitialize();
        return 1;
    }
    LoadDockIcons();

    const wchar_t* className = L"MacIslandNativeWindow";
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.lpszClassName = className;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&windowClass);

    const DWORD windowStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    g_menuBar = CreateWindowExW(windowStyle, className, L"MacIsland Menu Bar",
        WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN), kMenuBarH, nullptr, nullptr, instance,
        reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::MenuBar)));
    g_dock = CreateWindowExW(windowStyle, className, L"MacIsland Dock", WS_POPUP,
        0, 0, DockWidth(), kDockH, nullptr, nullptr, instance,
        reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::Dock)));
    g_window = CreateWindowExW(windowStyle, className, L"MacIsland Island", WS_POPUP,
        0, 0, kCollapsedW, kCollapsedH, nullptr, nullptr, instance,
        reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::Island)));
    if (!g_window || !g_menuBar || !g_dock) {
        CloseAllWindows();
        g_textCache.Clear();
        g_layeredSurface.Release();
        GdiplusShutdown(g_gdiplusToken);
        return 2;
    }

    UpdateWindowPosition(g_menuBar, WindowKind::MenuBar);
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    UpdateWindowPosition(g_window, WindowKind::Island);
    UpdateClipboardText();
    RefreshTempFiles();
    FetchWeatherAsync();
    g_mediaBusy = true;
    g_lastMediaUpdate = GetTickCount64();
    UpdateMediaAsync();
    Render(g_menuBar, WindowKind::MenuBar);
    Render(g_dock, WindowKind::Dock);
    Render(g_window, WindowKind::Island);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    ReleaseDockIcons();
    g_textCache.Clear();
    g_layeredSurface.Release();
    GdiplusShutdown(g_gdiplusToken);
    CoUninitialize();
    return static_cast<int>(message.wParam);
}
