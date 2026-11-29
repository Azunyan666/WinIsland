#pragma once

// Windows 媒体会话（SMTC）封装：轮询当前播放信息，并把控制命令发给播放器。
// 线程与 PostMessage 协议由调用方传入，模块本身不持有 UI 状态。

#include <windows.h>

#include <atomic>

#include "winisland_types.h"

namespace mi {

// 启动后台轮询线程（分离运行）。每当拿到一份快照，就以 message 消息把
// MediaSnapshot* 投递给 owner 窗口（由接收方负责 delete）。
// shuttingDown 置位、或 owner 失效时线程退出，退出时把 busy 复位为 false。
void StartMediaWatcher(HWND owner, UINT message, std::atomic<bool>& busy,
                       const std::atomic<bool>& shuttingDown);

// 0=上一首 1=播放/暂停 2=下一首（异步，内部起线程）
void SendMediaCommand(int command);

}  // namespace mi
