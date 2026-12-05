#pragma once

// WinIsland 控制中心：独立的普通窗口，集中管理 Dock、外观、任务栏、设备与启动项。
// 布局与「使用说明」不同：固定标题栏 + 横向标签卡 + 板式两列卡片（Miro 风格）。

#include <windows.h>

#include <string>

enum class ControlCenterTab {
    Dock = 0,
    Appearance = 1,
    Devices = 2,
    About = 3,
    Taskbar = 4,
};

// 控制中心相关消息（WM_APP + 5 被托盘回调占用）
constexpr UINT kShowControlCenter = WM_APP + 6;
constexpr UINT kCCStartMenuReady = WM_APP + 7;  // LPARAM = std::vector<StartMenuApp>*
constexpr UINT kCCUiScaleChanged = WM_APP + 8;  // 自身投递，延后重建字体与布局

void ShowControlCenter(HWND owner, ControlCenterTab tab = ControlCenterTab::Dock,
                       bool focusDockSearch = false);
void CloseControlCenter();
bool IsControlCenterOpen();

void ControlCenterOnDockChanged();
void ControlCenterOnDeviceSnapshot();
void ControlCenterOnUiScaleChanged();
// 启动时自动检查更新的结果（主窗口线程调用），用于刷新「关于」页状态。
void ControlCenterOnUpdateChecked(bool ok, bool newer, const std::wstring& latest,
                                  const std::wstring& url,
                                  const std::wstring& setupUrl,
                                  const std::wstring& setupFallbackUrl);

// 更新弹窗里的「立即更新」：打开控制中心（关于页）并在应用内下载安装包；
// 没有安装包直链时退回发布页。
void ControlCenterDownloadUpdate(const std::wstring& latest,
                                 const std::wstring& setupUrl,
                                 const std::wstring& setupFallbackUrl,
                                 const std::wstring& releaseUrl);

// 命令行 --settings / 环境变量 WINISLAND_SHOW_SETTINGS：启动时直接打开控制中心
bool ControlCenterRequested(int argc, wchar_t** argv);
