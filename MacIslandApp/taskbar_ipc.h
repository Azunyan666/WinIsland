#pragma once

// WinIsland 与注入到 explorer.exe 的任务栏宿主 DLL 之间的最小 IPC 约定。
// 宿主是消息专用窗口，主程序用 SendMessage 发送整数参数，避免跨进程指针与
// COM 代理存根；所有 XAML 操作都由宿主在资源管理器的 UI 线程完成。

#include <windows.h>

inline constexpr wchar_t kTaskbarHostClass[] = L"WinIsland.TaskbarHost.Worker";

inline constexpr wchar_t kTaskbarApplyMessage[] = L"WinIsland.Taskbar.Apply.v1";
inline constexpr wchar_t kTaskbarRestoreMessage[] = L"WinIsland.Taskbar.Restore.v1";
inline constexpr wchar_t kTaskbarWatchMessage[] = L"WinIsland.Taskbar.Watch.v1";

enum TaskbarEffectValue {
    kTaskbarEffectSystem = 0,
    kTaskbarEffectClear = 1,
    kTaskbarEffectBlur = 2,
    kTaskbarEffectAcrylic = 3,
};
