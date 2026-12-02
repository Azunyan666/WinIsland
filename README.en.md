# WinIsland

**A macOS-style menu bar, Dynamic Island and Dock for native Windows.**

English | [简体中文](README.md)

WinIsland is drawn directly with Win32 + GDI+. It does not need Rainmeter, Electron, a browser runtime or an assets package: the main executable is about 800 KB, it lives in the system tray, and it uses **about 15 MB of memory at idle** (Task Manager's Memory column). The menu bar, island and Dock use the normal desktop window layer, so they never cover other apps.

![WinIsland Dock](docs/dock.png)

## Features

### Menu bar

- macOS-style menus on the left: File, Edit, View, Go, Window and Help open Explorer, the Downloads folder, Windows Settings, your home folder, the clipboard, the control center, or quit the app;
- Date and time, the PC battery, and the battery of your mouse / keyboard / headset on the right;
- The battery percentage is drawn inside the battery icon, with a green bolt while charging; the numbers turn orange below 20% and red below 10%;
- The translucent bar only takes clicks on the menu text — everything else passes through to the desktop. It compacts itself on narrow screens.

### Dynamic Island

- A capsule attached to the top edge that shows live upload / download rates when collapsed; hover to expand, and it collapses again after the pointer leaves;
- Media: reads the Windows media session, shows title, artist, album and cover art, and provides previous / play-pause / next. It expands automatically when music starts;
- Overview cards for memory, CPU and weather; a clipboard page that can copy the local clipboard text in one click; a devices page listing connection state and battery for mouse, keyboard and Bluetooth headset;
- Hides automatically while a fullscreen app (game, presentation, fullscreen video) is in the foreground, and comes back afterwards.

### Dock

- App launcher with three fisheye levels (off / soft / strong);
- Hold an icon for about 0.35 s to drag it; drop it on another icon to create an app folder. Folders support in-place renaming, paging, reordering inside the folder, and dragging apps back out;
- Reads native icons from the Windows Shell and trims their padding; Store / MSIX apps and Steam `.url` shortcuts are supported;
- The right section is fixed to Stack (recent pictures), the WinIsland control center and the Recycle Bin;
- Up to 64 items, persisted in `dock.ini` next to the executable.

### Control center

- Five pages — Dock, Appearance, Devices, About and Taskbar — switchable with `Ctrl+1` to `Ctrl+5`;
- Appearance: three glass levels, three Dock fisheye levels, and six UI scale steps (auto or 110%–200%), applied instantly;
- Taskbar: System default, Clear, Blur or Acrylic (materials require Windows 11), plus an auto-hide switch. The material is drawn by a small XAML host injected into Explorer and can be restored at any time;
- Devices: device state and battery, with shortcuts to Windows Bluetooth, Device Manager, Sound and Printers settings;
- About: launch at login, Dock visibility, weather city, and links to the manual and configuration files.

### Device battery

WinIsland first uses what Windows provides: the standard HID Battery Strength usage, the Compx 2.4 GHz receiver protocol, Windows Bluetooth properties, and the BLE GATT Battery Service. Anything still missing is passed to the bundled [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor), which covers 150+ vendor protocols from Logitech, Razer, Keychron, HyperX, MCHOSE and others.

BatteryHub is built as a separate `batteryhub_ffi.dll` and refreshed in the background every 2 minutes. If the DLL is missing or has a different ABI, WinIsland silently falls back to its native reads and everything else keeps working.

![Menu bar](docs/menubar.png)

![Control center devices page](docs/control-center.png)

## Requirements

- Windows 10 / Windows 11, x64;
- about 15 MB of memory at idle;
- No Rainmeter, Electron or browser runtime.

## Download and install

- Download `WinIsland-Setup-1.0.0.exe` from [Releases](https://github.com/Azunyan666/WinIsland/releases/latest);
- The wizard lets you choose the install folder and whether to create a **desktop shortcut** and a **Start Menu shortcut**;
- It installs per user, without administrator rights; the default folder is `%LOCALAPPDATA%\Programs\WinIsland`;
- `settings.ini` and `dock.ini` are saved in the install folder, so pick a location your account can write to;
- Prefer no installer? Download `WinIsland-1.0.0-portable.zip`, extract it and run `WinIsland.exe`.

The app stays in the system tray: left-click the tray icon to open the control center; right-click to show / hide the Dock, open the manual or quit. It runs as a single instance — launching it again just brings up the running copy. Uninstall from Windows Settings → Apps or the Start Menu shortcut; the uninstaller can keep your configuration files.

The full manual is currently Chinese-only: [MacIslandApp/README.md](MacIslandApp/README.md) (the in-app Help → Manual shows the same file).

## Build

You need the Visual Studio 2022 C++ x64 toolchain and the Windows SDK. The vendor-specific battery protocols also need [Rust](https://rustup.rs/) (stable, `x86_64-pc-windows-msvc`).

```bat
cd MacIslandApp
build.bat
```

`build.bat` calls vcvars64 and, when Rust is present, also builds `batteryhub_ffi.dll` and copies it next to the executable. You can also build the DLL separately:

```bat
third_party\build-batteryhub-ffi.bat
```

Without Rust, WinIsland still builds and runs; only devices covered by BatteryHub lose their battery reading. If crates.io downloads are slow, configure a mirror in `third_party/.cargo/config.toml` — that file is not shipped with the repository.

## Configuration and privacy

- Settings live in `settings.ini` and `dock.ini` next to the executable;
- Clipboard content is only shown and copied locally, never uploaded;
- Weather sends your public IP to a geolocation service (ipwho.is by default) to estimate the city, then asks open-meteo for the forecast; the location is city-level only;
- Device battery is read locally; BatteryHub does not use the network.

## License

[GNU GPL-3.0-or-later](LICENSE).

The device battery protocols come from [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor) (GPL-3.0-or-later). Its source is bundled in [`MacIslandApp/third_party/batteryhub`](MacIslandApp/third_party/batteryhub); see [third_party/README.md](MacIslandApp/third_party/README.md) for details.

## Credits

- [BatteryHub](https://github.com/ferloom/Wireless-Device-Battery-Monitor) by ferloom — 150+ device battery protocols, called through `batteryhub_ffi.dll`;
- [Wireless-Device-Battery-Monitor](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor) by krisgfx9 — the original C++ project BatteryHub is based on;
- The community authors who published vendor HID report formats.
