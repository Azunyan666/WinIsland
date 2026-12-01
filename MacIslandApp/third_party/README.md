# third_party

## batteryhub

[BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor) 的 Rust 源码，
GPL-3.0-or-later（见 `batteryhub/LICENSE`）。它是
[krisgfx9/Wireless-Device-Battery-Monitor](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor)
（C++，GPL-3.0）的 Rust 重写版，内含 150 多款无线鼠标 / 键盘 / 耳机 / 手柄的电量协议。

本仓库收录的是上游源码原样拷贝（版本见 `batteryhub/VERSION`），只删除了 `.git`、`target`、
`installer`、`winget` 等与本项目无关的目录，**没有改动源码**。升级时重新拷贝一份即可。

## batteryhub-ffi

本项目新增的 C 接口层，同样以 GPL-3.0-or-later 发布。它把 BatteryHub 的
`poll_all_devices()` 包成两个导出函数：

- `batteryhub_poll_json()`：读一次所有设备，返回 UTF-8 JSON 数组（格式与上游
  `batteryhub-json` 的 `--json` 输出一致，额外加了 `vid` / `hwVid` / `hwPid`）；
- `batteryhub_free_string()`：释放上面的字符串；
- `batteryhub_abi_version()`：接口版本，WinIsland 加载时校验。

`build-batteryhub-ffi.bat` 用 MSVC x64 + Rust 编译出 `batteryhub_ffi.dll` 并复制到
`WinIsland.exe` 旁边。`devices.cpp` 运行时 `LoadLibrary` 这个 DLL；DLL 不存在时程序照常
运行，只是不使用 BatteryHub 的协议。
