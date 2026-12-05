#include "update.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <winver.h>

#include <cwchar>
#include <vector>

#include "http.h"

#pragma comment(lib, "version.lib")

namespace {

constexpr wchar_t kLatestReleaseUrl[] =
    L"https://api.github.com/repos/Azunyan666/WinIsland/releases/latest";
constexpr wchar_t kFallbackVersion[] = L"1.0.0";

// 解码 JSON 字符串里的转义（\" \\ \/ \n \r \t \uXXXX）。
std::wstring DecodeJsonString(const std::wstring& raw) {
    std::wstring result;
    result.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        const wchar_t ch = raw[i];
        if (ch != L'\\' || i + 1 >= raw.size()) {
            result.push_back(ch);
            continue;
        }
        const wchar_t escape = raw[++i];
        switch (escape) {
        case L'"': result.push_back(L'"'); break;
        case L'\\': result.push_back(L'\\'); break;
        case L'/': result.push_back(L'/'); break;
        case L'n': result.push_back(L'\n'); break;
        case L'r': result.push_back(L'\r'); break;
        case L't': result.push_back(L'\t'); break;
        case L'u': {
            if (i + 4 >= raw.size()) break;
            int value = 0;
            bool ok = true;
            for (int digit = 0; digit < 4; ++digit) {
                const wchar_t hex = raw[i + 1 + digit];
                int part = -1;
                if (hex >= L'0' && hex <= L'9') part = hex - L'0';
                else if (hex >= L'a' && hex <= L'f') part = hex - L'a' + 10;
                else if (hex >= L'A' && hex <= L'F') part = hex - L'A' + 10;
                if (part < 0) { ok = false; break; }
                value = value * 16 + part;
            }
            if (ok) {
                result.push_back(static_cast<wchar_t>(value));
                i += 4;
            }
            break;
        }
        default: result.push_back(escape); break;
        }
    }
    return result;
}

// 取顶层字符串字段，例如 "tag_name":"v1.0.2"。
std::wstring JsonString(const std::wstring& json, const std::wstring& key) {
    const std::wstring token = L"\"" + key + L"\"";
    size_t position = json.find(token);
    if (position == std::wstring::npos) return L"";
    position = json.find(L':', position + token.size());
    if (position == std::wstring::npos) return L"";
    position = json.find_first_not_of(L" \t\r\n", position + 1);
    if (position == std::wstring::npos || json[position] != L'"') return L"";
    size_t end = position + 1;
    while (end < json.size()) {
        if (json[end] == L'\\') { end += 2; continue; }
        if (json[end] == L'"') break;
        ++end;
    }
    if (end >= json.size()) return L"";
    return DecodeJsonString(json.substr(position + 1, end - position - 1));
}

struct AssetLink {
    std::wstring url;  // github.com 下载直链（浏览器用）
    std::wstring id;   // 资源 id，可用 api.github.com 的资源接口下载
};

// 取匹配前缀/后缀的第一个资源（安装包）。
AssetLink FindAsset(const std::wstring& json, const std::wstring& prefix,
                    const std::wstring& suffix) {
    AssetLink link;
    const std::wstring token = L"\"browser_download_url\":\"";
    size_t position = 0;
    while ((position = json.find(token, position)) != std::wstring::npos) {
        const size_t urlStart = position + token.size();
        const size_t end = json.find(L'"', urlStart);
        if (end == std::wstring::npos) return link;
        const std::wstring url = json.substr(urlStart, end - urlStart);
        const size_t slash = url.find_last_of(L'/');
        const std::wstring name =
            slash == std::wstring::npos ? url : url.substr(slash + 1);
        if (name.size() >= prefix.size() + suffix.size() &&
            name.compare(0, prefix.size(), prefix) == 0 &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            link.url = url;
            // 资源对象的字段顺序是 url / id / node_id / name / ... / 直链，
            // 从文件名往前找最近的 "id" 就是资源 id（uploader 的 id 在
            // name 之后，不会被误取）。
            const std::wstring nameToken = L"\"name\":\"" + name + L"\"";
            const size_t namePosition = json.rfind(nameToken, position);
            if (namePosition != std::wstring::npos) {
                const std::wstring idToken = L"\"id\":";
                const size_t idPosition = json.rfind(idToken, namePosition);
                if (idPosition != std::wstring::npos) {
                    size_t cursor = idPosition + idToken.size();
                    while (cursor < json.size() &&
                           (json[cursor] == L' ' || json[cursor] == L'\t')) {
                        ++cursor;
                    }
                    while (cursor < json.size() && json[cursor] >= L'0' &&
                           json[cursor] <= L'9') {
                        link.id.push_back(json[cursor]);
                        ++cursor;
                    }
                }
            }
            return link;
        }
        position = end;
    }
    return link;
}

