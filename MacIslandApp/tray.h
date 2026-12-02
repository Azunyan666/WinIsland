#pragma once

// 系统托盘图标：自包含的隐藏宿主窗口 + Shell_NotifyIcon。
// 右键菜单提供「打开控制中心 / 使用说明 / 隐藏·显示 Dock / 退出」。

#include <windows.h>

#include <string>

// 创建宿主窗口、品牌图标并注册托盘图标；失败时返回 false。
bool InitTrayIcon(HINSTANCE instance);
void ShutdownTrayIcon();
void TrayReAdd();                  // explorer 重启（TaskbarCreated）后重新添加

// 托盘气泡通知（发现新版本时使用），点击通知打开控制中心「关于」页。
void TrayShowNotification(const std::wstring& title, const std::wstring& text);

// 供窗口图标复用的品牌徽标（海蓝底圆角方块 + 青紫山丘）
HICON CreateBrandTrayIcon(int px);
