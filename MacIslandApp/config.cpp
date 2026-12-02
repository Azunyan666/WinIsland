#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "config.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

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

std::wstring SettingsPath() {
    const std::wstring directory = ExecutableDirectory();
    return directory.empty() ? L"" : directory + L"settings.ini";
}

std::wstring DockPath() {
    const std::wstring directory = ExecutableDirectory();
    return directory.empty() ? L"" : directory + L"dock.ini";
}

std::wstring ReadString(const wchar_t* section, const wchar_t* key,
                        const std::wstring& path) {
    wchar_t value[32768]{};
    GetPrivateProfileStringW(section, key, L"", value,
                             static_cast<DWORD>(std::size(value)), path.c_str());
    return value;
}

// 整份写入 ini（UTF-16LE + BOM）并原子替换：
// 1) 没有 BOM 时 profile API 按 ANSI 写盘，emoji / 码页外字符会变成 '?'；
// 2) 逐键调用 WritePrivateProfileStringW 每次都会重写整个文件，条目多时很慢。
bool WriteTextFileAtomically(const std::wstring& path, const std::wstring& text) {
    const std::wstring temp = path + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const wchar_t bom = 0xFEFF;
    DWORD written = 0;
    bool ok = WriteFile(file, &bom, sizeof(bom), &written, nullptr) &&
              written == sizeof(bom);
    const DWORD textBytes = static_cast<DWORD>(text.size() * sizeof(wchar_t));
    if (ok && textBytes > 0) {
        ok = WriteFile(file, text.data(), textBytes, &written, nullptr) &&
             written == textBytes;
    }
    if (ok) ok = FlushFileBuffers(file) != FALSE;
    CloseHandle(file);
    if (ok) {
        ok = MoveFileExW(temp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    }
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}

std::wstring BuildSettingsText(const cfg::Settings& settings) {
    std::wstring text = L"[Appearance]\r\nGlass=" +
                        std::to_wstring(settings.glass) + L"\r\n";
    if (settings.uiScale > 0) {
        text += L"UiScale=" + std::to_wstring(settings.uiScale) + L"\r\n";
    }
    text += L"MenuBarDark=" + std::to_wstring(settings.menuBarDark ? 1 : 0) + L"\r\n";
    text += L"[Dock]\r\nFisheye=" + std::to_wstring(settings.fisheye) + L"\r\n";
    text += L"Visible=" + std::to_wstring(settings.dockVisible ? 1 : 0) + L"\r\n";
    text += L"[Weather]\r\nCity=" + settings.city + L"\r\n";
    text += L"AutoLocation=" + std::to_wstring(settings.autoLocation ? 1 : 0) + L"\r\n";
    text += L"[Taskbar]\r\nEffect=" + std::to_wstring(settings.taskbarEffect) + L"\r\n";
    text += L"AutoHide=" + std::to_wstring(settings.taskbarAutoHide ? 1 : 0) + L"\r\n";
    text += L"[Update]\r\nNotifiedVersion=" + settings.updateNotifiedVersion + L"\r\n";
    return text;
}

std::wstring BuildDockIniText(const std::vector<DockItem>& items) {
    std::wstring text = L"[Dock]\r\nCount=" + std::to_wstring(items.size()) + L"\r\n";
    for (size_t i = 0; i < items.size(); ++i) {
        const DockItem& item = items[i];
        text += L"[App" + std::to_wstring(i) + L"]\r\n";
        text += L"Type=";
        text += item.type == DockEntryType::Folder ? L"Folder" : L"Application";
        text += L"\r\n";
        text += L"Name=" + item.name + L"\r\n";
        text += L"Command=" + item.command + L"\r\n";
        text += L"Icon=" + item.iconFile + L"\r\n";
        text += L"ChildCount=" + std::to_wstring(item.children.size()) + L"\r\n";
        for (size_t child = 0; child < item.children.size(); ++child) {
            const DockItem& entry = item.children[child];
            const std::wstring key = L"Child" + std::to_wstring(child);
            text += key + L"Name=" + entry.name + L"\r\n";
            text += key + L"Command=" + entry.command + L"\r\n";
            text += key + L"Icon=" + entry.iconFile + L"\r\n";
        }
    }
    return text;
}

}  // namespace

