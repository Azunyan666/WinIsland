@echo off
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d D:\\study\\CodexWork\\MacIslandApp\\.tools
set TMP=D:\\study\\CodexWork\\MacIslandApp\\.tmp
set TEMP=%TMP%
cl /nologo /std:c++17 /utf-8 /EHsc /DUNICODE /D_UNICODE /I.. /c /Fo"..\obj\\" aggtest.cpp 2>&1 | findstr /C:"error" /C:"warning"
echo DONE