// 读一段数字，跳过前面的非数字字符（"v"、"." 或后缀）。
int VersionPart(const std::wstring& text, size_t& position) {
    while (position < text.size() &&
           (text[position] < L'0' || text[position] > L'9')) {
        ++position;
    }
    int value = 0;
    while (position < text.size() && text[position] >= L'0' && text[position] <= L'9') {
        value = value * 10 + (text[position] - L'0');
        ++position;
    }
    return value;
}

}  // namespace

namespace mi {

std::wstring AppVersionText() {
    // 版本号在进程生命周期内不会变，读一次就缓存，绘制关于页时不用反复读资源
    static const std::wstring version = []() -> std::wstring {
        wchar_t path[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) return kFallbackVersion;
        DWORD ignored = 0;
        const DWORD size = GetFileVersionInfoSizeW(path, &ignored);
        if (size == 0) return kFallbackVersion;
        std::vector<BYTE> data(size);
        if (!GetFileVersionInfoW(path, 0, size, data.data())) return kFallbackVersion;
        VS_FIXEDFILEINFO* info = nullptr;
        UINT infoSize = 0;
        if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info),
                            &infoSize) ||
            !info || infoSize < sizeof(VS_FIXEDFILEINFO)) {
            return kFallbackVersion;
        }
        wchar_t text[64]{};
        swprintf_s(text, L"%u.%u.%u", HIWORD(info->dwFileVersionMS),
                   LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS));
        return text;
    }();
    return version;
}

int CompareVersions(const std::wstring& a, const std::wstring& b) {
    size_t positionA = 0;
    size_t positionB = 0;
    // 主.次.修订 三段足够判断“有没有新版本”
    for (int part = 0; part < 3; ++part) {
        const int valueA = VersionPart(a, positionA);
        const int valueB = VersionPart(b, positionB);
        if (valueA != valueB) return valueA < valueB ? -1 : 1;
    }
    return 0;
}

UpdateCheck CheckLatestRelease() {
    UpdateCheck check;
    const std::wstring agent = L"WinIsland/" + AppVersionText();
    // 跨境网络偶尔一次请求超时，重试一次再判定失败
    std::wstring json = HttpGetText(kLatestReleaseUrl, agent);
    if (json.empty()) json = HttpGetText(kLatestReleaseUrl, agent);
    if (json.empty()) {
        check.error = L"无法连接 GitHub，请检查网络后重试";
        return check;
    }
    std::wstring tag = JsonString(json, L"tag_name");
    check.url = JsonString(json, L"html_url");
    check.notes = JsonString(json, L"body");
    const AssetLink setup = FindAsset(json, L"WinIsland-Setup-", L".exe");
    check.setupFallbackUrl = setup.url;
    if (!setup.id.empty()) {
        check.setupUrl =
            L"https://api.github.com/repos/Azunyan666/WinIsland/releases/assets/" +
            setup.id;
    } else {
        check.setupUrl = setup.url;
    }
    if (!tag.empty() && (tag.front() == L'v' || tag.front() == L'V')) tag.erase(tag.begin());
    if (tag.empty()) {
        check.error = L"没有取到版本信息，请稍后重试";
        return check;
    }
    check.ok = true;
    check.latest = tag;
    check.newer = CompareVersions(tag, AppVersionText()) > 0;
    return check;
}

}  // namespace mi
