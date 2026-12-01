@echo off
rem Build WinIsland with MSVC x64. Keep TMP inside the project so that
rem system temp cleanup cannot break cl.exe response files.
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
pushd "%~dp0"
set TMP=%~dp0.tmp
set TEMP=%~dp0.tmp
if not exist "%TMP%" mkdir "%TMP%"
if not exist "obj" mkdir "obj"
rem Device battery protocols come from third_party/batteryhub (GPL-3.0). It is built into
rem batteryhub_ffi.dll next to the exe. Without Rust the DLL is skipped: WinIsland still
rem builds and runs, only BatteryHub-supported devices lose their battery reading.
if exist "third_party\batteryhub-ffi\Cargo.toml" (
  if exist "%USERPROFILE%\.cargo\bin\cargo.exe" (
    call "third_party\build-batteryhub-ffi.bat"
    if errorlevel 1 echo [WARN] batteryhub_ffi.dll failed to build, continuing with WinIsland.
  ) else (
    echo [WARN] Rust toolchain not found, skipping batteryhub_ffi.dll.
  )
)
rc /nologo /fo "obj\\WinIsland.res" "WinIsland.rc"
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /DUNICODE /D_UNICODE /Fo"obj\\" /Fe"WinIsland.exe" "WinIsland.cpp" "dock_popup.cpp" "render.cpp" "drawing.cpp" "dock_layout.cpp" "config.cpp" "weather.cpp" "icons.cpp" "start_menu.cpp" "media.cpp" "devices.cpp" "help.cpp" "control_center.cpp" "tray.cpp" "startup.cpp" "obj\\WinIsland.res" /link /SUBSYSTEM:WINDOWS
echo EXITCODE=%ERRORLEVEL%
popd
