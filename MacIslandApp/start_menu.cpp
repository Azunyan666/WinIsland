#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00

#include "start_menu.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <propkey.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <iterator>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "advapi32.lib")

namespace {

bool EndsWithShortcut(const std::wstring& path) {
    if (path.size() <= 4) return false;
    const wchar_t* extension = path.c_str() + path.size() - 4;
    return _wcsicmp(extension, L".lnk") == 0 || _wcsicmp(extension, L".url") == 0;
}

bool StartsWithLower(const std::wstring& lower, const wchar_t* prefix) {
    return lower.rfind(prefix, 0) == 0;
}

bool EndsWithLower(const std::wstring& lower, const wchar_t* suffix) {
    const size_t length = wcslen(suffix);
    return lower.size() >= length &&
           lower.compare(lower.size() - length, length, suffix) == 0;
}

bool ContainsLower(const std::wstring& lower, const wchar_t* needle) {
    return lower.find(needle) != std::wstring::npos;
}

bool EndsWithText(const std::wstring& text, const wchar_t* suffix) {
    const size_t length = wcslen(suffix);
    return text.size() >= length &&
           text.compare(text.size() - length, length, suffix) == 0;
}

// 开始菜单里混着大量「不是应用」的入口：安装/卸载/驱动工具、帮助文档、
// 发行说明、网站快捷方式和示例目录。用户在「添加应用」里只会看到能直接
// 启动的程序，这些辅助入口不参与挑选（仍可从开始菜单本身打开）。
bool IsNonAppEntry(const std::wstring& name) {
    std::wstring lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), towlower);

    // “修复或卸载…”“…卸载程序”里的“卸载”可能在名称中间
    if (name.find(L"卸载") != std::wstring::npos) return true;
    if (StartsWithLower(lower, L"install ") || StartsWithLower(lower, L"uninstall") ||
        ContainsLower(lower, L"uninstall") || ContainsLower(lower, L" installer")) {
        return true;
    }
    if (StartsWithLower(lower, L"setup ") || StartsWithLower(lower, L"activate")) {
        return true;
    }

    // 帮助 / 文档 / 发行说明
    if (lower == L"help" || EndsWithLower(lower, L" help") ||
        EndsWithLower(lower, L"readme") || EndsWithLower(lower, L"changelog")) {
        return true;
    }
    if (ContainsLower(lower, L"documentation") || ContainsLower(lower, L"release notes") ||
        ContainsLower(lower, L"what is new") || ContainsLower(lower, L"faq") ||
        ContainsLower(lower, L"manual") || ContainsLower(lower, L"user guide") ||
        ContainsLower(lower, L"quickstart guide") ||
        ContainsLower(lower, L"installation guide") ||
        ContainsLower(lower, L"getting started") ||
        ContainsLower(lower, L"migration guide") ||
        StartsWithLower(lower, L"migration from ")) {
        return true;
    }
    // “Python 3.12 Module Docs (64-bit)”这类文档入口会沿用主程序图标，
    // 名称里带 module docs 的都不是应用本身，后缀可能还跟着版本号。
    if (ContainsLower(lower, L"module docs") || EndsWithLower(lower, L" docs")) {
        return true;
    }
    // “Power Automate Troubleshooter”之类的诊断辅助入口
    if (EndsWithLower(lower, L"troubleshooter")) return true;
    if (EndsWithText(name, L"参考文档") || EndsWithText(name, L"使用必读")) return true;
    if (lower == L"welcome") return true;

    // 网站 / 目录 / 示例
    if (EndsWithLower(lower, L" website") || EndsWithText(name, L"网站") ||
        EndsWithLower(lower, L" home page") || EndsWithLower(lower, L" support center")) {
        return true;
    }
    if (EndsWithText(name, L"日志目录") || EndsWithLower(lower, L"program directory")) {
        return true;
    }
    if (StartsWithLower(lower, L"samples for ") || StartsWithLower(lower, L"tools for ")) {
        return true;
    }
    if (_wcsnicmp(name.c_str(), L"发送至", 3) == 0) return true;

    // 快捷方式直接指向文档 / 源码时，显示名会带扩展名
    static const wchar_t* const kDocumentExtensions[] = {
        L".pdf", L".chm", L".html", L".htm", L".txt", L".cpp", L".h",
        L".doc", L".docx", L".rtf", L".md",
    };
    for (const wchar_t* extension : kDocumentExtensions) {
        if (EndsWithLower(lower, extension)) return true;
    }
    return false;
}

