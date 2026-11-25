#pragma once

// 配置读写：settings.ini / dock.ini 的加载与原子保存。
// 只处理数据，不依赖 UI 全局状态；调用方传入/取回数据。

#include <string>
#include <vector>

#include "macisland_types.h"

namespace cfg {

struct Settings {
    int glass = 0;          // 0 高透明 / 1 平衡 / 2 清晰
    int fisheye = 2;        // 0 关闭 / 1 柔和 / 2 强
    bool autoLocation = true;
    std::wstring city;
    int uiScale = 0;        // 0 = 自动；100~200 = 固定档位
    bool existed = false;   // 读取时配置文件是否已存在
};

Settings LoadSettings();
bool SaveSettings(const Settings& settings);

std::vector<DockItem> LoadDockItems();
bool SaveDockItems(const std::vector<DockItem>& items);

}  // namespace cfg
