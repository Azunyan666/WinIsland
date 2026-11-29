#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "icons.h"


#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <objidl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <commoncontrols.h>

#include <algorithm>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uuid.lib")

using namespace Gdiplus;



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

// Shell 的 jumbo 图标列表固定返回 256×256 画布。对只提供 48px 资源的程序
// （例如无畏契约的启动器），系统会把小图标塞进画布左上角，画布其余部分全透明。
// 整张画布缩放会让图标在 Dock 里只剩正常大小的五分之一，这里先按 alpha 找出
// 真正的图标区域，再取一个以内容为中心的正方形作为绘制源。
RectF DockIconSourceRect(Bitmap* source) {
    const REAL width = static_cast<REAL>(source->GetWidth());
    const REAL height = static_cast<REAL>(source->GetHeight());
    const RectF full(0.0f, 0.0f, width, height);
    const PixelFormat format = source->GetPixelFormat();
    if (format != PixelFormat32bppPARGB && format != PixelFormat32bppARGB) return full;

    const int pixelWidth = static_cast<int>(width);
    const int pixelHeight = static_cast<int>(height);
    BitmapData data{};
    Rect bounds(0, 0, pixelWidth, pixelHeight);
    if (source->LockBits(&bounds, ImageLockModeRead, format, &data) != Ok) return full;

    int left = pixelWidth;
    int top = pixelHeight;
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < pixelHeight; ++y) {
        const auto* row = reinterpret_cast<const DWORD*>(
            static_cast<const BYTE*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride);
        for (int x = 0; x < pixelWidth; ++x) {
            if ((row[x] >> 24) <= 8) continue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    source->UnlockBits(&data);
    if (right < left || bottom < top) return full;

    const int contentWidth = right - left + 1;
    const int contentHeight = bottom - top + 1;
    // 已经铺满画布（边缘只有抗锯齿的一像素）时不必裁剪
    if (contentWidth >= pixelWidth - 1 && contentHeight >= pixelHeight - 1) return full;

    const int side = std::min(std::max(contentWidth, contentHeight),
                              std::min(pixelWidth, pixelHeight));
    REAL x = static_cast<REAL>((left + right + 1 - side) / 2);
    REAL y = static_cast<REAL>((top + bottom + 1 - side) / 2);
    x = std::clamp(x, 0.0f, static_cast<REAL>(pixelWidth - side));
    y = std::clamp(y, 0.0f, static_cast<REAL>(pixelHeight - side));
    return RectF(x, y, static_cast<REAL>(side), static_cast<REAL>(side));
}

Bitmap* CacheDockIcon(Bitmap* source) {
    if (!source || source->GetLastStatus() != Ok) return nullptr;

    Bitmap* cached = new Bitmap(kDockIconCacheSize, kDockIconCacheSize,
                                PixelFormat32bppPARGB);
    if (!cached || cached->GetLastStatus() != Ok) {
        delete cached;
        return nullptr;
    }

    const RectF sourceRect = DockIconSourceRect(source);
    Graphics graphics(cached);
    graphics.Clear(Color(0, 0, 0, 0));
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    const Status drawStatus = graphics.DrawImage(source,
        RectF(0.0f, 0.0f, static_cast<REAL>(kDockIconCacheSize),
              static_cast<REAL>(kDockIconCacheSize)),
        sourceRect.X, sourceRect.Y, sourceRect.Width, sourceRect.Height, UnitPixel);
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



Bitmap* LoadShellIconBitmap(const std::wstring& path, bool parsingName) {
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
    // 打包应用（shell:AppsFolder\<AUMID>）没有可访问的文件路径，
    // 只能按 shell 命名空间解析，图标由 shell 直接给出。
    if (path.rfind(L"shell:", 0) == 0) return LoadShellIconBitmap(path, true);
    const bool shortcut =
        path.size() > 4 && _wcsicmp(path.c_str() + path.size() - 4, L".lnk") == 0;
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
    // 快捷方式自带自定义图标（IconLocation 可能指向别的程序或另一个图标索引，
    // 例如无畏契约），直接读 .lnk 才能和桌面显示一致；解析目标程序会丢掉这层信息。
    // 系统图标列表本身不叠加左下角的快捷方式箭头。
    if (shortcut) {
        if (Bitmap* icon = LoadShellIconBitmap(path)) return icon;
        const std::wstring target = ResolveShortcutTarget(path);
        if (target.empty()) return nullptr;
        return LoadShellIconBitmap(target);
    }
    return LoadShellIconBitmap(path);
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
