#pragma once

// 配置读写：settings.ini / dock.ini 的加载与原子保存。
// 只处理数据，不依赖 UI 全局状态；调用方传入/取回数据。

#include <string>
#include <vector>

#include "winisland_types.h"

namespace cfg {

// Dock 容量上限：控制中心添加应用、加载 dock.ini 时共用同一组数字。
constexpr int kMaxDockItems = 64;
constexpr int kMaxFolderChildren = 32;

struct Settings {
    int glass = 0;          // 0 高透明 / 1 平衡 / 2 清晰
    int fisheye = 2;        // 0 关闭 / 1 柔和 / 2 强
    bool autoLocation = true;
    std::wstring city;
    int uiScale = 0;        // 0 = 自动；100~200 = 固定档位
    bool menuBarDark = false;  // 顶部栏文字/图标用深色（浅色壁纸下更清楚）
    bool dockVisible = true;
    int taskbarEffect = 0;  // 0 系统默认 / 1 透明 / 2 模糊 / 3 亚克力
    bool taskbarAutoHide = false;
    std::wstring updateNotifiedVersion;  // 已提醒过的新版本，避免每次启动重复弹通知
    bool existed = false;   // 读取时配置文件是否已存在
};

Settings LoadSettings();
bool SaveSettings(const Settings& settings);

std::vector<DockItem> LoadDockItems();
bool SaveDockItems(const std::vector<DockItem>& items);

}  // namespace cfg
