#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "dock_popup.h"

#include "app_dock.h"
#include "app_window.h"
#include "dock_layout.h"
#include "drawing.h"
#include "icons.h"
#include "layered_surface.h"
#include "render_state.h"
#include "ui_theme.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>

using namespace Gdiplus;

// 应用文件夹弹层里：按住这么久之后移动，才算拖动（防止单击被误判为拖动）
constexpr ULONGLONG kPopupDragHoldMs = 250;

// ---- 弹层状态 ----
HWND g_dockPopup = nullptr;
DockPopupType g_dockPopupType = DockPopupType::None;
std::wstring g_dockPopupTitle;
std::vector<DockPopupEntry> g_dockPopupEntries;
std::vector<DockItem> g_dockPopupFolderContents;
std::vector<std::pair<std::wstring, std::vector<DockItem>>> g_dockPopupFolderTrail;
std::vector<RECT> g_dockPopupEntryRects;
RECT g_dockPopupFooterRect{};
RECT g_dockPopupMoreRect{};
int g_dockPopupWidth = 0;
int g_dockPopupHeight = 0;
int g_dockPopupAnchorX = 0;
int g_dockPopupArrowX = 0;
int g_dockPopupPage = 0;
int g_dockPopupHoverIndex = -1;
bool g_dockPopupOpenDownloadsHover = false;
int g_dockPopupFolderIndex = -1;

// 弹层内拖拽
bool g_popupDragging = false;
int g_popupDragSource = -1;
int g_popupDragTarget = -1;
POINT g_popupDragPoint{};      // 弹层客户区坐标（逻辑像素），拖动时跟随鼠标
POINT g_popupDragOrigin{};     // 按下时的起点，用于判定"是否构成拖拽"
ULONGLONG g_popupDragStartTick = 0;
bool g_popupDragOutside = false;
int g_popupDragDockX = -1;
bool g_popupDragOverDock = false;

void CommitInlineTitleEdit(bool accept);
void ResetPopupDragState();

void ReleaseDockPopupIcons() {
    for (DockPopupEntry& entry : g_dockPopupEntries) {
        delete entry.icon;
        entry.icon = nullptr;
    }
}

void LoadDockPopupPageIcons() {
    ReleaseDockPopupIcons();
    const size_t first = static_cast<size_t>(g_dockPopupPage * DockPopupPageSize(g_dockPopupType));
    const size_t last = std::min(g_dockPopupEntries.size(), first + DockPopupPageSize(g_dockPopupType));
    for (size_t index = first; index < last; ++index) {
        DockPopupEntry& entry = g_dockPopupEntries[index];
        if (g_dockPopupType == DockPopupType::Stack) {
            entry.icon = LoadStackPreview(entry.path, entry.isDirectory);
        } else if (entry.isFolder) {
            DockItem folder{ entry.name, L"", L"", Color(255, 98, 133, 180), L'F',
                             DockEntryType::Folder, entry.children };
            entry.icon = CreateFolderDockIcon(folder);
        } else {
            DockItem item{ entry.name, entry.path, entry.path, Color(255, 76, 98, 128),
                           entry.name.empty() ? L'A' : entry.name.front() };
            entry.icon = LoadDockItemIcon(item);
        }
    }
}

