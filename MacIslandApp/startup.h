#pragma once

// 开机启动：读写当前用户 HKCU\...\Run 下的 WinIsland 值，不需要管理员权限。

#include <string>

bool IsStartupEnabled();
bool SetStartupEnabled(bool enabled);
std::wstring ReadStartupCommand();
