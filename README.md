# WinIsland

**原生 Windows 桌面上的 macOS 风格顶部栏、灵动岛与 Dock。**

[English](README.en.md) | 简体中文

WinIsland 用 Win32 + GDI+ 直接绘制，不依赖 Rainmeter、Electron、浏览器运行时或资源包；主程序约 800 KB，常驻系统托盘，**空闲时内存占用约 15 MB**（任务管理器口径）。顶部栏、灵动岛和 Dock 都使用桌面窗口层级，不会挡住其他应用。

![WinIsland Dock](docs/dock.png)

## 功能

### 顶部栏

- 左侧是仿 macOS 菜单：文件、编辑、查看、前往、窗口、帮助，可以直接打开资源管理器、下载目录、Windows 设置、个人文件夹、剪贴板、控制中心或退出程序；
- 右侧显示日期时间、电脑电量，以及鼠标 / 键盘 / 耳机的外设电量；
- 电量百分比画在电池图标内部，充电时出现绿色闪电；电量低于 20% / 10% 时数字变橙 / 变红；
- 半透明玻璃条只接收菜单文字区域的点击，其余区域不拦截桌面操作；窗口不够宽时自动精简。

### 灵动岛

- 收起时是贴住屏幕顶边的胶囊，显示实时上传 / 下载速率；鼠标悬停展开，移开后自动收回；
- 媒体播放：读取 Windows 媒体会话，显示曲名、歌手、专辑和封面，支持上一首 / 播放暂停 / 下一首，音乐开始播放时会自动展开；
- 总览卡片：内存、CPU 和天气；剪贴板页可一键复制本机剪贴板文本；设备页实时列出鼠标、键盘和蓝牙耳机的连接状态与电量；
- 前台运行全屏应用（游戏、演示、全屏视频）时自动隐藏，退出全屏后恢复。

### Dock

- 应用启动器，带三档鱼眼放大（关闭 / 柔和 / 强）；
- 图标按住约 0.35 秒可拖动排序，拖到另一个图标上合并为应用文件夹；文件夹支持原地改名、翻页、内部重排和拖出；
- 从 Windows Shell 读取原生图标并自动裁边，商店 / MSIX 应用、Steam `.url` 快捷方式都能添加；
- 分隔线右侧固定 Stack（最近使用的图片）、WinIsland 控制中心和回收站；
- 最多 64 项，配置持久化到程序目录的 `dock.ini`。

### 控制中心

- Dock、外观、设备、关于、任务栏五个页面，支持 `Ctrl+1`～`Ctrl+5` 切换；
- 外观：玻璃透明度三档、Dock 鱼眼三档、界面缩放六档（自动或 110%～200%），点击即时生效；
- 任务栏：系统默认 / 透明 / 模糊 / 亚克力四种材质（材质效果需要 Windows 11），以及自动隐藏开关；材质由注入资源管理器的 XAML 宿主绘制，可随时还原；
- 设备：查看外设状态与电量，一键跳转到 Windows 蓝牙、设备管理器、声音和打印机设置；
- 关于：开机启动、Dock 显隐、天气城市、使用说明与配置文件入口。

### 外设电量

WinIsland 先用系统自带的方式读电量：HID 标准 Battery Strength、Compx 2.4G 接收器协议、Windows 蓝牙属性、BLE GATT Battery Service。读不到时，再交给内置的 [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor)——它覆盖 150 多款罗技、雷蛇、Keychron、HyperX、MCHOSE 等品牌的私有协议。

BatteryHub 编译成独立的 `batteryhub_ffi.dll`，每 2 分钟在后台刷新一次；DLL 缺失或版本不匹配时自动退回原生读取，其余功能不受影响。

![顶部栏](docs/menubar.png)

![控制中心设备页](docs/control-center.png)

## 系统要求

- Windows 10 / Windows 11，x64；
- 空闲时内存占用约 15 MB，常驻托盘几乎无感；
- 不需要 Rainmeter、Electron 或浏览器运行时。

## 下载与安装

- 从 [Releases](https://github.com/Azunyan666/WinIsland/releases/latest) 下载 `WinIsland-Setup-1.0.0.exe`；
- 安装向导可以自行选择安装目录，并分别勾选是否创建**桌面快捷方式**和**开始菜单快捷方式**；
- 安装按当前用户进行，不需要管理员权限；默认目录是 `%LOCALAPPDATA%\Programs\WinIsland`；
- 程序会把 `settings.ini`、`dock.ini` 保存在安装目录，请选择当前账号可写的位置；
- 不想安装也可以下载 `WinIsland-1.0.0-portable.zip`，解压后直接运行 `WinIsland.exe`。

启动后程序常驻系统托盘：左键托盘图标打开控制中心，右键可以显示 / 隐藏 Dock、打开使用说明或退出。程序为单实例运行，重复双击只会唤起正在运行的实例。卸载可以在 Windows“设置 → 应用”里完成，也可以使用开始菜单里的卸载快捷方式，卸载时可以选择是否保留配置文件。

完整用法见 [使用说明](MacIslandApp/README.md)，程序内的“帮助 → 使用说明”读取的是同一份文档。

## 编译

需要 Visual Studio 2022 C++ x64 工具链和 Windows SDK。设备电量里的品牌私有协议还需要 [Rust](https://rustup.rs/)（stable，`x86_64-pc-windows-msvc`）。

```bat
cd MacIslandApp
build.bat
```

`build.bat` 会自动调用 vcvars64；检测到 Rust 时会顺带编译 `batteryhub_ffi.dll` 并复制到 exe 旁边。也可以先单独运行：

```bat
third_party\build-batteryhub-ffi.bat
```

没有 Rust 也能编译 WinIsland，只是 BatteryHub 覆盖的那些设备读不到电量。crates.io 下载慢时，可以在本机的 `third_party/.cargo/config.toml` 里配置镜像（该文件不随仓库分发）。

## 配置与隐私

- 设置保存在程序目录的 `settings.ini` 与 `dock.ini`；
- 剪贴板内容只在本机显示和复制，不会上传；
- 天气会先把公网 IP 发给定位服务（默认 ipwho.is）估算城市，再向 open-meteo 请求天气，位置只到城市级别；
- 外设电量只在本机读取，BatteryHub 不联网。

## 许可证

[GNU GPL-3.0-or-later](LICENSE)。

外设电量协议来自 [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor)（GPL-3.0-or-later），源码收录在 [`MacIslandApp/third_party/batteryhub`](MacIslandApp/third_party/batteryhub)，第三方说明见 [third_party/README.md](MacIslandApp/third_party/README.md)。

## 致谢

- [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor)（ferloom）：150 多款外设的电量协议，本项目通过 `batteryhub_ffi.dll` 调用；
- [Wireless-Device-Battery-Monitor](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor)（krisgfx9）：BatteryHub 所基于的原始 C++ 项目；
- 以及公开分享各厂商 HID 报文格式的社区作者。
