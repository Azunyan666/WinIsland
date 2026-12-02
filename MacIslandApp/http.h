#pragma once

// 极简 HTTP(S) GET：WinHTTP 之上的同步封装，返回 UTF-8 解码后的文本。
// 会阻塞，调用方应放到后台线程。

#include <functional>
#include <string>

namespace mi {

std::string WideToUtf8(const std::wstring& text);
std::wstring Utf8ToWide(const std::string& text);

// GET 一个地址。失败（断网、超时、非 200）返回空串。
// userAgent 同时作为 WinHTTP 会话名发给服务器；GitHub API 要求非空。
std::wstring HttpGetText(const std::wstring& url, const std::wstring& userAgent);

// 下载到本地文件，自动跟随重定向（GitHub Releases 会跳到另一台主机）。
// progress(received, total) 在后台线程里调用，total 为 0 表示服务器没给长度。
// extraHeaders 可为空；多个头用 CRLF 分隔，例如
// L"Accept: application/octet-stream\r\n"。
// 失败时删除半截文件并返回 false。
bool DownloadFile(const std::wstring& url, const std::wstring& path,
                  const std::wstring& userAgent, const std::wstring& extraHeaders,
                  const std::function<void(unsigned long long, unsigned long long)>&
                      progress);

}  // namespace mi