std::wstring ShortcutDisplayName(const std::wstring& path) {
    SHFILEINFOW info{};
    if (SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_DISPLAYNAME) &&
        info.szDisplayName[0] != L'\0') {
        std::wstring name = info.szDisplayName;
        if (EndsWithShortcut(name)) name.resize(name.size() - 4);
        return name;
    }
    const size_t slash = path.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
    if (EndsWithShortcut(name)) name.resize(name.size() - 4);
    return name;
}

std::wstring ExpandPath(std::wstring value) {
    while (!value.empty() && (value.front() == L'"' || value.front() == L' ')) {
        value.erase(value.begin());
    }
    while (!value.empty() && (value.back() == L'"' || value.back() == L' ')) {
        value.pop_back();
    }
    if (value.empty() || value.front() != L'%') return value;
    wchar_t buffer[2048] = {};
    const DWORD length = ExpandEnvironmentStringsW(value.c_str(), buffer, 2048);
    if (length > 0 && length <= 2048) return buffer;
    return value;
}

// 图标位置形如 "%windir%\system32\imageres.dll,-27"，只取文件名部分判断资源是否存在
std::wstring IconFilePath(std::wstring location) {
    const size_t comma = location.find_last_of(L',');
    if (comma != std::wstring::npos) {
        const std::wstring index = location.substr(comma + 1);
        const bool numeric = !index.empty() &&
            index.find_first_not_of(L"-0123456789") == std::wstring::npos;
        if (numeric) location.resize(comma);
    }
    return ExpandPath(location);
}

bool FileExists(const std::wstring& path) {
    return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring LowerCopy(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), towlower);
    return value;
}

// 开始菜单里大量入口是失效的快捷方式：目标程序已卸载 / 移动，图标文件也
// 跟着不存在，Windows 只能画成白页或通用窗口图标。这类入口无法启动，
// 也不能给出应用图标，直接不出现在挑选列表里。target 为空但图标资源还在的
// 入口（控制面板、运行）是 shell 命名空间命令，仍然可用，保留。
bool ShortcutUsable(const std::wstring& target, const std::wstring& arguments,
                    const std::wstring& iconFile, bool isUrl, bool brokenIcon) {
    if (isUrl) {
        // .url（Steam 游戏等）没有可执行目标，只能靠图标文件判断是否有效
        return !iconFile.empty();
    }
    // 指定的图标文件已经不在，列表里只会显示白页图标
    if (brokenIcon) return false;
    const DWORD attributes = target.empty()
        ? INVALID_FILE_ATTRIBUTES
        : GetFileAttributesW(target.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        if (attributes & FILE_ATTRIBUTE_DIRECTORY) return false;  // 文件夹入口
        const std::wstring lowerTarget = LowerCopy(target);
        static const wchar_t* const kDataExtensions[] = {
            L".reg", L".ico", L".dll", L".txt", L".pdf", L".chm",
            L".html", L".htm", L".md", L".doc", L".docx",
        };
        for (const wchar_t* extension : kDataExtensions) {
            if (EndsWithLower(lowerTarget, extension)) return false;
        }
        // explorer.exe 带参数时是在打开某个目录，不是启动应用
        if (EndsWithLower(lowerTarget, L"\\explorer.exe") && !arguments.empty()) return false;
        return true;
    }
    // 快捷方式写明了目标却找不到，说明程序已卸载或移动，点击也不会启动
    if (!target.empty()) return false;
    // 没有目标、但图标资源还在的是 shell 命名空间命令（控制面板、运行），保留
    return !iconFile.empty();
}

