// 开机启动项：只写当前用户的 Run 键，随程序目录移动时由控制中心提示更新路径。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "startup.h"

#include <windows.h>

#include <string>

#pragma comment(lib, "advapi32.lib")

namespace {

constexpr wchar_t kRunKey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[] = L"WinIsland";

std::wstring ExecutablePath() {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L"";
    return std::wstring(path, length);
}

}  // namespace

bool IsStartupEnabled() {
    return !ReadStartupCommand().empty();
}

std::wstring ReadStartupCommand() {
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ,
                     &type, nullptr, &bytes) != ERROR_SUCCESS ||
        bytes == 0) {
        return L"";
    }
    std::wstring value(bytes / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ,
                     &type, value.data(), &bytes) != ERROR_SUCCESS) {
        return L"";
    }
    value.resize(wcslen(value.c_str()));
    return value;
}

bool SetStartupEnabled(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }

    bool ok = true;
    if (enabled) {
        const std::wstring exe = ExecutablePath();
        if (exe.empty()) {
            ok = false;
        } else {
            const std::wstring command = L"\"" + exe + L"\"";
            ok = RegSetValueExW(key, kValueName, 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(command.c_str()),
                                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) ==
                 ERROR_SUCCESS;
        }
    } else {
        const LSTATUS status = RegDeleteValueW(key, kValueName);
        ok = status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
    }

    RegCloseKey(key);
    return ok;
}
