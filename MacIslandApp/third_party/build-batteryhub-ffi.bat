@echo off
rem Builds the BatteryHub FFI DLL (third_party/batteryhub-ffi) with MSVC x64 and copies it
rem next to WinIsland.exe. Requires the Rust toolchain (rustup, stable-x86_64-pc-windows-msvc)
rem and the same VS2022 install build.bat uses.
setlocal
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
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