struct ShortcutInfo {
    std::wstring target;
    std::wstring arguments;
    std::wstring iconFile;
    // 快捷方式指定了图标文件、但文件已经不存在：Windows 只会画白页图标
    bool brokenIcon = false;
};

struct CollectedApp {
    StartMenuApp app;
    // 同一个程序在开始菜单里可能出现两次（例如 Multisim 14.0 与
    // NI Multisim 14.0 指向同一个 exe），目标 + 参数相同就只留一个入口。
    std::wstring dedupeKey;
    bool keep = true;
};

ShortcutInfo ReadShortcut(const std::wstring& path) {
    ShortcutInfo info;
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))) ||
        !link) {
        return info;
    }
    IPersistFile* file = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file))) && file) {
        if (SUCCEEDED(file->Load(path.c_str(), STGM_READ))) {
            wchar_t target[2048] = {};
            WIN32_FIND_DATAW findData{};
            if (SUCCEEDED(link->GetPath(target, 2048, &findData, 0))) {
                info.target = ExpandPath(target);
            }
            wchar_t arguments[2048] = {};
            if (SUCCEEDED(link->GetArguments(arguments, 2048))) {
                info.arguments = arguments;
            }
            wchar_t icon[2048] = {};
            int iconIndex = 0;
            if (SUCCEEDED(link->GetIconLocation(icon, 2048, &iconIndex))) {
                const std::wstring candidate = IconFilePath(icon);
                if (!candidate.empty()) {
                    if (FileExists(candidate)) {
                        info.iconFile = candidate;
                    } else {
                        info.brokenIcon = true;
                    }
                }
            }
        }
        file->Release();
    }
    link->Release();
    return info;
}

ShortcutInfo ReadInternetShortcut(const std::wstring& path) {
    ShortcutInfo info;
    wchar_t buffer[2048] = {};
    GetPrivateProfileStringW(L"InternetShortcut", L"IconFile", L"", buffer, 2048,
                             path.c_str());
    const std::wstring candidate = IconFilePath(buffer);
    if (FileExists(candidate)) info.iconFile = candidate;
    GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", buffer, 2048, path.c_str());
    info.target = buffer;
    return info;
}

void CollectShortcuts(const std::wstring& directory, int depth,
                      std::vector<CollectedApp>& apps) {
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
        if (data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
        const std::wstring path = directory + L"\\" + data.cFileName;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // 开始菜单通常只有两层；再深一层用于个别按厂商分组的目录
            if (depth > 0) CollectShortcuts(path, depth - 1, apps);
            continue;
        }
        if (!EndsWithShortcut(path)) continue;
        StartMenuApp app;
        app.name = ShortcutDisplayName(path);
        if (app.name.empty() || IsNonAppEntry(app.name)) continue;
        const bool isUrl = _wcsicmp(path.c_str() + path.size() - 4, L".url") == 0;
        const ShortcutInfo info = isUrl ? ReadInternetShortcut(path) : ReadShortcut(path);
        if (!ShortcutUsable(info.target, info.arguments, info.iconFile, isUrl,
                            info.brokenIcon)) {
            continue;
        }
        app.command = path;
        app.icon = path;
        CollectedApp collected;
        collected.app = std::move(app);
        if (!isUrl && !info.target.empty() && FileExists(info.target)) {
            collected.dedupeKey = LowerCopy(info.target) + L"|" + LowerCopy(info.arguments);
        }
        apps.push_back(std::move(collected));
    } while (FindNextFileW(find, &data));
    FindClose(find);
}

