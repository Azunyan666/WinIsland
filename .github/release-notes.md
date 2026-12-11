# WinIsland

原生 Windows 上的 macOS 风格顶部栏、灵动岛与 Dock。

## 本次更新

- 修复「添加应用」的误判：不同目录下的同名启动器（例如白银之城和米哈游启动器都叫 `launcher.exe`）会被当成同一个应用，列表里一直显示「已添加」，实际却加不进 Dock。
- 现在只有完整路径相同才算同一个应用；只有某一方拿不到完整路径时，才退回比较文件名。

## 下载

- **安装版** `WinIsland-Setup-*.exe`：按当前用户安装，不需要管理员权限。安装向导可以自行选择安装目录，并分别勾选是否创建**桌面快捷方式**和**开始菜单快捷方式**；默认目录是 `%LOCALAPPDATA%\Programs\WinIsland`。
- **免安装版** `WinIsland-*-portable.zip`：解压后直接运行 `WinIsland.exe`。
- `SHA256SUMS.txt`：上面两个文件的 SHA-256 校验值。

> 安装包没有代码签名，首次运行 Windows SmartScreen 可能提示“Windows 已保护你的电脑”。点击“更多信息 → 仍要运行”即可。程序完全在本地运行，不会上传剪贴板、天气定位以外的数据。

## 安装后

程序常驻系统托盘：左键托盘图标打开控制中心，右键可以显示 / 隐藏 Dock、打开使用说明或退出。程序为单实例运行。`settings.ini` 和 `dock.ini` 保存在安装目录，卸载时可以选择保留。外设电量协议来自内置的 BatteryHub（GPL-3.0），最多支持 150 多款鼠标、键盘和耳机。

从 v1.0.2 起，控制中心「关于」页提供**检查更新**：发现新版本后可以直接在应用内下载并启动安装程序，不需要打开浏览器；启动时也会自动检查一次，有新版本会弹出托盘通知。

从 v1.0.5 起，「添加应用」会自动识别米哈游启动器安装的游戏（原神、崩坏：星穹铁道、绝区零等），不需要再手动创建开始菜单快捷方式。

完整说明见仓库 README：[简体中文](https://github.com/Azunyan666/WinIsland#readme) · [English](https://github.com/Azunyan666/WinIsland/blob/main/README.en.md)

---

# English

A macOS-style menu bar, Dynamic Island and Dock for native Windows.

## What's new

- Fixed a false "already added" state in Add App: launchers with the same file name in different folders (for example Silver Palace and the miHoYo launcher both use `launcher.exe`) were treated as the same app, so the app could never be added to the Dock.
- Apps now match by full path; file-name matching is only used when a full path is unavailable.

## Downloads

- **Installer** `WinIsland-Setup-*.exe` — per-user, no administrator rights. The wizard lets you choose the install folder and whether to create a desktop shortcut and a Start Menu shortcut. The default folder is `%LOCALAPPDATA%\Programs\WinIsland`.
- **Portable** `WinIsland-*-portable.zip` — extract and run `WinIsland.exe`.
- `SHA256SUMS.txt` — SHA-256 checksums for both files.

> The installer is not code-signed, so Windows SmartScreen may warn on first run. Choose "More info → Run anyway". Everything runs locally.

WinIsland lives in the system tray: left-click to open the control center, right-click to show / hide the Dock, open the manual or quit. Settings are stored in `settings.ini` and `dock.ini` next to the executable. Device battery protocols come from the bundled BatteryHub (GPL-3.0), covering 150+ mice, keyboards and headsets.

Starting with v1.0.2, the **About** page in the control center can check for updates: when a new version is available, WinIsland downloads the installer and launches it right from the app, with no browser involved. A silent check also runs at startup and shows a tray notification when an update is available.

Starting with v1.0.5, Add App also discovers games installed through the miHoYo launcher (Genshin Impact, Honkai: Star Rail, Zenless Zone Zero and newer titles), so no manual Start Menu shortcut is needed.

License: [GNU GPL-3.0-or-later](https://github.com/Azunyan666/WinIsland/blob/main/LICENSE).