namespace cfg {

Settings LoadSettings() {
    Settings settings;
    const std::wstring path = SettingsPath();
    if (path.empty()) return settings;
    settings.existed = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    settings.glass = std::clamp<int>(
        GetPrivateProfileIntW(L"Appearance", L"Glass", 0, path.c_str()), 0, 2);
    settings.fisheye = std::clamp<int>(
        GetPrivateProfileIntW(L"Dock", L"Fisheye", 2, path.c_str()), 0, 2);
    const int scale = GetPrivateProfileIntW(L"Appearance", L"UiScale", 0, path.c_str());
    settings.uiScale = scale >= 100 && scale <= 200 ? scale : 0;
    settings.menuBarDark = GetPrivateProfileIntW(
        L"Appearance", L"MenuBarDark", 0, path.c_str()) != 0;
    wchar_t city[128]{};
    GetPrivateProfileStringW(L"Weather", L"City", L"", city,
                             static_cast<DWORD>(std::size(city)), path.c_str());
    settings.city = city;
    settings.autoLocation = GetPrivateProfileIntW(
        L"Weather", L"AutoLocation", 1, path.c_str()) != 0;
    settings.dockVisible = GetPrivateProfileIntW(
        L"Dock", L"Visible", 1, path.c_str()) != 0;
    settings.taskbarEffect = std::clamp<int>(
        GetPrivateProfileIntW(L"Taskbar", L"Effect", 0, path.c_str()), 0, 3);
    settings.taskbarAutoHide = GetPrivateProfileIntW(
        L"Taskbar", L"AutoHide", 0, path.c_str()) != 0;
    wchar_t notified[64]{};
    GetPrivateProfileStringW(L"Update", L"NotifiedVersion", L"", notified,
                             static_cast<DWORD>(std::size(notified)), path.c_str());
    settings.updateNotifiedVersion = notified;
    return settings;
}

bool SaveSettings(const Settings& settings) {
    const std::wstring path = SettingsPath();
    if (path.empty()) return false;
    return WriteTextFileAtomically(path, BuildSettingsText(settings));
}

std::vector<DockItem> LoadDockItems() {
    std::vector<DockItem> items;
    const std::wstring path = DockPath();
    const int count = path.empty() ? 0 :
        std::clamp<int>(GetPrivateProfileIntW(L"Dock", L"Count", 0, path.c_str()), 0,
                        kMaxDockItems);

    for (int i = 0; i < count; ++i) {
        wchar_t section[32]{};
        swprintf_s(section, L"App%d", i);
        std::wstring name = ReadString(section, L"Name", path);
        std::wstring command = ReadString(section, L"Command", path);
        std::wstring icon = ReadString(section, L"Icon", path);
        const std::wstring type = ReadString(section, L"Type", path);
        if (type == L"Folder") {
            const int childCount = std::clamp<int>(GetPrivateProfileIntW(
                section, L"ChildCount", 0, path.c_str()), 0, kMaxFolderChildren);
            DockItem folder{
                name.empty() ? L"文件夹" : name, L"", L"", Gdiplus::Color(255, 98, 133, 180),
                L'F', DockEntryType::Folder, {}
            };
            for (int child = 0; child < childCount; ++child) {
                wchar_t key[48]{};
                swprintf_s(key, L"Child%dName", child);
                std::wstring childName = ReadString(section, key, path);
                swprintf_s(key, L"Child%dCommand", child);
                std::wstring childCommand = ReadString(section, key, path);
                swprintf_s(key, L"Child%dIcon", child);
                std::wstring childIcon = ReadString(section, key, path);
                if (childCommand.empty()) continue;
                if (childName.empty()) childName = L"应用";
                if (childIcon.empty()) childIcon = childCommand;
                folder.children.push_back({
                    childName, childCommand, childIcon, Gdiplus::Color(255, 76, 98, 128),
                    childName.front()
                });
            }
            if (folder.children.size() >= 2) items.push_back(std::move(folder));
            else if (folder.children.size() == 1) items.push_back(folder.children.front());
            continue;
        }
        if (command.empty()) continue;
        if (name.empty()) name = L"应用";
        if (icon.empty()) icon = command;
        const wchar_t glyph = name.empty() ? L'A' : name.front();
        items.push_back({
            name, command, icon, Gdiplus::Color(255, 76, 98, 128), glyph
        });
    }
    return items;
}

bool SaveDockItems(const std::vector<DockItem>& items) {
    const std::wstring path = DockPath();
    if (path.empty()) return false;
    // 整份重写再原子替换：既清掉了删除条目留下的旧段，也避免逐键重写整个文件。
    return WriteTextFileAtomically(path, BuildDockIniText(items));
}

}  // namespace cfg