void ShowDockPopupWindow() {
    if (g_dockPopupType == DockPopupType::None || !g_dock) return;
    const int width = g_dockPopupType == DockPopupType::Stack
        ? kDockPopupStackWidth : kDockPopupFolderWidth;
    const int height = DockPopupBodyHeight(g_dockPopupType) + kDockPopupArrowHeight;
    RECT dockRect{};
    if (!GetWindowRect(g_dock, &dockRect)) return;
    HMONITOR monitor = MonitorFromWindow(g_dock, MONITOR_DEFAULTTONEAREST);
    MONITORINFO monitorInfo{ sizeof(monitorInfo) };
    GetMonitorInfoW(monitor, &monitorInfo);
    const RECT work = monitorInfo.rcWork;
    const int physicalWidth = ScalePx(width);
    const int physicalHeight = ScalePx(height);
    int x = static_cast<int>(dockRect.left) + ScalePx(g_dockPopupAnchorX) - physicalWidth / 2;
    const int minX = static_cast<int>(work.left) + ScalePx(8);
    const int maxX = std::max(minX, static_cast<int>(work.right) - physicalWidth - ScalePx(8));
    x = std::clamp(x, minX, maxX);
    const int arrowTipY = static_cast<int>(dockRect.top) +
                          ScalePx(kDockBaseY - kDockIconSize - 3);
    int y = std::max(static_cast<int>(work.top) + ScalePx(4), arrowTipY - physicalHeight);
    g_dockPopupArrowX = std::clamp(
        UnscalePx(static_cast<int>(dockRect.left) + ScalePx(g_dockPopupAnchorX) - x),
        24, width - 24);
    g_dockPopupWidth = width;
    g_dockPopupHeight = height;

    if (!g_dockPopup) {
        const DWORD extendedStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        g_dockPopup = CreateWindowExW(extendedStyle, L"MacIslandNativeWindow",
            L"MacIsland Dock Popup", WS_POPUP, x, y, physicalWidth, physicalHeight,
            g_dock, nullptr, GetModuleHandleW(nullptr),
            reinterpret_cast<void*>(static_cast<LONG_PTR>(WindowKind::DockPopup)));
    }
    if (!g_dockPopup) return;
    // 弹层是临时浮层：Dock 本身留在桌面层，但弹层必须盖在普通应用窗口之上，
    // 否则打开文件夹时会被前台窗口挡住。
    SetWindowPos(g_dockPopup, HWND_TOPMOST, x, y, physicalWidth, physicalHeight,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(g_dock, kDockPopupPollTimerId, kDockPopupPollMs, nullptr);
    RenderDockPopup(g_dockPopup);
}

void SetDockPopupFolderContents(const std::vector<DockItem>& children,
                                const std::wstring& title) {
    ReleaseDockPopupIcons();
    g_dockPopupEntries.clear();
    g_dockPopupFolderContents = children;
    g_dockPopupType = DockPopupType::Folder;
    g_dockPopupTitle = title.empty() ? L"应用文件夹" : title;
    g_dockPopupPage = 0;
    g_dockPopupHoverIndex = -1;
    g_dockPopupOpenDownloadsHover = false;
    for (const DockItem& child : children) {
        DockPopupEntry entry;
        entry.name = child.name;
        entry.path = child.command;
        entry.isFolder = child.type == DockEntryType::Folder;
        entry.children = child.children;
        g_dockPopupEntries.push_back(std::move(entry));
    }
    LoadDockPopupPageIcons();
}

void OpenDockFolderPopup(int folderIndex, int anchorX) {
    if (folderIndex < 0 || folderIndex >= static_cast<int>(g_dockItems.size()) ||
        g_dockItems[folderIndex].type != DockEntryType::Folder) return;
    const DockItem& folder = g_dockItems[folderIndex];
    CloseDockPopup();
    g_dockPopupFolderTrail.clear();
    g_dockPopupAnchorX = anchorX;
    g_dockPopupFolderIndex = folderIndex;
    SetDockPopupFolderContents(folder.children, folder.name);
    ShowDockPopupWindow();
}

void OpenDockStackPopup() {
    CloseDockPopup();
    g_dockPopupType = DockPopupType::Stack;
    g_dockPopupTitle = L"下载";
    g_dockPopupPage = 0;
    g_dockPopupAnchorX = static_cast<int>(DockSpecialCenter(g_dockItems.size(), DockSpecial::Stack));
    if (!g_downloadsPath.empty()) {
        WIN32_FIND_DATAW data{};
        const std::wstring pattern = g_downloadsPath + L"\\*";
        HANDLE find = FindFirstFileW(pattern.c_str(), &data);
        std::vector<std::pair<FILETIME, WIN32_FIND_DATAW>> recent;
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
                const auto position = std::find_if(recent.begin(), recent.end(), [&](const auto& entry) {
                    return CompareFileTime(&data.ftLastWriteTime, &entry.first) > 0;
                });
                recent.insert(position, { data.ftLastWriteTime, data });
                if (recent.size() > 18) recent.pop_back();
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        for (const auto& item : recent) {
            DockPopupEntry entry;
            entry.name = item.second.cFileName;
            entry.path = g_downloadsPath + L"\\" + entry.name;
            entry.isDirectory = (item.second.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            g_dockPopupEntries.push_back(std::move(entry));
        }
    }
    LoadDockPopupPageIcons();
    ShowDockPopupWindow();
}

// ---- 弹层标题原地重命名：用无边框输入框盖住标题条，回车确认 / Esc 取消 ----
// 这些状态在 CloseDockPopup() 里也要用到，所以提前声明。
HWND g_inlineEditHost = nullptr;
HWND g_inlineEdit = nullptr;
WNDPROC g_inlineEditOldProc = nullptr;
bool g_inlineEditClosing = false;
bool g_dockPopupTitleEditing = false;
int g_inlineEditFolderIndex = -1;
constexpr COLORREF kInlineFieldColor = RGB(246, 244, 247);

void CloseDockPopup() {
    // 关闭弹层时一并收尾拖拽与原地编辑：否则 Dock 会一直保持置顶，
    // 残留的拖拽源还会让下一次打开的弹层误入拖动状态。
    if (g_dockPopupTitleEditing) CommitInlineTitleEdit(true);
    ResetPopupDragState();
    KillTimer(g_dock, kDockPopupPollTimerId);
    HWND popup = g_dockPopup;
    g_dockPopup = nullptr;
    ReleaseDockPopupIcons();
    g_dockPopupEntries.clear();
    g_dockPopupEntryRects.clear();
    g_dockPopupFolderContents.clear();
    g_dockPopupFolderTrail.clear();
    g_dockPopupType = DockPopupType::None;
    g_dockPopupTitle.clear();
    g_dockPopupPage = 0;
    g_dockPopupHoverIndex = -1;
    g_dockPopupOpenDownloadsHover = false;
    g_dockPopupFolderIndex = -1;
    g_dockPopupWidth = 0;
    g_dockPopupHeight = 0;
    g_dockPopupArrowX = 0;
    if (popup && IsWindow(popup)) DestroyWindow(popup);
}

void BeginInlineTitleEdit();

LRESULT CALLBACK InlineTitleHostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_CTLCOLOREDIT) {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetBkColor(dc, kInlineFieldColor);
        SetTextColor(dc, RGB(37, 39, 46));
        static HBRUSH fieldBrush = CreateSolidBrush(kInlineFieldColor);
        return reinterpret_cast<LRESULT>(fieldBrush);
    }
    if (message == WM_CLOSE) {
        CommitInlineTitleEdit(false);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

LRESULT CALLBACK InlineTitleEditProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_KEYDOWN) {
        if (wParam == VK_RETURN) { CommitInlineTitleEdit(true); return 0; }
        if (wParam == VK_ESCAPE) { CommitInlineTitleEdit(false); return 0; }
    }
    if (message == WM_KILLFOCUS) {
        CommitInlineTitleEdit(true);
        return 0;
    }
    return CallWindowProcW(g_inlineEditOldProc, window, message, wParam, lParam);
}

