// WinIsland 任务栏宿主 DLL。
//
// Windows 11 的任务栏材质由 explorer.exe 里的 XAML 绘制，普通 Win32 的
// SetWindowCompositionAttribute 只能单向改色，无法可靠还原。这个 DLL 通过
// XAML 诊断接口注入到 explorer.exe，直接替换任务栏背景 Rectangle 的 Fill，
// 因此透明、模糊、亚克力和系统默认之间可以来回切换。
//
// 注入/树遍历/画笔替换的思路参考 TranslucentTB（GPL-3.0）的 ExplorerTAP，
// 但这里改成了不带 COM 代理存根的消息 IPC，并针对 WinIsland 做了精简。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <xamlOM.h>

#include "host_winrt.h"
#include "blur_brush.h"
#include "effects.h"
#include "../taskbar_ipc.h"

#include <atomic>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

namespace {

constexpr CLSID kTAPSiteClsid = {
    0x2b7a8f11, 0xe3c4, 0x4f62, {0xa1, 0x4d, 0x73, 0x5e, 0x9c, 0x1b, 0x88, 0x0f}};

HINSTANCE g_hinst = nullptr;
std::atomic<HWND> g_worker{nullptr};
std::atomic<int> g_effect{kTaskbarEffectSystem};
std::atomic<bool> g_watchStarted{false};
std::mutex g_xamlMutex;
wus::DispatcherQueue g_xamlQueue{nullptr};
HANDLE g_tapReadyEvent = nullptr;

struct BackgroundInfo {
    wuxs::Rectangle control{nullptr};
    wuxm::Brush original{nullptr};
    int64_t token = 0;
    bool applying = false;
    bool border = false;  // true = 顶部 1px 描边（BackgroundStroke），不是底色
};

std::unordered_map<InstanceHandle, BackgroundInfo> g_backgrounds;

bool SystemUsesLightTheme() {
    DWORD value = 1;
    DWORD size = sizeof(value);
    const LSTATUS status = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size);
    return status != ERROR_SUCCESS || value != 0;
}

winrt::Windows::UI::Color TintColor(BYTE alpha) {
    winrt::Windows::UI::Color color{};
    color.A = alpha;
    if (SystemUsesLightTheme()) {
        color.R = 244;
        color.G = 244;
        color.B = 246;
    } else {
        color.R = 26;
        color.G = 26;
        color.B = 28;
    }
    return color;
}

wfn::float4 TintFloat(BYTE alpha) {
    const auto color = TintColor(alpha);
    return {color.R / 255.0f, color.G / 255.0f, color.B / 255.0f,
            color.A / 255.0f};
}

void ApplyTo(BackgroundInfo& info) {
    if (!info.control) return;
    const int effect = g_effect.load();
    info.applying = true;
    try {
        if (effect == kTaskbarEffectSystem) {
            if (info.original) info.control.Fill(info.original);
        } else if (info.border) {
            // 背景透明后，任务栏顶部那条 1px 描边会显得很扎眼；非系统模式下
            // 隐藏它，和 TranslucentTB 的 ShowLine=false 行为一致。
            wuxm::SolidColorBrush clear;
            clear.Color({0, 0, 0, 0});
            info.control.Fill(clear);
        } else {
            switch (effect) {
            case kTaskbarEffectClear: {
                wuxm::SolidColorBrush brush;
                brush.Color({0, 0, 0, 0});
                info.control.Fill(brush);
                break;
            }
            case kTaskbarEffectBlur: {
                auto compositor =
                    wuxh::ElementCompositionPreview::GetElementVisual(info.control)
                        .Compositor();
                info.control.Fill(
                    winrt::make<XamlBlurBrush>(std::move(compositor), 3.0f,
                                               TintFloat(0x38)));
                break;
            }
            case kTaskbarEffectAcrylic: {
                // 系统 XAML 的 AcrylicBrush 在部分环境（关闭「动画效果」的
                // Windows 11、或较新的任务栏实现）会退回默认的透明
                // FallbackColor，结果和「透明」一模一样。这里直接用合成器
                // 自绘磨砂玻璃：比模糊档更强的高斯模糊 + 更重的主题色调，
                // 不依赖系统亚克力，任何环境下都能显示。
                auto compositor =
                    wuxh::ElementCompositionPreview::GetElementVisual(info.control)
                        .Compositor();
                info.control.Fill(winrt::make<XamlBlurBrush>(
                    std::move(compositor), 12.0f, TintFloat(0x88), 0.04f));
                break;
            }
            default:
                break;
            }
        }
    } catch (...) {
        // 单个任务栏失败不影响其它显示器，也不把异常抛回资源管理器。
    }
    info.applying = false;
}

