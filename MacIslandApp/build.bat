@echo off
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
pushd "%~dp0"
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /DUNICODE /D_UNICODE /Fo"MacIsland.obj" /Fe"MacIsland.exe" "MacIsland.cpp" /link /SUBSYSTEM:WINDOWS
echo EXITCODE=%ERRORLEVEL%
popd
