#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "taskbar.h"

#include "taskbar_ipc.h"

#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <thread>

namespace {

std::atomic<int> g_requestedEffect{kTaskbarEffectSystem};
std::atomic<HWND> g_worker{nullptr};
std::atomic<bool> g_injecting{false};
std::atomic<bool> g_shuttingDown{false};

HMODULE g_hostDll = nullptr;
std::thread g_injectThread;
HWND g_lastPrimary = nullptr;
ULONGLONG g_lastTick = 0;
ULONGLONG g_lastInjectAttempt = 0;

bool g_autoHideManaged = false;
bool g_autoHideWanted = false;

HWND PrimaryTaskbar() {
    return FindWindowW(L"Shell_TrayWnd", nullptr);
}

HWND FindHostWorker() {
    // 宿主创建的是消息专用窗口，FindWindow 找不到，必须从 HWND_MESSAGE 下枚举。
    return FindWindowExW(HWND_MESSAGE, nullptr, kTaskbarHostClass, nullptr);
}

// 宿主每次构建都换一个临时文件名（大小 + 修改时间作版本号）。旧版本可能还
// 被 explorer.exe 映射着，覆盖会失败；换名后新版本总能落盘，等资源管理器
// 重启后由新进程加载，避免升级后仍沿用旧宿主。
std::wstring HostDllTag(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return L"0";
    }
    ULARGE_INTEGER size;
    size.LowPart = data.nFileSizeLow;
    size.HighPart = data.nFileSizeHigh;
    ULARGE_INTEGER modified;
    modified.LowPart = data.ftLastWriteTime.dwLowDateTime;
    modified.HighPart = data.ftLastWriteTime.dwHighDateTime;
    wchar_t tag[64]{};
    swprintf_s(tag, L"%llx-%llx", size.QuadPart, modified.QuadPart);
    return tag;
}

// 注入用的 DLL 先从程序目录复制到 %TEMP% 再加载：explorer.exe 会长期映射它，
// 直接从安装目录加载会让覆盖安装无法替换文件。
bool EnsureHostDll() {
    if (g_hostDll) return true;

    wchar_t executable[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, executable, MAX_PATH)) return false;
    std::wstring source(executable);
    const std::size_t slash = source.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    source.resize(slash + 1);
    source += L"WinIslandTaskbarHost.dll";

    wchar_t tempPath[MAX_PATH]{};
    const DWORD tempLength = GetTempPathW(MAX_PATH, tempPath);
    if (!tempLength) return false;
    std::wstring folder(tempPath, tempLength);
    folder += L"WinIslandTaskbarHost";
    CreateDirectoryW(folder.c_str(), nullptr);  // 已存在时返回失败，忽略即可。
    const std::wstring target =
        folder + L"\\WinIslandTaskbarHost-" + HostDllTag(source) + L".dll";

    // 同一构建的副本可能已经在用（被 explorer.exe 映射），此时直接复用，
    // 不尝试覆盖；新构建的文件名不同，不会撞上正在使用的旧文件。
    if (GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES) {
        CopyFileW(source.c_str(), target.c_str(), FALSE);
    }

    g_hostDll = LoadLibraryExW(
        target.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    return g_hostDll != nullptr;
}

// 通过一次性的线程钩子把宿主 DLL 送进 explorer.exe。宿主在 DllMain 里识别
// explorer.exe，随后自行建立 XAML 诊断连接和消息窗口；钩子本身立刻卸掉。
HWND InjectHost() {
    if (HWND existing = FindHostWorker()) return existing;
    if (!EnsureHostDll()) return nullptr;

    const auto hookProc = reinterpret_cast<HOOKPROC>(
        GetProcAddress(g_hostDll, "WinIslandTaskbarHookProc"));
    if (!hookProc) return nullptr;

    HWND tray = PrimaryTaskbar();
    if (!tray) return nullptr;
    const DWORD threadId = GetWindowThreadProcessId(tray, nullptr);
    HHOOK hook = SetWindowsHookExW(WH_CALLWNDPROC, hookProc, g_hostDll, threadId);
    if (!hook) return nullptr;

    SendNotifyMessageW(tray, WM_NULL, 0, 0);

    HWND worker = nullptr;
    for (int attempt = 0; attempt < 240; ++attempt) {  // 最多等 12 秒
        if (g_shuttingDown.load()) break;
        worker = FindHostWorker();
        if (worker) break;
        Sleep(50);
    }
    UnhookWindowsHookEx(hook);
    return worker;
}

