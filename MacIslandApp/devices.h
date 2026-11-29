#pragma once

// 输入设备状态采集：鼠标 / 键盘 / 蓝牙耳机。
// 采集全部在后台线程完成（Raw Input、MMDevice、WinRT 蓝牙 / GATT），
// 有变化时把快照 PostMessage 给 UI 线程（接收方负责 delete）。
// 线程与消息协议与 media.h 一致。

#include <windows.h>

#include <atomic>
#include <string>

namespace mi {

struct DeviceEntry {
    bool present = false;      // 系统里当前是否有这个设备（连接着）
    bool connected = false;
    bool paired = false;       // 系统里有同类设备（未连接时用来区分「未连接」和「未检测到」）
    bool bluetooth = false;
    std::wstring name;         // 设备名
    std::wstring transport;    // 蓝牙 / USB / 内置
    int battery = -1;          // -1 = 读不到
    bool charging = false;
};

struct DeviceSnapshot {
    DeviceEntry mouse;
    DeviceEntry keyboard;
    DeviceEntry headset;
};

// 状态文案：灵动岛设备页与控制中心设备页共用，保证两处说法一致。
std::wstring DescribeDevice(const DeviceEntry& device);

// 请求下一轮轮询强制做一次慢刷新（重新枚举蓝牙设备、读电量）。
void RequestDeviceRefresh();

// 启动后台轮询线程（分离运行）。快照变化时以 message 消息把 DeviceSnapshot*
// 投递给 owner 窗口（由接收方 delete）。shuttingDown 置位、或 owner 失效时退出，
// 退出时把 busy 复位为 false。
void StartDeviceWatcher(HWND owner, UINT message, std::atomic<bool>& busy,
                        const std::atomic<bool>& shuttingDown);

}  // namespace mi
