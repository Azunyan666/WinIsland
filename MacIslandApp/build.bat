@echo off
rem Build WinIsland with MSVC x64. Keep TMP inside the project so that
rem system temp cleanup cannot break cl.exe response files.
rem Prefer the local development install, then fall back to vswhere so the
rem same script also works on other machines and CI runners.
set "VCVARS=D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat"
if exist "%VCVARS%" goto vcvars_found
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto vcvars_missing
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL goto vcvars_missing
set "VCVARS=%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat"
:vcvars_found
if not exist "%VCVARS%" goto vcvars_missing
call "%VCVARS%" >nul
goto vcvars_done
:vcvars_missing
echo [ERROR] Visual Studio 2022 C++ x64 toolchain not found.
echo         Install "Desktop development with C++" first.
exit /b 1
:vcvars_done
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
rem C++/WinRT still includes <experimental/coroutine>; newer MSVC turns that
rem include into an error unless this suppression macro is defined.
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /DUNICODE /D_UNICODE /D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS /Fo"obj\\" /Fe"WinIsland.exe" "WinIsland.cpp" "dock_popup.cpp" "render.cpp" "drawing.cpp" "dock_layout.cpp" "config.cpp" "weather.cpp" "icons.cpp" "start_menu.cpp" "media.cpp" "devices.cpp" "help.cpp" "control_center.cpp" "tray.cpp" "startup.cpp" "taskbar.cpp" "obj\\WinIsland.res" /link /SUBSYSTEM:WINDOWS
set "BUILD=%ERRORLEVEL%"
if not "%BUILD%"=="0" goto build_done
rem The material host is injected into explorer.exe. Build it with the static
rem CRT so it does not depend on a VC++ redistributable being present there.
if not exist "obj\\host" mkdir "obj\\host"
cl /nologo /std:c++17 /utf-8 /O2 /MT /EHsc /DUNICODE /D_UNICODE /D_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS /LD /Fo"obj\\host\\" /Fe"WinIslandTaskbarHost.dll" "taskbar_host\\taskbar_host.cpp" "taskbar_host\\effects.cpp" "taskbar_host\\blur_brush.cpp" "taskbar_host\\taskbar_host.def" /link /SUBSYSTEM:WINDOWS /MACHINE:X64 windowsapp.lib ole32.lib oleaut32.lib user32.lib dxguid.lib d2d1.lib
set "BUILD=%ERRORLEVEL%"
:build_done
echo EXITCODE=%BUILD%
popd
exit /b %BUILD%
