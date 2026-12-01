@echo off
rem Builds the WinIsland installer with NSIS 3. Install NSIS first if needed:
rem   winget install NSIS.NSIS
rem The installer includes WinIsland.exe and batteryhub_ffi.dll, so build those first.
setlocal
pushd "%~dp0.."

rem Optional first argument: version such as 1.0.1 (defaults to 1.0.0).
set "VERSION=%~1"
if "%VERSION%"=="" set "VERSION=1.0.0"
set "VERSION4=%VERSION%.0"

if not exist "MacIslandApp\WinIsland.exe" (
  echo [ERROR] MacIslandApp\WinIsland.exe not found. Run MacIslandApp\build.bat first.
  popd
  exit /b 1
)

set "MAKENSIS="
where makensis >nul 2>nul && set "MAKENSIS=makensis"
if not defined MAKENSIS if exist "%ProgramFiles(x86)%\NSIS\makensis.exe" set "MAKENSIS=%ProgramFiles(x86)%\NSIS\makensis.exe"
if not defined MAKENSIS if exist "%ProgramFiles%\NSIS\makensis.exe" set "MAKENSIS=%ProgramFiles%\NSIS\makensis.exe"
rem Local portable copy used during development (not part of the repository).
if not defined MAKENSIS if exist "MacIslandApp\.tmp\nsis\nsis-3.11\makensis.exe" set "MAKENSIS=MacIslandApp\.tmp\nsis\nsis-3.11\makensis.exe"
if not defined MAKENSIS (
  echo [ERROR] makensis.exe not found. Install NSIS 3: winget install NSIS.NSIS
  popd
  exit /b 1
)

if not exist "MacIslandApp\batteryhub_ffi.dll" (
  echo [WARN] MacIslandApp\batteryhub_ffi.dll not found; the installer will ship without it.
)
if not exist "dist" mkdir "dist"

"%MAKENSIS%" /V2 /DAPP_VERSION=%VERSION% /DAPP_VERSION4=%VERSION4% "installer\WinIsland.nsi"
if errorlevel 1 (
  echo INSTALLER_BUILD_FAILED
  popd
  exit /b 1
)

echo INSTALLER_OK
dir /b "dist\WinIsland-Setup-*.exe"
popd