// ---------------------------------------------------------------- 米哈游启动器游戏
// 米哈游启动器（HoYoPlay / 米哈游启动器）安装游戏时只登记安装信息，不会在
// 开始菜单里给每个游戏建快捷方式，所以只按开始菜单枚举时只能看到启动器本身。
// 游戏路径和图标记在 HKCU\Software\miHoYo\HYP\<版本>\<game_biz>，中文名在
// 「应用和功能」的卸载项里（DisplayName），这里把两者拼成可添加的游戏入口。

std::wstring RegistryString(HKEY key, const wchar_t* name) {
    wchar_t buffer[2048]{};
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buffer),
                         &size) != ERROR_SUCCESS) {
        return L"";
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) return L"";
    buffer[std::size(buffer) - 1] = L'\0';
    return ExpandPath(buffer);
}

std::wstring BaseName(std::wstring path) {
    while (!path.empty() && (path.back() == L'\\' || path.back() == L'/')) {
        path.pop_back();
    }
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// 比较游戏目录名和 exe 名时去掉空格、连字符等，只留下小写字母数字
std::wstring NormalizeGameToken(std::wstring text) {
    std::wstring result;
    result.reserve(text.size());
    for (const wchar_t ch : text) {
        if (iswspace(ch) || ch == L'-' || ch == L'_' || ch == L'\'' ||
            ch == L'(' || ch == L')' || ch == L'.') {
            continue;
        }
        result.push_back(towlower(ch));
    }
    return result;
}

// 游戏目录里会混着崩溃上报、更新器、VC 运行库之类的辅助程序，不能当游戏入口
bool LooksLikeHelperExe(const std::wstring& normalized) {
    static const wchar_t* const kHelpers[] = {
        L"unitycrashhandler", L"crashreport", L"crashpad", L"uninst",
        L"installer",          L"setup",       L"updater",  L"update",
        L"helper",             L"worker",      L"safemode", L"launcher",
        L"hyp",                L"vcredist",    L"dxsetup",  L"apm",
    };
    for (const wchar_t* helper : kHelpers) {
        if (normalized.find(helper) != std::wstring::npos) return true;
    }
    return false;
}

// 在游戏目录里找主程序：优先名字与目录名吻合的 exe，否则取最大的一个
std::wstring FindGameExecutable(const std::wstring& directory) {
    if (directory.empty()) return L"";
    std::wstring folder = NormalizeGameToken(BaseName(directory));
    // 「ZenlessZoneZero Game」「Genshin Impact game」这类目录名末尾带 Game
    if (folder.size() > 4 && folder.compare(folder.size() - 4, 4, L"game") == 0) {
        folder.resize(folder.size() - 4);
    }
    if (folder.size() > 2 && folder.compare(folder.size() - 2, 2, L"游戏") == 0) {
        folder.resize(folder.size() - 2);
    }

    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*.exe").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return L"";
    std::wstring matched;
    ULONGLONG matchedSize = 0;
    std::wstring largest;
    ULONGLONG largestSize = 0;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = data.cFileName;
        if (name.size() <= 4) continue;
        name.resize(name.size() - 4);
        const std::wstring token = NormalizeGameToken(name);
        if (token.empty() || LooksLikeHelperExe(token)) continue;
        const ULONGLONG size =
            (static_cast<ULONGLONG>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        if (!folder.empty() &&
            (token == folder || token.find(folder) != std::wstring::npos ||
             folder.find(token) != std::wstring::npos)) {
            if (matched.empty() || size > matchedSize) {
                matched = directory + L"\\" + data.cFileName;
                matchedSize = size;
            }
        }
        if (largest.empty() || size > largestSize) {
            largest = directory + L"\\" + data.cFileName;
            largestSize = size;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return matched.empty() ? largest : matched;
}

// 卸载项键名以 game_biz 开头（如 nap_cn_1_2_xxx），DisplayName 就是游戏中文名
std::wstring ReadGameNameFromUninstall(const std::wstring& biz) {
    static const wchar_t* const kUninstallKeys[] = {
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
        L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
    };
    static const HKEY kRoots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    const std::wstring prefix = LowerCopy(biz) + L"_";
    for (const HKEY root : kRoots) {
        for (const wchar_t* path : kUninstallKeys) {
            HKEY key = nullptr;
            if (RegOpenKeyExW(root, path, 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
            std::wstring found;
            for (DWORD index = 0;; ++index) {
                wchar_t name[256]{};
                DWORD length = 256;
                FILETIME ignored{};
                const LSTATUS status = RegEnumKeyExW(key, index, name, &length, nullptr,
                                                     nullptr, nullptr, &ignored);
                if (status == ERROR_NO_MORE_ITEMS) break;
                if (status != ERROR_SUCCESS) continue;
                if (LowerCopy(name).rfind(prefix, 0) != 0) continue;
                HKEY entry = nullptr;
                if (RegOpenKeyExW(key, name, 0, KEY_READ, &entry) != ERROR_SUCCESS) continue;
                found = RegistryString(entry, L"DisplayName");
                RegCloseKey(entry);
                if (!found.empty()) break;
            }
            RegCloseKey(key);
            if (!found.empty()) return found;
        }
    }
    return L"";
}

void CollectHoYoPlayGames(std::vector<CollectedApp>& apps) {
    static const wchar_t kHoYoKey[] = L"Software\\miHoYo\\HYP";
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kHoYoKey, 0, KEY_READ, &root) != ERROR_SUCCESS) {
        return;
    }
    // 版本号（1_2 等）会随启动器升级变化，逐层枚举而不是写死
    for (DWORD versionIndex = 0;; ++versionIndex) {
        wchar_t version[128]{};
        DWORD versionLength = 128;
        FILETIME ignored{};
        const LSTATUS versionStatus = RegEnumKeyExW(
            root, versionIndex, version, &versionLength, nullptr, nullptr, nullptr,
            &ignored);
        if (versionStatus == ERROR_NO_MORE_ITEMS) break;
        if (versionStatus != ERROR_SUCCESS) continue;

        const std::wstring versionKey = std::wstring(kHoYoKey) + L"\\" + version;
        HKEY versionHandle = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, versionKey.c_str(), 0, KEY_READ,
                          &versionHandle) != ERROR_SUCCESS) {
            continue;
        }
        for (DWORD gameIndex = 0;; ++gameIndex) {
            wchar_t biz[128]{};
            DWORD bizLength = 128;
            const LSTATUS gameStatus = RegEnumKeyExW(
                versionHandle, gameIndex, biz, &bizLength, nullptr, nullptr, nullptr,
                &ignored);
            if (gameStatus == ERROR_NO_MORE_ITEMS) break;
            if (gameStatus != ERROR_SUCCESS) continue;

            const std::wstring gameKey = versionKey + L"\\" + biz;
            HKEY gameHandle = nullptr;
            if (RegOpenKeyExW(HKEY_CURRENT_USER, gameKey.c_str(), 0, KEY_READ,
                              &gameHandle) != ERROR_SUCCESS) {
                continue;
            }
            // 只有装过的游戏才有 GameInstallPath；启动器自身的配置没有这个值
            const std::wstring installPath = RegistryString(gameHandle, L"GameInstallPath");
            const std::wstring iconPath = RegistryString(gameHandle, L"GameIconPath");
            RegCloseKey(gameHandle);
            if (installPath.empty()) continue;

            const std::wstring executable = FindGameExecutable(installPath);
            if (executable.empty()) continue;

            std::wstring name = ReadGameNameFromUninstall(biz);
            if (name.empty()) {
                name = BaseName(installPath);
                if (name.size() > 5 &&
                    _wcsicmp(name.c_str() + name.size() - 5, L" Game") == 0) {
                    name.resize(name.size() - 5);
                }
            }
            if (name.empty() || IsNonAppEntry(name)) continue;

            CollectedApp collected;
            collected.app.name = name;
            collected.app.command = executable;
            collected.app.icon = FileExists(iconPath) ? iconPath : executable;
            // 如果开始菜单里有指向同一游戏的快捷方式，按目标合并成一个入口
            collected.dedupeKey = LowerCopy(executable) + L"|";
            apps.push_back(std::move(collected));
        }
        RegCloseKey(versionHandle);
    }
    RegCloseKey(root);
}

std::wstring ItemString(IShellItem2* item, const PROPERTYKEY& key) {
    PWSTR raw = nullptr;
    if (FAILED(item->GetString(key, &raw)) || !raw) return L"";
    std::wstring value = raw;
    CoTaskMemFree(raw);
    return value;
}

// 「此电脑」「网络」「控制面板」不是程序，也没有 .lnk 文件：它们是 shell
// 命名空间位置，Windows 开始菜单由系统直接列出。这里用 shell: 路径补进来，
// 名称向 shell 要本地化显示名，图标和启动同样交给 shell。
void CollectShellLocations(std::vector<CollectedApp>& apps) {
    struct Location {
        const wchar_t* parsingName;
        const wchar_t* fallbackName;
    };
    static const Location kLocations[] = {
        { L"shell:MyComputerFolder", L"此电脑" },
        { L"shell:NetworkPlacesFolder", L"网络" },
        { L"shell:ControlPanelFolder", L"控制面板" },
    };
    for (const Location& location : kLocations) {
        std::wstring name;
        PIDLIST_ABSOLUTE pidl = nullptr;
        if (SUCCEEDED(SHParseDisplayName(location.parsingName, nullptr, &pidl, 0, nullptr)) &&
            pidl) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(SHCreateItemFromIDList(pidl, IID_PPV_ARGS(&item))) && item) {
                PWSTR display = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &display)) &&
                    display && display[0] != L'\0') {
                    name = display;
                }
                if (display) CoTaskMemFree(display);
                item->Release();
            }
            CoTaskMemFree(pidl);
        }
        if (name.empty()) name = location.fallbackName;
        CollectedApp collected;
        collected.app.name = name;
        collected.app.command = location.parsingName;
        collected.app.icon = collected.app.command;
        apps.push_back(std::move(collected));
    }
}

