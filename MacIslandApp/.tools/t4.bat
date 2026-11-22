@echo off
call "D:\vs2022\download no.1\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d D:\\study\\CodexWork\\MacIslandApp
set TMP=D:\\study\\CodexWork\\MacIslandApp\\.tmp
set TEMP=%TMP%
cl /nologo /std:c++17 /utf-8 /DUNICODE /D_UNICODE /P /Fi".tools\main.i" MacIsland.cpp > nul 2>&1
echo done
