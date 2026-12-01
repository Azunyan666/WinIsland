# WinIsland

WinIsland 是一款原生 Windows 桌面小工具，用 Win32 与 GDI+ 在桌面上提供 macOS 风格的顶部栏、灵动岛和 Dock，不需要 Rainmeter、Electron、浏览器运行时或第三方运行库。

![Dock](MacIslandApp/dock-features.png)

## 功能

- **顶部栏**：系统菜单、日期时间、电脑电量，以及鼠标 / 键盘 / 耳机等外设电量；
- **灵动岛**：媒体播放控制与设备状态；
- **Dock**：应用启动器、鱼眼放大、应用文件夹与 Stack 弹层；
- **控制中心**：外观、缩放、设备、Dock 与开始菜单管理；
- 单实例运行，开机启动可选，配置保存在程序目录的 `settings.ini` / `dock.ini`。

## 运行

把 `WinIsland.exe`、`README.md` 和 `batteryhub_ffi.dll` 放在同一目录，双击启动。完整使用说明见 [MacIslandApp/README.md](MacIslandApp/README.md)，程序内的“使用说明”窗口读取的也是这份文档。

## 编译

需要 Visual Studio 2022 C++ x64 工具链和 Windows SDK。设备电量里的品牌私有协议来自 [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor)，编译 `batteryhub_ffi.dll` 还需要 Rust（stable，`x86_64-pc-windows-msvc`）。

```bat
cd MacIslandApp
build.bat
```

`build.bat` 检测到 Rust 时会自动编译 DLL 并复制到 exe 旁边；也可以先单独运行 `third_party\build-batteryhub-ffi.bat`。没有 Rust 也能编译 WinIsland，只是 BatteryHub 覆盖的那些设备读不到电量。

## 许可证

[GNU GPL-3.0-or-later](LICENSE)。第三方组件、来源与许可说明见 [MacIslandApp/third_party/README.md](MacIslandApp/third_party/README.md)。