void BeginInlineTitleEdit() {
    if (g_dockPopupTitleEditing || !g_dockPopup ||
        g_dockPopupType != DockPopupType::Folder || !g_dockPopupFolderTrail.empty()) return;
    const int index = g_dockPopupFolderIndex;
    if (index < 0 || index >= static_cast<int>(g_dockItems.size()) ||
        g_dockItems[index].type != DockEntryType::Folder) return;

    KillTimer(g_dock, kDockPopupPollTimerId);
    g_dockPopupTitleEditing = true;
    g_inlineEditFolderIndex = index;
    RenderDockPopup(g_dockPopup);

    RECT popupRect{};
    if (!GetWindowRect(g_dockPopup, &popupRect)) {
        g_dockPopupTitleEditing = false;
        return;
    }
    const int fieldX = ScalePx(14);
    const int fieldY = ScalePx(4);
    const int fieldWidth = std::max(ScalePx(60), ScalePx(g_dockPopupWidth) - ScalePx(28));
    const int fieldHeight = ScalePx(34);

    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool hostClassReady = false;
    if (!hostClassReady) {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = InlineTitleHostProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_IBEAM);
        windowClass.lpszClassName = L"MacIslandInlineEdit";
        hostClassReady = RegisterClassExW(&windowClass) != 0;
        if (!hostClassReady) {
            g_dockPopupTitleEditing = false;
            return;
        }
    }
    g_inlineEditHost = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"MacIslandInlineEdit", L"",
                                       WS_POPUP, popupRect.left + fieldX, popupRect.top + fieldY,
                                       fieldWidth, fieldHeight, g_dockPopup, nullptr, instance, nullptr);
    if (!g_inlineEditHost) {
        g_dockPopupTitleEditing = false;
        return;
    }
    g_inlineEdit = CreateWindowExW(0, L"EDIT", g_dockItems[index].name.c_str(),
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_CENTER | ES_AUTOHSCROLL,
                                   ScalePx(2), ScalePx(2), fieldWidth - ScalePx(4),
                                   fieldHeight - ScalePx(4), g_inlineEditHost, nullptr,
                                   instance, nullptr);
    if (g_inlineEdit) {
        static HFONT titleFont = CreateFontW(-ScalePx(18), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                             DEFAULT_PITCH, L"Microsoft YaHei UI");
        if (titleFont) SendMessageW(g_inlineEdit, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont), TRUE);
        SendMessageW(g_inlineEdit, EM_SETLIMITTEXT, 32, 0);
        SendMessageW(g_inlineEdit, EM_SETSEL, 0, -1);
        g_inlineEditOldProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            g_inlineEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(InlineTitleEditProc)));
    }
    ShowWindow(g_inlineEditHost, SW_SHOW);
    // 弹层本身是 WS_EX_NOACTIVATE，直接 SetForegroundWindow 常被拒；
    // 临时挂到前台线程的输入队列上，才能把键盘焦点交给输入框（中文输入法也依赖它）。
    HWND foreground = GetForegroundWindow();
    const DWORD foregroundThread = foreground
        ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD currentThread = GetCurrentThreadId();
    const bool attached = foregroundThread != 0 && foregroundThread != currentThread &&
        AttachThreadInput(foregroundThread, currentThread, TRUE) != FALSE;
    SetForegroundWindow(g_inlineEditHost);
    BringWindowToTop(g_inlineEditHost);
    SetFocus(g_inlineEdit);
    if (attached) AttachThreadInput(foregroundThread, currentThread, FALSE);
}

void CommitInlineTitleEdit(bool accept) {
    if (!g_inlineEditHost || g_inlineEditClosing) return;
    g_inlineEditClosing = true;
    wchar_t buffer[128]{};
    if (g_inlineEdit) GetWindowTextW(g_inlineEdit, buffer, 128);
    const int index = g_inlineEditFolderIndex;
    if (g_inlineEdit && g_inlineEditOldProc) {
        SetWindowLongPtrW(g_inlineEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_inlineEditOldProc));
    }
    DestroyWindow(g_inlineEditHost);
    g_inlineEditHost = nullptr;
    g_inlineEdit = nullptr;
    g_inlineEditOldProc = nullptr;
    g_inlineEditFolderIndex = -1;
    if (accept && buffer[0] != L'\0' && index >= 0 &&
        index < static_cast<int>(g_dockItems.size()) &&
        g_dockItems[index].name != buffer) {
        g_dockItems[index].name = buffer;
        g_dockPopupTitle = g_dockItems[index].name;
        SaveDockItems();
    }
    g_inlineEditClosing = false;
    g_dockPopupTitleEditing = false;
    if (g_dockPopup) {
        SetTimer(g_dock, kDockPopupPollTimerId, kDockPopupPollMs, nullptr);
        RenderDockPopup(g_dockPopup);
    }
    Render(g_dock, WindowKind::Dock);
}

