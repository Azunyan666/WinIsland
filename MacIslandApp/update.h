#pragma once

// 版本号与更新检查：版本号来自 exe 自身的 VERSIONINFO，
// 更新信息来自 GitHub Releases 的 latest 接口。不包含任何用户数据。

#include <string>

namespace mi {

// 当前 exe 的版本号，形如 "1.0.1"；读取失败时返回 "1.0.0"。
std::wstring AppVersionText();

struct UpdateCheck {
    bool ok = false;       // 成功拿到版本信息
    bool newer = false;    // 最新版比当前版本新
    std::wstring latest;   // 最新版本号，例如 "1.0.2"
    std::wstring url;      // 发布页地址，可直接用浏览器打开
    // 安装包下载地址。优先走 api.github.com 的资源接口（国内网络下
    // github.com 的下载页经常连不上）；失败再试 setupFallbackUrl。
    std::wstring setupUrl;
    std::wstring setupFallbackUrl;
    // Release 正文（Markdown），用于应用内更新弹窗展示本次更新内容
    std::wstring notes;
    std::wstring error;    // 失败原因，可直接显示给用户
};

// 同步查询 GitHub 的最新正式版；会阻塞，调用方应放到后台线程。
UpdateCheck CheckLatestRelease();

// 比较两个版本字符串（可带 v 前缀）：a<b 返回负数，相等返回 0。
int CompareVersions(const std::wstring& a, const std::wstring& b);

}  // namespace mi
