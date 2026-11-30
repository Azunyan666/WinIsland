#pragma once

// 开始菜单应用目录：普通快捷方式（.lnk / .url）、打包（商店 / MSIX）应用，
// 以及此电脑 / 网络 / 控制面板这类 shell 命名空间位置。
// 只负责枚举和命名，不读写 Dock 状态；后两类用 shell: 路径表示，
// 图标和启动都交给 Windows Shell 处理。

#include <string>
#include <vector>

struct StartMenuApp {
    std::wstring name;
    std::wstring command;  // .lnk / .url 路径，或 shell:AppsFolder\<AUMID>
    std::wstring icon;     // 图标来源，与 command 相同
};

// 按显示名排序；跳过卸载入口和隐藏项，同名 / 同路径只保留第一个。
std::vector<StartMenuApp> EnumerateStartMenuApps();