// ---- 应用文件夹弹层内的拖拽：重排 / 拖回 Dock ----
// 目标位置 = 鼠标所在格子的下标；空位或越界时用入口顺序落位。
int DockPopupEntryAt(int x, int y) {
    for (size_t index = 0; index < g_dockPopupEntryRects.size(); ++index) {
        if (PtInRect(&g_dockPopupEntryRects[index], POINT{ x, y })) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

// 拖动图标经过 Dock 时，要让 Dock 显示在弹层之上，否则弹层玻璃会把落点图标盖住，
// 看不清楚要插到哪里。这里在拖拽期间临时把 Dock 提到弹层前面。
bool g_dockRaisedForDrag = false;

void RaiseDockOverPopup(bool raise) {
    if (raise == g_dockRaisedForDrag) return;
    if (!g_dock) return;
    if (raise) {
        SetWindowPos(g_dock, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_dockRaisedForDrag = true;
    } else {
        // Dock 回到普通层（不置顶），弹层继续保持置顶
        SetWindowPos(g_dock, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_dockRaisedForDrag = false;
    }
}

void ResetPopupDragState() {
    // 只有真正进入过拖拽才需要重绘 Dock 清插入标记；普通点击不必重绘
    const bool wasDragging = g_popupDragging;
    if (g_dockPopup && GetCapture() == g_dockPopup) ReleaseCapture();
    RaiseDockOverPopup(false);
    g_popupDragging = false;
    g_popupDragSource = -1;
    g_popupDragTarget = -1;
    g_popupDragOutside = false;
    g_popupDragOrigin = POINT{};
    g_popupDragDockX = -1;
    g_popupDragOverDock = false;
    // 清掉 Dock 上残留的插入标记
    if (wasDragging && g_dock) Render(g_dock, WindowKind::Dock);
}

// 把弹层里的拖拽结果写回 g_dockItems 里对应的文件夹
void CommitPopupReorder(int source, int target) {
    if (g_dockPopupFolderIndex < 0 ||
        g_dockPopupFolderIndex >= static_cast<int>(g_dockItems.size())) return;
    if (g_dockItems[g_dockPopupFolderIndex].type != DockEntryType::Folder) return;
    std::vector<DockItem>& children = g_dockItems[g_dockPopupFolderIndex].children;
    if (source < 0 || source >= static_cast<int>(children.size())) return;
    // 注意：弹层一页可能只显示一部分，这里用绝对下标换算成文件夹内的真实下标
    const int absoluteSource = g_dockPopupPage * DockPopupPageSize(g_dockPopupType) + source;
    if (absoluteSource < 0 || absoluteSource >= static_cast<int>(children.size())) return;
    int absoluteTarget = target < 0
        ? static_cast<int>(children.size()) - 1
        : g_dockPopupPage * DockPopupPageSize(g_dockPopupType) + target;
    absoluteTarget = std::clamp(absoluteTarget, 0, static_cast<int>(children.size()) - 1);
    if (absoluteSource == absoluteTarget) return;
    DockItem moved = std::move(children[absoluteSource]);
    children.erase(children.begin() + absoluteSource);
    children.insert(children.begin() + absoluteTarget, std::move(moved));
    SaveDockItems();
    ReloadDockIcons();
    // SetDockPopupFolderContents 会把页码重置到第 1 页，这里保留用户当前页
    const int keepPage = g_dockPopupPage;
    SetDockPopupFolderContents(children, g_dockPopupTitle);
    g_dockPopupPage = keepPage;
    LoadDockPopupPageIcons();
    Render(g_dock, WindowKind::Dock);
}

// 拖到弹层外面松手：把应用移出文件夹，插到 Dock 应用区末尾
// 把应用移出文件夹，插入位置取决于松手时鼠标在 Dock 上的水平位置；
// 不在 Dock 上时追加到末尾。
void CommitPopupDragOut(int source) {
    if (g_dockPopupFolderIndex < 0 ||
        g_dockPopupFolderIndex >= static_cast<int>(g_dockItems.size())) return;
    if (g_dockItems[g_dockPopupFolderIndex].type != DockEntryType::Folder) return;
    std::vector<DockItem>& children = g_dockItems[g_dockPopupFolderIndex].children;
    const int absoluteSource = g_dockPopupPage * DockPopupPageSize(g_dockPopupType) + source;
    if (absoluteSource < 0 || absoluteSource >= static_cast<int>(children.size())) return;

    // 先算插入点：把鼠标屏幕坐标转成 Dock 客户区（逻辑像素），
    // 再换算成"插入到第几个应用之前"
    int insertIndex = -1;
    POINT cursor{};
    if (GetCursorPos(&cursor) && g_dock) {
        POINT client = cursor;
        ScreenToClient(g_dock, &client);
        client.x = UnscalePx(client.x);
        client.y = UnscalePx(client.y);
        RECT dockClient{};
        if (GetClientRect(g_dock, &dockClient)) {
            const int dockWidthLogical = UnscalePx(dockClient.right);
            if (client.x >= 0 && client.y >= 0 && client.y <= kDockH &&
                client.x < DockLeftSectionWidth(g_dockItems.size())) {
                // 找到离鼠标最近的图标中心，插到它前面或后面
                insertIndex = static_cast<int>(g_dockItems.size());
                for (int i = 0; i < static_cast<int>(g_dockItems.size()); ++i) {
                    if (client.x < DockItemCenter(g_dockItems.size(), i)) {
                        insertIndex = i;
                        break;
                    }
                }
            }
            (void)dockWidthLogical;
        }
    }

    DockItem removed = std::move(children[absoluteSource]);
    children.erase(children.begin() + absoluteSource);
    const int folderIndex = g_dockPopupFolderIndex;
    // 文件夹空了就一并移除，否则它会在 Dock 上留一个空壳。
    // 注意：先记住结果——erase 之后 children 引用就悬垂了。
    const bool folderRemoved = children.empty();
    if (folderRemoved) {
        g_dockItems.erase(g_dockItems.begin() + folderIndex);
        CloseDockPopup();
    } else {
        SetDockPopupFolderContents(children, g_dockPopupTitle);
    }
    // 文件夹被移除后，它之前的位置会让后面的下标整体前移，插入点要相应修正
    if (insertIndex < 0) {
        g_dockItems.push_back(std::move(removed));
    } else {
        // insertIndex 是基于"旧列表"算的；文件夹已删除时，落在它后面的目标下标要减 1
        int target = insertIndex;
        if (folderRemoved && folderIndex < insertIndex) --target;
        target = std::clamp(target, 0, static_cast<int>(g_dockItems.size()));
        g_dockItems.insert(g_dockItems.begin() + target, std::move(removed));
    }
    SaveDockItems();
    ReloadDockIcons();
    UpdateWindowPosition(g_dock, WindowKind::Dock);
    Render(g_dock, WindowKind::Dock);
    if (g_dockPopup) RenderDockPopup(g_dockPopup);
}

void HandleDockPopupClick(int x, int y) {
    if (!g_dockPopup || g_dockPopupType == DockPopupType::None) return;
    // 标题正在原地编辑时，点击弹层其它位置视为"确认并结束编辑"，不触发跳转
    if (g_dockPopupTitleEditing) {
        CommitInlineTitleEdit(true);
        return;
    }
    const int bodyHeight = DockPopupBodyHeight(g_dockPopupType);
    if (g_dockPopupType == DockPopupType::Folder &&
        !g_dockPopupFolderTrail.empty() && y < 42 && x < 48) {
        auto previous = std::move(g_dockPopupFolderTrail.back());
        g_dockPopupFolderTrail.pop_back();
        SetDockPopupFolderContents(previous.second, previous.first);
        RenderDockPopup(g_dockPopup);
        return;
    }
    // 点弹层顶部标题条即原地改名（子文件夹视图里标题是导航标题，不改）
    if (g_dockPopupType == DockPopupType::Folder && g_dockPopupFolderTrail.empty() &&
        !g_dockPopupTitleEditing && g_dockPopupFolderIndex >= 0 &&
        g_dockPopupFolderIndex < static_cast<int>(g_dockItems.size()) &&
        g_dockItems[g_dockPopupFolderIndex].type == DockEntryType::Folder &&
        y >= 0 && y <= 42 && x >= 16 && x <= g_dockPopupWidth - 16) {
        BeginInlineTitleEdit();
        return;
    }
    if (g_dockPopupType == DockPopupType::Stack &&
        PtInRect(&g_dockPopupMoreRect, POINT{ x, y })) {
        const std::wstring downloads = g_downloadsPath;
        CloseDockPopup();
        if (!downloads.empty()) StartLaunchTarget(downloads);
        return;
    }

    if (y >= bodyHeight - 34 && y < bodyHeight) {
        const int pageCount = std::max(1, static_cast<int>(
            (g_dockPopupEntries.size() + DockPopupPageSize(g_dockPopupType) - 1) / DockPopupPageSize(g_dockPopupType)));
        int newPage = g_dockPopupPage;
        if (g_dockPopupType == DockPopupType::Folder) {
            if (x >= 98 && x < 132) newPage = std::max(0, newPage - 1);
            else if (x >= 180 && x < 218) newPage = std::min(pageCount - 1, newPage + 1);
        } else {
            if (x < 42) newPage = std::max(0, newPage - 1);
            else if (x >= 99 && x < 140) newPage = std::min(pageCount - 1, newPage + 1);
        }
        if (newPage != g_dockPopupPage) {
            g_dockPopupPage = newPage;
            g_dockPopupHoverIndex = -1;
            LoadDockPopupPageIcons();
            RenderDockPopup(g_dockPopup);
        }
        return;
    }

    for (size_t index = 0; index < g_dockPopupEntryRects.size(); ++index) {
        if (!PtInRect(&g_dockPopupEntryRects[index], POINT{ x, y })) continue;
        DockPopupEntry& entry = g_dockPopupEntries[index];
        if (g_dockPopupType == DockPopupType::Folder && entry.isFolder) {
            const std::vector<DockItem> children = entry.children;
            const std::wstring title = entry.name;
            g_dockPopupFolderTrail.emplace_back(g_dockPopupTitle, g_dockPopupFolderContents);
            SetDockPopupFolderContents(children, title);
            ShowDockPopupWindow();
        } else {
            const std::wstring path = entry.path;
            CloseDockPopup();
            if (!path.empty()) StartLaunchTarget(path);
        }
        return;
    }
}

void RenderDockPopup(HWND window) {
    if (!window || g_dockPopupType == DockPopupType::None) return;
    const int width = g_dockPopupWidth;
    const int height = g_dockPopupHeight;
    const int bodyHeight = DockPopupBodyHeight(g_dockPopupType);
    if (width <= 0 || height <= 0) return;
    const int physicalWidth = ScalePx(width);
    const int physicalHeight = ScalePx(height);
    // 直接画进分层窗口复用的 DIB，省掉每帧新建整张 Bitmap + LockBits 拷贝
    if (!g_layeredSurface.Ensure(physicalWidth, physicalHeight)) return;
    {
    Bitmap canvas(physicalWidth, physicalHeight, g_layeredSurface.width * 4,
                  PixelFormat32bppPARGB, static_cast<BYTE*>(g_layeredSurface.bits));
    if (canvas.GetLastStatus() != Ok) return;
    Graphics graphics(&canvas);
    graphics.SetSmoothingMode(SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    graphics.Clear(Color(0, 0, 0, 0));
    if (g_uiScale != 1.0f) graphics.ScaleTransform(g_uiScale, g_uiScale);

    GraphicsPath shadow;
    AddRoundRect(shadow, 4.0f, 7.0f, static_cast<REAL>(width - 8),
                 static_cast<REAL>(bodyHeight - 5), 24.0f);
    SolidBrush shadowFill(Color(36, 25, 27, 34));
    graphics.FillPath(&shadowFill, &shadow);

    GraphicsPath panel;
    AddRoundRect(panel, 3.0f, 3.0f, static_cast<REAL>(width - 6),
                 static_cast<REAL>(bodyHeight - 5), 23.0f);
    PointF arrowPoints[] = {
        PointF(static_cast<REAL>(g_dockPopupArrowX - 16), static_cast<REAL>(bodyHeight - 8)),
        PointF(static_cast<REAL>(g_dockPopupArrowX), static_cast<REAL>(height - 2)),
        PointF(static_cast<REAL>(g_dockPopupArrowX + 16), static_cast<REAL>(bodyHeight - 8))
    };
    panel.AddPolygon(arrowPoints, 3);
    // 弹层是置顶浮层，会盖在应用窗口上：225 的太透，底下的文字会透上来，
    // 这里用 246 的近实心玻璃保证可读性，仍留一点通透感。
    SolidBrush glass(Color(246, 233, 226, 231));
    Pen border(Color(178, 255, 255, 255), 1.0f);
    graphics.FillPath(&glass, &panel);
    graphics.DrawPath(&border, &panel);
    if (g_dockPopupType == DockPopupType::Folder &&
        !g_dockPopupFolderTrail.empty()) {
        DrawText(graphics, L"‹", 10.0f, 8.0f, 30.0f, 28.0f, 19.0f,
                 Color(228, 53, 61, 73), StringAlignmentCenter);
    }
    if (g_dockPopupTitleEditing) {
        // 原地编辑时，标题位置画成一块浅色输入底板，真实输入框盖在上面
        GraphicsPath field;
        AddRoundRect(field, 14.0f, 4.0f, static_cast<REAL>(width - 28), 34.0f, 10.0f);
        SolidBrush fieldBrush(Color(255, 246, 244, 247));
        graphics.FillPath(&fieldBrush, &field);
    } else {
        DrawText(graphics, g_dockPopupTitle, 18.0f, 9.0f,
                 static_cast<REAL>(width - 36), 27.0f, 17.0f,
                 Color(242, 37, 39, 46), StringAlignmentCenter);
    }

    g_dockPopupEntryRects.assign(g_dockPopupEntries.size(), RECT{});
    const size_t first = static_cast<size_t>(g_dockPopupPage * DockPopupPageSize(g_dockPopupType));
    const size_t last = std::min(g_dockPopupEntries.size(), first + DockPopupPageSize(g_dockPopupType));
    if (g_dockPopupType == DockPopupType::Folder) {
        for (size_t index = first; index < last; ++index) {
            const int local = static_cast<int>(index - first);
            const int column = local % 3;
            const int row = local / 3;
            const REAL cellX = 14.0f + static_cast<REAL>(column) * 96.0f;
            const REAL cellY = 44.0f + static_cast<REAL>(row) * 82.0f;
            g_dockPopupEntryRects[index] = RECT{
                static_cast<LONG>(cellX), static_cast<LONG>(cellY),
                static_cast<LONG>(cellX + 90.0f), static_cast<LONG>(cellY + 80.0f) };
            if (static_cast<int>(index) == g_dockPopupHoverIndex) {
                GraphicsPath hover;
                AddRoundRect(hover, cellX + 5.0f, cellY + 1.0f, 80.0f, 78.0f, 17.0f);
                SolidBrush hoverFill(Color(66, 255, 255, 255));
                graphics.FillPath(&hoverFill, &hover);
            }
            // 拖拽反馈：源格留一个虚位，目标格画一圈高亮边框
            const bool isDragSource = g_popupDragging &&
                static_cast<int>(index) == g_popupDragSource;
            const bool isDragTarget = g_popupDragging && !g_popupDragOutside &&
                static_cast<int>(index) == g_popupDragTarget &&
                g_popupDragTarget != g_popupDragSource;
            if (isDragTarget) {
                GraphicsPath targetFrame;
                AddRoundRect(targetFrame, cellX + 4.0f, cellY, 82.0f, 80.0f, 18.0f);
                SolidBrush targetFill(Color(46, 255, 255, 255));
                graphics.FillPath(&targetFill, &targetFrame);
                Pen targetEdge(Color(210, 128, 205, 255), 2.0f);
                graphics.DrawPath(&targetEdge, &targetFrame);
            }
            const REAL iconX = cellX + 18.0f;
            const REAL iconY = cellY + 2.0f;
            // 文件夹弹层里的图标直接画在玻璃上，不加白色底板（原生图标自带圆角与透明像素）
            if (!isDragSource) {
                DrawPopupBitmapFit(graphics, g_dockPopupEntries[index].icon,
                    RectF(iconX, iconY, 54.0f, 54.0f));
                DrawText(graphics, g_dockPopupEntries[index].name,
                    cellX + 2.0f, cellY + 57.0f, 86.0f, 22.0f, 10.5f,
                    Color(228, 48, 47, 53), StringAlignmentCenter);
            } else {
                // 源格留一个淡色占位框，提示"这个位置空出来了"
                GraphicsPath ghost;
                AddRoundRect(ghost, iconX, iconY, 54.0f, 54.0f, 14.0f);
                SolidBrush ghostFill(Color(30, 255, 255, 255));
                graphics.FillPath(&ghostFill, &ghost);
                Pen ghostEdge(Color(70, 255, 255, 255), 1.0f);
                graphics.DrawPath(&ghostEdge, &ghost);
            }
        }

        // 拖拽中的图标跟随鼠标绘制（画在最上层，所以看得见拖的是什么）。
        // 注意：一旦拖到 Dock 区域上空，Dock 会被提到弹层之上，那时由 Dock 自己
        // 绘制这个图标（见 RenderDockContent），这里就不再画，避免被 Dock 盖住看不见。
        if (g_popupDragging && g_popupDragSource >= 0 && !g_popupDragOverDock &&
            g_popupDragSource < static_cast<int>(g_dockPopupEntries.size())) {
            Bitmap* dragged = g_dockPopupEntries[g_popupDragSource].icon;
            if (dragged) {
                constexpr REAL dragSize = 64.0f;
                const REAL dragX = static_cast<REAL>(g_popupDragPoint.x) - dragSize / 2.0f;
                const REAL dragY = static_cast<REAL>(g_popupDragPoint.y) - dragSize / 2.0f;
                // 拖出弹层时半透明，提示"松手就移出文件夹"
                if (g_popupDragOutside) {
                    ImageAttributes fade;
                    ColorMatrix matrix = {
                        0.7f, 0.0f, 0.0f, 0.0f, 0.0f,
                        0.0f, 0.7f, 0.0f, 0.0f, 0.0f,
                        0.0f, 0.0f, 0.7f, 0.0f, 0.0f,
                        0.0f, 0.0f, 0.0f, 0.7f, 0.0f,
                        0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
                    fade.SetColorMatrix(&matrix, ColorMatrixFlagsDefault, ColorAdjustTypeBitmap);
                    graphics.DrawImage(dragged, RectF(dragX, dragY, dragSize, dragSize),
                                       0.0f, 0.0f, static_cast<REAL>(dragged->GetWidth()),
                                       static_cast<REAL>(dragged->GetHeight()), UnitPixel, &fade);
                } else {
                    graphics.DrawImage(dragged, RectF(dragX, dragY, dragSize, dragSize));
                }
            }
        }
    } else {
        for (size_t index = first; index < last; ++index) {
            const int local = static_cast<int>(index - first);
            const int column = local % 3;
            const int row = local / 3;
            const REAL cellX = 10.0f + static_cast<REAL>(column) * 176.0f;
            const REAL cellY = 45.0f + static_cast<REAL>(row) * 130.0f;
            g_dockPopupEntryRects[index] = RECT{
                static_cast<LONG>(cellX), static_cast<LONG>(cellY),
                static_cast<LONG>(cellX + 172.0f), static_cast<LONG>(cellY + 126.0f) };
            if (static_cast<int>(index) == g_dockPopupHoverIndex) {
                GraphicsPath hover;
                AddRoundRect(hover, cellX, cellY, 172.0f, 126.0f, 13.0f);
                SolidBrush hoverFill(Color(68, 255, 255, 255));
                graphics.FillPath(&hoverFill, &hover);
            }
            GraphicsPath thumbnailFrame;
            AddRoundRect(thumbnailFrame, cellX + 11.0f, cellY + 3.0f,
                         150.0f, 82.0f, 5.0f);
            SolidBrush frameFill(Color(225, 253, 252, 251));
            Pen frameEdge(Color(104, 89, 88, 96), 1.0f);
            graphics.FillPath(&frameFill, &thumbnailFrame);
            DrawPopupBitmapFit(graphics, g_dockPopupEntries[index].icon,
                RectF(cellX + 15.0f, cellY + 7.0f, 142.0f, 74.0f));
            graphics.DrawPath(&frameEdge, &thumbnailFrame);
            DrawText(graphics, g_dockPopupEntries[index].name,
                cellX + 5.0f, cellY + 89.0f, 162.0f, 27.0f, 11.0f,
                Color(235, 45, 44, 51), StringAlignmentCenter);
        }
    }

    g_dockPopupFooterRect = RECT{ 0, bodyHeight - 34, width, bodyHeight };
    if (g_dockPopupType == DockPopupType::Stack) {
        const int pageCount = std::max(1, static_cast<int>(
            (g_dockPopupEntries.size() + 5) / 6));
        DrawText(graphics, L"‹", 12.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 18.0f, Color(225, 63, 65, 73), StringAlignmentCenter);
        DrawText(graphics, std::to_wstring(g_dockPopupPage + 1) + L" / " +
                 std::to_wstring(pageCount), 43.0f, static_cast<REAL>(bodyHeight - 32),
                 56.0f, 28.0f, 10.0f, Color(207, 73, 74, 81), StringAlignmentCenter);
        DrawText(graphics, L"›", 100.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 18.0f, Color(225, 63, 65, 73), StringAlignmentCenter);
        g_dockPopupMoreRect = RECT{ width - 184, bodyHeight - 32, width - 10, bodyHeight - 4 };
        if (g_dockPopupOpenDownloadsHover) {
            GraphicsPath more;
            AddRoundRect(more, static_cast<REAL>(g_dockPopupMoreRect.left),
                static_cast<REAL>(g_dockPopupMoreRect.top),
                static_cast<REAL>(g_dockPopupMoreRect.right - g_dockPopupMoreRect.left),
                static_cast<REAL>(g_dockPopupMoreRect.bottom - g_dockPopupMoreRect.top), 9.0f);
            SolidBrush moreFill(Color(62, 255, 255, 255));
            graphics.FillPath(&moreFill, &more);
        }
        DrawText(graphics, L"在下载文件夹中显示", static_cast<REAL>(g_dockPopupMoreRect.left),
                 static_cast<REAL>(g_dockPopupMoreRect.top),
                 static_cast<REAL>(g_dockPopupMoreRect.right - g_dockPopupMoreRect.left),
                 static_cast<REAL>(g_dockPopupMoreRect.bottom - g_dockPopupMoreRect.top),
                 10.0f, Color(232, 55, 75, 109), StringAlignmentCenter);
    } else {
        const int pageCount = std::max(1, static_cast<int>(
            (g_dockPopupEntries.size() + 8) / 9));
        DrawText(graphics, L"‹", 101.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 17.0f, Color(220, 63, 65, 73), StringAlignmentCenter);
        DrawText(graphics, std::to_wstring(g_dockPopupPage + 1) + L" / " +
                 std::to_wstring(pageCount), 131.0f, static_cast<REAL>(bodyHeight - 32),
                 54.0f, 28.0f, 10.0f, Color(207, 73, 74, 81), StringAlignmentCenter);
        DrawText(graphics, L"›", 185.0f, static_cast<REAL>(bodyHeight - 32),
                 30.0f, 28.0f, 17.0f, Color(220, 63, 65, 73), StringAlignmentCenter);
    }

    if (g_dockPopupType == DockPopupType::Stack && g_dockPopupEntries.empty()) {
        DrawText(graphics, L"下载文件夹为空", 30.0f, 110.0f,
                 static_cast<REAL>(width - 60), 60.0f, 15.0f,
                 Color(192, 73, 74, 81), StringAlignmentCenter);
    }

    }  // Graphics 析构后再把 DIB 交给分层窗口
    RECT windowRect{};
    GetWindowRect(window, &windowRect);
    POINT destinationPoint{ windowRect.left, windowRect.top };
    SIZE size{ physicalWidth, physicalHeight };
    POINT sourcePoint{};
    BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(window, g_layeredSurface.screen, &destinationPoint, &size,
                        g_layeredSurface.memory, &sourcePoint, 0, &blend, ULW_ALPHA);
}
// ---- WindowProc 的弹层交互入口 ----

void DockPopupHandleMouseMove(int x, int y) {
    if (!g_dockPopup) return;
    // 拖拽状态完全由 kDockPopupPollTimerId 的光标轮询驱动，
    // 这里只处理鼠标悬停高亮（拖拽中不吃掉消息，避免依赖消息到达顺序）。
    if (g_popupDragSource >= 0) {
        TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, g_dockPopup, 0 };
        TrackMouseEvent(&tracking);
        return;
    }
    int hovered = -1;
    for (size_t index = 0; index < g_dockPopupEntryRects.size(); ++index) {
        if (PtInRect(&g_dockPopupEntryRects[index], POINT{ x, y })) {
            hovered = static_cast<int>(index);
            break;
        }
    }
    const bool openDownloadsHover = g_dockPopupType == DockPopupType::Stack &&
        PtInRect(&g_dockPopupMoreRect, POINT{ x, y });
    if (hovered != g_dockPopupHoverIndex ||
        openDownloadsHover != g_dockPopupOpenDownloadsHover) {
        g_dockPopupHoverIndex = hovered;
        g_dockPopupOpenDownloadsHover = openDownloadsHover;
        RenderDockPopup(g_dockPopup);
    }
    TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, g_dockPopup, 0 };
    TrackMouseEvent(&tracking);
}

void DockPopupHandleMouseLeave() {
    g_dockPopupHoverIndex = -1;
    g_dockPopupOpenDownloadsHover = false;
    if (g_dockPopup) RenderDockPopup(g_dockPopup);
}

void DockPopupHandleTimer() {
    if (!g_dockPopup) {
        KillTimer(g_dock, kDockPopupPollTimerId);
        return;
    }
    // 弹层是 WS_EX_NOACTIVATE 浮层，鼠标捕获不可靠：这里用光标轮询驱动拖拽，
    // 完全不依赖 WM_MOUSEMOVE / WM_LBUTTONUP 能否送达。
    if (g_popupDragSource >= 0) {
        POINT cursor{};
        if (GetCursorPos(&cursor)) {
            RECT popupRect{};
            GetWindowRect(g_dockPopup, &popupRect);
            POINT client = cursor;
            ScreenToClient(g_dockPopup, &client);
            const int localX = UnscalePx(client.x);
            const int localY = UnscalePx(client.y);

            if (!g_popupDragging) {
                // 必须"按住够久 + 移动够远"才进入拖拽，
                // 否则普通点击（手抖几像素）会被误判成拖动，导致点图标打不开。
                const ULONGLONG heldMs = GetTickCount64() - g_popupDragStartTick;
                const int movedX = std::abs(cursor.x - g_popupDragOrigin.x);
                const int movedY = std::abs(cursor.y - g_popupDragOrigin.y);
                if (heldMs >= kPopupDragHoldMs && (movedX > 12 || movedY > 12)) {
                    g_popupDragging = true;
                    g_dockPopupHoverIndex = -1;
                    // 拖动开始就把 Dock 提到弹层之上：光标一旦移动到 Dock 区域，
                    // 落点图标才不会被弹层玻璃挡住。
                    RaiseDockOverPopup(true);
                }
            }
            if (g_popupDragging) {
                g_popupDragPoint = POINT{ localX, localY };
                g_popupDragTarget = DockPopupEntryAt(localX, localY);
                g_popupDragOutside = !PtInRect(&popupRect, cursor);
                // 只有在 Dock 区域上方才需要盖住弹层，避免挡住弹层本身的内容
                RECT dockRect{};
                const bool overDock = g_dock && GetWindowRect(g_dock, &dockRect) &&
                    PtInRect(&dockRect, cursor) != FALSE;
                // 记录光标在 Dock 客户区的位置，供 Dock 绘制插入标记
                if (overDock) {
                    POINT dockClient = cursor;
                    ScreenToClient(g_dock, &dockClient);
                    g_popupDragDockX = UnscalePx(dockClient.x);
                } else {
                    g_popupDragDockX = -1;
                }
                // Dock 被提到弹层之上时，拖动图标必须交给 Dock 绘制，否则会被挡住
                g_popupDragOverDock = g_popupDragOutside && overDock;
                RaiseDockOverPopup(g_popupDragOverDock);
                RenderDockPopup(g_dockPopup);
                if (g_dock) Render(g_dock, WindowKind::Dock);
                // 左键是否还按着：只认 DOWN/UP 消息推断出来的 g_dockButtonHeld。
                // 不能用 GetAsyncKeyState——这台机器上它恒为 0，
                // 会让拖拽在建立的第一帧就被判成"已松手"。
                if (!g_dockButtonHeld) {
                    const int source = g_popupDragSource;
                    const int target = g_popupDragTarget;
                    const bool outside = g_popupDragOutside;
                    ResetPopupDragState();
                    if (outside) {
                        CommitPopupDragOut(source);
                    } else if (target >= 0 && target != source) {
                        CommitPopupReorder(source, target);
                    } else if (g_dockPopup) {
                        RenderDockPopup(g_dockPopup);
                    }
                }
            }
        }
        return;
    }
    POINT cursor{};
    RECT popupRect{};
    RECT dockRect{};
    GetCursorPos(&cursor);
    GetWindowRect(g_dockPopup, &popupRect);
    GetWindowRect(g_dock, &dockRect);
    if (!PtInRect(&popupRect, cursor) && !PtInRect(&dockRect, cursor)) {
        CloseDockPopup();
    }
}

void DockPopupHandleLButtonDown(int x, int y) {
    if (!g_dockPopup) return;
    // 弹层里按下：记住起点，移动超过阈值才算拖拽（避免和"点击打开"抢事件）
    if (g_dockPopupType == DockPopupType::Folder) {
        const int index = DockPopupEntryAt(x, y);
        if (index >= 0) {
            g_popupDragSource = index;
            g_popupDragTarget = index;
            g_popupDragPoint = POINT{ x, y };
            // 记录按下时的屏幕坐标：拖拽判定全程使用屏幕坐标，避免 DPI 换算误差
            POINT origin{ x, y };
            ClientToScreen(g_dockPopup, &origin);
            g_popupDragOrigin = origin;
            g_popupDragStartTick = GetTickCount64();
            g_popupDragging = false;
            g_popupDragOutside = false;
            g_dockButtonHeld = true;
            SetCapture(g_dockPopup);
        }
    }
}

void DockPopupHandleLButtonUp(int x, int y) {
    if (!g_dockPopup) return;
    g_dockButtonHeld = false;
    // 已经构成拖拽的松手交给 kDockPopupPollTimerId 收尾（它能看到真实按键状态）；
    // 没构成拖拽的就是一次普通点击——必须在这里处理，否则点击条目永远打不开，
    // g_popupDragSource 也会一直残留，让弹层再也无法响应 hover / 点击 / 点外关闭。
    if (g_popupDragging) return;
    const int source = g_popupDragSource;
    ResetPopupDragState();
    // 按下与松开不在同一格时不算点击（避免"按住拖到别处松手"误开条目）
    if (source < 0 || DockPopupEntryAt(x, y) == source) {
        HandleDockPopupClick(x, y);
    }
}

void DockPopupOnDestroy() {
    g_dockPopup = nullptr;
    KillTimer(g_dock, kDockPopupPollTimerId);
    ReleaseDockPopupIcons();
    g_dockPopupEntries.clear();
    g_dockPopupType = DockPopupType::None;
}
