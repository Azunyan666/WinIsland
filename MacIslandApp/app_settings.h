#pragma once

// 设置与全局操作：控制中心 / 托盘调用，实现留在 WinIsland.cpp，
// 避免其它模块直接读写窗口与外观全局。

#include <windows.h>

#include <string>

void SaveSettings();
void ApplySettings();

// percent: 0 = 自动（按 DPI 与分辨率），100..200 = 固定档；立即生效。
void ApplyUiScaleLive(int percent, HWND anchorWindow);

int CurrentUiScalePercent();     // 实际生效的缩放百分比
int ConfiguredUiScalePercent();  // 设置里的档位，0 = 自动

int CurrentGlassLevel();   // 0 高透明 / 1 平衡 / 2 清晰
void SetGlassLevel(int level);
int CurrentFisheyeLevel();  // 0 关闭 / 1 柔和 / 2 强
void SetFisheyeLevel(int level);

bool MenuBarDarkText();  // true = 顶部栏文字/图标用深色
void SetMenuBarDarkText(bool dark);

int CurrentTaskbarEffect();  // 0 系统默认 / 1 透明 / 2 模糊 / 3 亚克力
void SetTaskbarEffect(int effect);
bool TaskbarAutoHideEnabled();
void SetTaskbarAutoHideEnabled(bool enabled);

void SetWeatherPreference(const std::wstring& city, bool autoLocation);
bool WeatherAutoLocation();
std::wstring WeatherCity();

bool DockVisible();
void SetDockVisible(bool visible);

// 打开控制中心等模态交互前，收起灵动岛并关闭文件夹弹层。
void CollapseIslandForDialog();

void RequestAppExit();