// 打包应用（商店 / MSIX）在开始菜单里没有 .lnk 文件，只能通过 AppsFolder
// 拿到 AppUserModelID；用 shell:AppsFolder\<AUMID> 既能取图标也能交给 shell 启动。
void CollectPackagedApps(std::vector<CollectedApp>& apps) {
    PIDLIST_ABSOLUTE appsFolder = nullptr;
    if (FAILED(SHGetKnownFolderIDList(FOLDERID_AppsFolder, 0, nullptr, &appsFolder)) ||
        !appsFolder) {
        return;
    }
    IShellFolder* folder = nullptr;
    if (SUCCEEDED(SHBindToObject(nullptr, appsFolder, nullptr, IID_PPV_ARGS(&folder))) &&
        folder) {
        IEnumIDList* list = nullptr;
        if (SUCCEEDED(folder->EnumObjects(nullptr, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS,
                                          &list)) &&
            list) {
            ITEMIDLIST* child = nullptr;
            while (list->Next(1, &child, nullptr) == S_OK) {
                IShellItem2* item = nullptr;
                if (SUCCEEDED(SHCreateItemWithParent(appsFolder, folder, child,
                                                     IID_PPV_ARGS(&item))) &&
                    item) {
                    const std::wstring name = ItemString(item, PKEY_ItemNameDisplay);
                    const std::wstring aumid = ItemString(item, PKEY_AppUserModel_ID);
                    item->Release();
                    // AppsFolder 里除了真正的打包应用，还会把开始菜单里的普通程序、
                    // 目录和网址按“AUMID = 路径 / URL”列出来，这些和 .lnk 枚举结果
                    // 重复（且拿不到失效判断），这里只保留真正的打包应用 AUMID。
                    const bool pathLike = aumid.find(L":\\") != std::wstring::npos ||
                                          aumid.find(L"://") != std::wstring::npos ||
                                          aumid.rfind(L"\\\\", 0) == 0;
                    // 此电脑、回收站这类系统项也带 "::" 伪 AUMID，不能当作应用；
                    // Microsoft.AutoGenerated.* 是系统为命令行工具等 .lnk 自动生成的
                    // 条目（没有自己的图标），不属于用户要挑选的应用。
                    if (!name.empty() && !aumid.empty() && aumid.rfind(L"::", 0) != 0 &&
                        !pathLike &&
                        _wcsnicmp(aumid.c_str(), L"Microsoft.AutoGenerated.", 24) != 0 &&
                        !IsNonAppEntry(name)) {
                        CollectedApp collected;
                        collected.app.name = name;
                        collected.app.command = L"shell:AppsFolder\\" + aumid;
                        collected.app.icon = collected.app.command;
                        apps.push_back(std::move(collected));
                    }
                }
                CoTaskMemFree(child);
                child = nullptr;
            }
            list->Release();
        }
        folder->Release();
    }
    CoTaskMemFree(appsFolder);
}

}  // namespace

