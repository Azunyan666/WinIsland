@echo off
rem Build the tiny screen capture helper used for UI verification.
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
pushd "%~dp0"
set TMP=%~dp0..\.tmp
set TEMP=%TMP%
if not exist "%TMP%" mkdir "%TMP%"
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /DUNICODE /D_UNICODE /Fo"capture.obj" /Fe"capture.exe" "capture.cpp" /link /SUBSYSTEM:CONSOLE
echo EXITCODE=%ERRORLEVEL%
popd