void SendToHost(int effect) {
    const HWND worker = g_worker.load();
    if (!worker) return;
    const UINT message = RegisterWindowMessageW(kTaskbarApplyMessage);
    if (!message) return;
    DWORD_PTR result = 0;
    SendMessageTimeoutW(worker, message, static_cast<WPARAM>(effect), 0,
                        SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT, 3000,
                        &result);
}

void ConnectHost(HWND worker) {
    if (!worker) return;
    g_worker.store(worker);
    const UINT watch = RegisterWindowMessageW(kTaskbarWatchMessage);
    if (watch) {
        SendMessageTimeoutW(worker, watch,
                            static_cast<WPARAM>(GetCurrentProcessId()), 0,
                            SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT,
                            2000, nullptr);
    }
    SendToHost(g_requestedEffect.load());
}

void EnsureHostAsync() {
    if (g_worker.load() || g_injecting.exchange(true)) return;
    g_lastInjectAttempt = GetTickCount64();
    if (g_injectThread.joinable()) g_injectThread.join();
    g_injectThread = std::thread([] {
        const HWND worker = InjectHost();
        g_injecting.store(false);
        if (!worker) return;
        if (g_shuttingDown.load()) {
            // 退出过程中才完成注入：直接还原，不留下半截效果。
            g_worker.store(worker);
            SendToHost(kTaskbarEffectSystem);
            return;
        }
        ConnectHost(worker);
    });
}

void ApplyAutoHide() {
    const HWND hwnd = PrimaryTaskbar();
    if (!hwnd) return;
    APPBARDATA data{sizeof(data)};
    data.hWnd = hwnd;
    data.lParam = g_autoHideWanted ? ABS_AUTOHIDE : ABS_ALWAYSONTOP;
    SHAppBarMessage(ABM_SETSTATE, &data);
}

}  // namespace

void TaskbarStart(int effect, bool autoHide) {
    g_requestedEffect.store(std::clamp(effect, 0, 3));
    g_autoHideWanted = autoHide;
    g_autoHideManaged = autoHide;
    g_lastPrimary = PrimaryTaskbar();
    if (autoHide) ApplyAutoHide();
    if (g_requestedEffect.load() != kTaskbarEffectSystem) {
        EnsureHostAsync();
    }
}

void TaskbarApplyEffect(int effect) {
    effect = std::clamp(effect, 0, 3);
    g_requestedEffect.store(effect);
    if (effect == kTaskbarEffectSystem) {
        SendToHost(kTaskbarEffectSystem);
        return;
    }
    if (g_worker.load()) {
        SendToHost(effect);
    } else {
        EnsureHostAsync();
    }
}

void TaskbarSetAutoHide(bool enabled) {
    g_autoHideManaged = true;
    g_autoHideWanted = enabled;
    ApplyAutoHide();
}

void TaskbarTick() {
    const ULONGLONG now = GetTickCount64();
    if (now - g_lastTick < 2000) return;
    g_lastTick = now;

    const HWND primary = PrimaryTaskbar();
    const bool taskbarChanged = primary != g_lastPrimary;
    g_lastPrimary = primary;

    HWND worker = g_worker.load();
    if (worker && !IsWindow(worker)) {
        g_worker.store(nullptr);
        worker = nullptr;
    }

    if (taskbarChanged) {
        // 资源管理器重启后旧宿主随进程消失；自动隐藏的设置需要重新下发，
        // 任务栏材质则重新注入一次。
        g_worker.store(nullptr);
        worker = nullptr;
        if (g_autoHideManaged) ApplyAutoHide();
    }

    const int effect = g_requestedEffect.load();
    if (effect != kTaskbarEffectSystem && !worker && !g_injecting.load() &&
        now - g_lastInjectAttempt >= 15000) {
        g_lastInjectAttempt = now;
        EnsureHostAsync();
    }
}

void TaskbarShutdown() {
    g_shuttingDown.store(true);
    if (g_injectThread.joinable()) {
        // 注入线程最多会跑 12 秒。正常情况早已完成；只在退出路径上短暂等待，
        // 超时就 detach，让宿主的进程监视线程在进程结束后负责还原。
        WaitForSingleObject(g_injectThread.native_handle(), 3000);
        if (g_injectThread.joinable()) g_injectThread.detach();
    }
    SendToHost(kTaskbarEffectSystem);
}