void ApplyAll() {
    for (auto& [handle, info] : g_backgrounds) {
        ApplyTo(info);
    }
}

// 工作窗口运行在宿主的专用线程上；XAML 只能由资源管理器的 XAML 线程操作，
// 所以把应用请求排进该线程的 DispatcherQueue。
void RequestApply(int effect) {
    g_effect.store(effect);
    wus::DispatcherQueue queue{nullptr};
    {
        std::lock_guard lock(g_xamlMutex);
        queue = g_xamlQueue;
    }
    if (queue) queue.TryEnqueue([] { ApplyAll(); });
}

void CaptureXamlQueue() {
    std::lock_guard lock(g_xamlMutex);
    if (g_xamlQueue) return;
    auto queue = wus::DispatcherQueue::GetForCurrentThread();
    if (queue) g_xamlQueue = std::move(queue);
}

void RegisterBackground(InstanceHandle handle, wuxs::Rectangle rect, bool border) {
    if (!rect) return;
    auto [it, inserted] = g_backgrounds.try_emplace(handle);
    BackgroundInfo& info = it->second;
    info.control = rect;
    info.border = border;
    if (!info.original) info.original = rect.Fill();
    if (inserted) {
        info.token = rect.RegisterPropertyChangedCallback(
            wuxs::Shape::FillProperty(),
            [handle](const wux::DependencyObject&,
                     const wux::DependencyProperty&) {
                const auto found = g_backgrounds.find(handle);
                if (found != g_backgrounds.end() && !found->second.applying &&
                    !found->second.original) {
                    // 系统初始化任务栏时会先给一个空 Fill，稍后才填入真正画笔。
                    found->second.original = found->second.control.Fill();
                }
            });
    }
    ApplyTo(info);
}

void UnregisterBackground(InstanceHandle handle) {
    const auto it = g_backgrounds.find(handle);
    if (it == g_backgrounds.end()) return;
    if (it->second.control && it->second.token != 0) {
        it->second.control.UnregisterPropertyChangedCallback(
            wuxs::Shape::FillProperty(), it->second.token);
    }
    g_backgrounds.erase(it);
}

struct VisualTreeWatcher
    : winrt::implements<VisualTreeWatcher, IVisualTreeServiceCallback2,
                        winrt::non_agile> {
    explicit VisualTreeWatcher(winrt::com_ptr<IXamlDiagnostics> diagnostics)
        : m_diagnostics(std::move(diagnostics)) {}

    void Start() {
        auto self = get_strong();
        std::thread([self]() {
            try {
                const auto service =
                    self->m_diagnostics.as<IVisualTreeService3>();
                service->AdviseVisualTreeChange(self.get());
            } catch (...) {
            }
        }).detach();
    }

    template <typename T>
    T FromHandle(InstanceHandle handle) {
        wf::IInspectable object{nullptr};
        winrt::check_hresult(m_diagnostics->GetIInspectableFromHandle(
            handle, reinterpret_cast<::IInspectable**>(winrt::put_abi(object))));
        return object.as<T>();
    }

    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(
        ParentChildRelation relation, VisualElement element,
        VisualMutationType mutationType) override try {
        CaptureXamlQueue();

        if (mutationType == Remove) {
            UnregisterBackground(element.Handle);
            return S_OK;
        }

        const std::wstring_view type(element.Type ? element.Type : L"");
        if (type != winrt::name_of<wuxs::Rectangle>()) return S_OK;

        const std::wstring_view name(element.Name ? element.Name : L"");
        const bool fill = name == L"BackgroundFill";
        const bool stroke = name == L"BackgroundStroke";
        if (!fill && !stroke) return S_OK;

        if (!relation.Parent) return S_OK;
        wux::FrameworkElement parent{nullptr};
        try {
            parent = FromHandle<wux::FrameworkElement>(relation.Parent);
        } catch (...) {
            return S_OK;
        }
        if (!FindParent(L"TaskbarFrame", parent)) return S_OK;

        try {
            RegisterBackground(element.Handle,
                               FromHandle<wuxs::Rectangle>(element.Handle), stroke);
        } catch (...) {
        }
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }

    HRESULT STDMETHODCALLTYPE OnElementStateChanged(
        InstanceHandle, VisualElementState, LPCWSTR) noexcept override {
        return S_OK;
    }

private:
    static wux::FrameworkElement FindParent(std::wstring_view name,
                                            wux::FrameworkElement element) {
        if (!element) return nullptr;
        const auto parent = wux::Media::VisualTreeHelper::GetParent(element)
                                .try_as<wux::FrameworkElement>();
        if (!parent) return nullptr;
        if (parent.Name() == name) return parent;
        return FindParent(name, parent);
    }

    winrt::com_ptr<IXamlDiagnostics> m_diagnostics;
};

