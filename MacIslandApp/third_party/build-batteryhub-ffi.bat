@echo off
rem Builds the BatteryHub FFI DLL (third_party/batteryhub-ffi) with MSVC x64 and copies it
rem next to WinIsland.exe. Requires the Rust toolchain (rustup, stable-x86_64-pc-windows-msvc)
rem and the same VS2022 install build.bat uses.
setlocal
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
pushd "%~dp0batteryhub-ffi"
set "PATH=%USERPROFILE%\.cargo\bin;%PATH%"
cargo build --release
set BUILD=%ERRORLEVEL%
popd
if not "%BUILD%"=="0" (
  echo BATTERYHUB_FFI_BUILD_FAILED=%BUILD%
  exit /b %BUILD%
)
copy /y "%~dp0batteryhub-ffi\target\release\batteryhub_ffi.dll" "%~dp0..\batteryhub_ffi.dll" >nul
if errorlevel 1 (
  echo BATTERYHUB_FFI_COPY_FAILED
  exit /b 1
)
echo BATTERYHUB_FFI_OK
