@echo off
rem Build MacIsland with MSVC x64. Keep TMP inside the project so that
rem system temp cleanup cannot break cl.exe response files.
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
pushd "%~dp0"
set TMP=%~dp0.tmp
set TEMP=%~dp0.tmp
if not exist "%TMP%" mkdir "%TMP%"
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /DUNICODE /D_UNICODE /Fo"obj\\" /Fe"MacIsland.exe" "MacIsland.cpp" "dock_popup.cpp" "render.cpp" "drawing.cpp" "dock_layout.cpp" "config.cpp" "weather.cpp" "icons.cpp" "media.cpp" "devices.cpp" "help.cpp" /link /SUBSYSTEM:WINDOWS
echo EXITCODE=%ERRORLEVEL%
popd