winrt::com_ptr<VisualTreeWatcher> g_watcher;

void WatchProcess(DWORD pid) {
    if (g_watchStarted.exchange(true)) return;
    std::thread([pid]() {
        HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (process) {
            WaitForSingleObject(process, INFINITE);
            CloseHandle(process);
        }
        if (const HWND worker = g_worker.load()) {
            PostMessageW(worker, RegisterWindowMessageW(kTaskbarRestoreMessage), 0,
                         0);
        }
    }).detach();
}

LRESULT CALLBACK WorkerProc(HWND window, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    static const UINT applyMessage =
        RegisterWindowMessageW(kTaskbarApplyMessage);
    static const UINT restoreMessage =
        RegisterWindowMessageW(kTaskbarRestoreMessage);
    static const UINT watchMessage =
        RegisterWindowMessageW(kTaskbarWatchMessage);

    if (applyMessage && message == applyMessage) {
        RequestApply(static_cast<int>(wParam));
        return 1;
    }
    if (restoreMessage && message == restoreMessage) {
        RequestApply(kTaskbarEffectSystem);
        return 1;
    }
    if (watchMessage && message == watchMessage) {
        WatchProcess(static_cast<DWORD>(wParam));
        return 1;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void EnsureWorker() {
    const HWND existing = g_worker.load();
    if (existing && IsWindow(existing)) return;
    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.lpfnWndProc = WorkerProc;
    windowClass.hInstance = g_hinst;
    windowClass.lpszClassName = kTaskbarHostClass;
    RegisterClassExW(&windowClass);  // 已注册时直接复用。
    const HWND window =
        CreateWindowExW(0, kTaskbarHostClass, L"WinIsland Taskbar Host", 0, 0,
                        0, 0, 0, HWND_MESSAGE, nullptr, g_hinst, nullptr);
    g_worker.store(window);
}

// 专用线程：消息窗口的生命周期与线程绑定，必须有一个长期存活的线程来拥有它。
// 用 PeekMessage 循环而不是阻塞的 GetMessage，便于在窗口意外消失时自愈。
DWORD WINAPI WorkerThreadProc(void*) {
    // 等 XAML 诊断把 DLL 永久钉在 explorer 进程之后再建窗口；否则主程序会在
    // 我们还没就绪时卸掉钩子，导致 DLL 被卸载、工作线程随之退出。
    if (g_tapReadyEvent) WaitForSingleObject(g_tapReadyEvent, INFINITE);
    EnsureWorker();
    MSG message{};
    for (;;) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) return 0;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        const HWND worker = g_worker.load();
        if (!worker || !IsWindow(worker)) EnsureWorker();

        MsgWaitForMultipleObjects(0, nullptr, FALSE, 1000, QS_ALLINPUT);
    }
}

