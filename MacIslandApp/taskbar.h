#pragma once

// 任务栏外观与自动隐藏。外观借用 TranslucentTB 使用的
// SetWindowCompositionAttribute；修改前记录系统原始参数，选择“系统默认”
// 或退出程序时还原。自动隐藏通过 SHAppBarMessage(ABM_SETSTATE) 完成。

#include <windows.h>

enum class TaskbarEffect {
    System = 0,
    Clear = 1,
    Blur = 2,
    Acrylic = 3,
};

// 启动时调用：读取当前任务栏参数，并按配置应用。
void TaskbarStart(int effect, bool autoHide);

// 立即切换外观（会写入调用方的设置）。
void TaskbarApplyEffect(int effect);

// 用户明确开启/关闭自动隐藏。
void TaskbarSetAutoHide(bool enabled);

// 每秒定时器调用：Explorer 重启后任务栏窗口会更换，需要重新应用。
void TaskbarTick();

// 退出前还原系统原始任务栏外观。
void TaskbarShutdown();