std::vector<StartMenuApp> EnumerateStartMenuApps() {
    std::vector<CollectedApp> apps;
    const KNOWNFOLDERID* folders[] = { &FOLDERID_Programs, &FOLDERID_CommonPrograms };
    for (const KNOWNFOLDERID* id : folders) {
        PWSTR raw = nullptr;
        if (FAILED(SHGetKnownFolderPath(*id, KF_FLAG_DEFAULT, nullptr, &raw)) || !raw) continue;
        CollectShortcuts(raw, 2, apps);
        CoTaskMemFree(raw);
    }
    CollectPackagedApps(apps);
    CollectShellLocations(apps);
    CollectHoYoPlayGames(apps);

    // 同一目标 + 同一参数视为同一个应用，只保留名字最短的入口
    // （“Multisim 14.0”比“NI Multisim 14.0”更接近主应用），
    // 名字一样长时按开始菜单排序取第一个。
    for (size_t i = 0; i < apps.size(); ++i) {
        if (!apps[i].keep || apps[i].dedupeKey.empty()) continue;
        size_t best = i;
        for (size_t j = i + 1; j < apps.size(); ++j) {
            if (!apps[j].keep || apps[j].dedupeKey != apps[i].dedupeKey) continue;
            const size_t bestLength = apps[best].app.name.size();
            const size_t candidateLength = apps[j].app.name.size();
            if (candidateLength < bestLength ||
                (candidateLength == bestLength &&
                 CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE,
                                 apps[j].app.name.c_str(), -1, apps[best].app.name.c_str(),
                                 -1, nullptr, nullptr, 0) == CSTR_LESS_THAN)) {
                apps[best].keep = false;
                best = j;
            } else {
                apps[j].keep = false;
            }
        }
    }

    // 同名或同命令只留一个：个人开始菜单排在公共之前，普通快捷方式排在打包应用之前
    std::vector<StartMenuApp> unique;
    for (CollectedApp& collected : apps) {
        if (!collected.keep) continue;
        StartMenuApp& app = collected.app;
        const bool duplicate = std::any_of(
            unique.begin(), unique.end(), [&app](const StartMenuApp& kept) {
                return _wcsicmp(kept.command.c_str(), app.command.c_str()) == 0 ||
                       _wcsicmp(kept.name.c_str(), app.name.c_str()) == 0;
            });
        if (!duplicate) unique.push_back(std::move(app));
    }

    std::sort(unique.begin(), unique.end(), [](const StartMenuApp& a, const StartMenuApp& b) {
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE,
                               a.name.c_str(), -1, b.name.c_str(), -1, nullptr, nullptr,
                               0) == CSTR_LESS_THAN;
    });
    return unique;
}
