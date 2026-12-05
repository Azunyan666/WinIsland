#pragma once

// 应用内更新提醒弹窗：显示新版本号与本次更新内容（来自 GitHub Release 正文），
// 可以直接开始应用内下载，也可以稍后再处理。与控制中心共用 Miro 视觉令牌。

#include <windows.h>

#include <functional>
#include <string>

// 返回 false 表示窗口创建失败，调用方可以退回托盘通知。
// notes 是 Release 正文（Markdown），为空时显示简短提示。
bool ShowUpdateDialog(HWND owner, const std::wstring& version,
                      const std::wstring& notes, const std::wstring& releaseUrl,
                      const std::function<void()>& installAction);

bool IsUpdateDialogOpen();
void CloseUpdateDialog();
