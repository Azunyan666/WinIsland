#include "http.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace mi {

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

std::wstring HttpGetText(const std::wstring& url, const std::wstring& userAgent) {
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
    // 只读系统里配置好的代理，不做 WPAD 自动探测：自动探测在部分网络
    // 会卡住很久，表现就是「检查更新失败」。超时也放宽一些，给跨境
    // 访问 GitHub API 留出握手时间。
    HINTERNET session = WinHttpOpen(userAgent.c_str(),
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return L"";
    WinHttpSetTimeouts(session, 5000, 5000, 10000, 10000);
    HINTERNET connection = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(
        connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    std::string response;
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                      WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        // 只解析 200 响应：错误页/重定向页不是 JSON，硬解析只会得到垃圾文本
        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        const bool okStatus = WinHttpQueryHeaders(
            request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
            WINHTTP_NO_HEADER_INDEX) && statusCode == 200;
        DWORD available = 0;
        while (okStatus && WinHttpQueryDataAvailable(request, &available) && available > 0 &&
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

namespace {

constexpr int kMaxRedirects = 5;

bool DownloadOnce(const std::wstring& url, const std::wstring& path,
                  const std::wstring& userAgent, const std::wstring& extraHeaders,
                  const std::function<void(unsigned long long, unsigned long long)>&
                      progress,
                  int redirectsLeft) {
    URL_COMPONENTSW parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return false;

    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring requestPath(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength) {
        requestPath.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    }
    // 只读系统里配置好的代理，不做 WPAD 自动探测：自动探测在某些网络上
    // 会卡住几十秒，下载安装包时尤其明显。
    HINTERNET session = WinHttpOpen(userAgent.c_str(),
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    // 下载比查询长：连接给 10 秒，连上后等首字节 30 秒，读数据每块 30 秒
    WinHttpSetTimeouts(session, 10000, 10000, 30000, 30000);
    HINTERNET connection = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(
        connection, L"GET", requestPath.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;

    const auto cleanup = [&]() {
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
    };

    bool ok = false;
    if (request) {
        // 自己跟随重定向：GitHub Releases 会 302 到 release-assets，
        // 而 WinHTTP 自带的 ALWAYS 策略在这种跳转上会卡到超时。
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy,
                         sizeof(policy));
        const wchar_t* headers =
            extraHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS
                                 : extraHeaders.c_str();
        const DWORD headersLength =
            extraHeaders.empty() ? 0 : static_cast<DWORD>(-1);
        if (WinHttpSendRequest(request, headers, headersLength,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            DWORD statusCode = 0;
            DWORD statusSize = sizeof(statusCode);
            const bool hasStatus = WinHttpQueryHeaders(
                request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                WINHTTP_NO_HEADER_INDEX) != FALSE;

            if (hasStatus && statusCode >= 300 && statusCode < 400 &&
                redirectsLeft > 0) {
                wchar_t location[8192]{};
                DWORD locationSize = sizeof(location);
                if (WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION,
                                        WINHTTP_HEADER_NAME_BY_INDEX, location,
                                        &locationSize, WINHTTP_NO_HEADER_INDEX) &&
                    location[0] != L'\0') {
                    const std::wstring target = location;
                    cleanup();
                    return DownloadOnce(target, path, userAgent, extraHeaders,
                                        progress, redirectsLeft - 1);
                }
            }

            if (hasStatus && statusCode == 200) {
                unsigned long long total = 0;
                DWORD lengthSize = sizeof(DWORD);
                DWORD lengthLow = 0;
                if (WinHttpQueryHeaders(
                        request,
                        WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &lengthLow, &lengthSize,
                        WINHTTP_NO_HEADER_INDEX)) {
                    total = lengthLow;
                }
                HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                                          nullptr);
                if (file != INVALID_HANDLE_VALUE) {
                    ok = true;
                    unsigned long long received = 0;
                    DWORD available = 0;
                    std::vector<char> buffer(64 * 1024);
                    while (WinHttpQueryDataAvailable(request, &available) &&
                           available > 0) {
                        const DWORD readSize = static_cast<DWORD>(
                            std::min<size_t>(available, buffer.size()));
                        DWORD read = 0;
                        if (!WinHttpReadData(request, buffer.data(), readSize,
                                             &read) ||
                            read == 0) {
                            ok = false;
                            break;
                        }
                        DWORD written = 0;
                        if (!WriteFile(file, buffer.data(), read, &written,
                                       nullptr) ||
                            written != read) {
                            ok = false;
                            break;
                        }
                        received += read;
                        if (progress) progress(received, total);
                    }
                    CloseHandle(file);
                    if (!ok || (total != 0 && received != total)) {
                        ok = false;
                        DeleteFileW(path.c_str());
                    }
                }
            }
        }
    }
    cleanup();
    return ok;
}

}  // namespace

bool DownloadFile(const std::wstring& url, const std::wstring& path,
                  const std::wstring& userAgent, const std::wstring& extraHeaders,
                  const std::function<void(unsigned long long, unsigned long long)>&
                      progress) {
    return DownloadOnce(url, path, userAgent, extraHeaders, progress,
                        kMaxRedirects);
}

}  // namespace mi