class TAPSite : public winrt::implements<TAPSite, IObjectWithSite,
                                         winrt::non_agile> {
public:
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override try {
        m_site.copy_from(site);
        if (!m_site) return S_OK;

        g_watcher = winrt::make_self<VisualTreeWatcher>(
            m_site.as<IXamlDiagnostics>());
        if (g_watcher) g_watcher->Start();
        if (g_tapReadyEvent) SetEvent(g_tapReadyEvent);
        return S_OK;
    } catch (...) {
        return winrt::to_hresult();
    }

    HRESULT STDMETHODCALLTYPE GetSite(REFIID riid, void** site) noexcept override {
        return m_site.as(riid, site);
    }

private:
    winrt::com_ptr<IUnknown> m_site;
};

class TAPFactory : public winrt::implements<TAPFactory, IClassFactory> {
public:
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID riid,
                                             void** object) noexcept override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        try {
            return winrt::make<TAPSite>().as(riid, object);
        } catch (...) {
            return winrt::to_hresult();
        }
    }

    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override { return S_OK; }
};

using PFN_INITIALIZE_XAML_DIAGNOSTICS_EX =
    decltype(&InitializeXamlDiagnosticsEx);

std::wstring ModulePath() {
    std::wstring path(32768, L'\0');
    const DWORD length =
        GetModuleFileNameW(g_hinst, path.data(), static_cast<DWORD>(path.size()));
    path.resize(length);
    return path;
}

DWORD WINAPI InstallTAP(void*) {
    // 让 DllMain 先退出加载器锁，再加载 XAML 与执行 COM。
    Sleep(100);
    const std::wstring dllPath = ModulePath();
    if (dllPath.empty()) return 1;

    HMODULE xaml = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr,
                                  LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!xaml) return 2;
    const auto initialize = reinterpret_cast<PFN_INITIALIZE_XAML_DIAGNOSTICS_EX>(
        GetProcAddress(xaml, "InitializeXamlDiagnosticsEx"));
    if (!initialize) return 3;

    // 每次尝试都换一个线程，因为 XAML 诊断在每个线程上只能初始化一次。
    for (int attempt = 1; attempt <= 20; ++attempt) {
        HRESULT result = E_FAIL;
        const std::wstring connection =
            L"VisualDiagConnection" + std::to_wstring(attempt);
        std::thread([&result, initialize, connection, dllPath]() {
            result = initialize(connection.c_str(), GetCurrentProcessId(), nullptr,
                                dllPath.c_str(), kTAPSiteClsid, nullptr);
        }).join();
        if (SUCCEEDED(result)) return 0;
        Sleep(500);
    }
    return 4;
}

}  // namespace

STDAPI DllGetClassObject(REFCLSID classId, REFIID interfaceId, LPVOID* object) {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (classId != kTAPSiteClsid) return CLASS_E_CLASSNOTAVAILABLE;
    try {
        return winrt::make<TAPFactory>().as(interfaceId, object);
    } catch (...) {
        return winrt::to_hresult();
    }
}

STDAPI DllCanUnloadNow() {
    return S_FALSE;  // 注入后由 XAML 诊断长期持有，不主动卸载。
}

extern "C" __declspec(dllexport) LRESULT CALLBACK WinIslandTaskbarHookProc(
    int code, WPARAM wParam, LPARAM lParam) {
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hinst = instance;
        DisableThreadLibraryCalls(instance);

        wchar_t executable[MAX_PATH]{};
        if (!GetModuleFileNameW(nullptr, executable, MAX_PATH)) return TRUE;
        const wchar_t* file = executable;
        for (const wchar_t* cursor = executable; *cursor; ++cursor) {
            if (*cursor == L'\\' || *cursor == L'/') file = cursor + 1;
        }
        if (_wcsicmp(file, L"explorer.exe") != 0) return TRUE;

        g_tapReadyEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

        HANDLE workerThread =
            CreateThread(nullptr, 0, WorkerThreadProc, nullptr, 0, nullptr);
        if (workerThread) CloseHandle(workerThread);
        HANDLE installThread =
            CreateThread(nullptr, 0, InstallTAP, nullptr, 0, nullptr);
        if (installThread) CloseHandle(installThread);
    }
    return TRUE;
}
