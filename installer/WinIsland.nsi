; WinIsland 安装包（NSIS 3）。按用户安装到可写目录，不需要管理员权限。
; 构建：installer\build-installer.bat（或 makensis installer\WinIsland.nsi）

Unicode true
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

!ifndef APP_VERSION
  !define APP_VERSION "1.0.0"
!endif
!ifndef APP_VERSION4
  !define APP_VERSION4 "1.0.0.0"
!endif
!define APP_NAME "WinIsland"
!define APP_PUBLISHER "Azunyan666"
!define APP_URL "https://github.com/Azunyan666/WinIsland"
!define APP_EXE "WinIsland.exe"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\WinIsland"

Name "${APP_NAME} ${APP_VERSION}"
BrandingText "${APP_NAME} ${APP_VERSION}"
OutFile "..\dist\WinIsland-Setup-${APP_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\WinIsland"
InstallDirRegKey HKCU "Software\WinIsland" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 32
XPStyle on

Var StartMenuFolder

VIProductVersion "${APP_VERSION4}"
VIAddVersionKey "ProductName" "${APP_NAME}"
VIAddVersionKey "ProductVersion" "${APP_VERSION}"
VIAddVersionKey "FileDescription" "${APP_NAME} 安装程序"
VIAddVersionKey "FileVersion" "${APP_VERSION}"
VIAddVersionKey "LegalCopyright" "GPL-3.0-or-later"

!define MUI_ICON "..\MacIslandApp\WinIsland.ico"
!define MUI_UNICON "..\MacIslandApp\WinIsland.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "$(WelcomeTitle)"
!define MUI_WELCOMEPAGE_TEXT "$(WelcomeText)"
!define MUI_DIRECTORYPAGE_TEXT_TOP "$(DirText)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "$(RunText)"
!define MUI_FINISHPAGE_LINK "$(ProjectPage)"
!define MUI_FINISHPAGE_LINK_LOCATION "${APP_URL}"
!define MUI_STARTMENUPAGE_REGISTRY_ROOT "HKCU"
!define MUI_STARTMENUPAGE_REGISTRY_KEY "Software\WinIsland"
!define MUI_STARTMENUPAGE_REGISTRY_VALUENAME "StartMenuFolder"
!define MUI_STARTMENUPAGE_DEFAULTFOLDER "WinIsland"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_STARTMENU Application $StartMenuFolder
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"

; ---------------------------------------------------------------- 文案

LangString WelcomeTitle ${LANG_ENGLISH} "Welcome to WinIsland"
LangString WelcomeTitle ${LANG_SIMPCHINESE} "欢迎安装 WinIsland"

LangString WelcomeText ${LANG_ENGLISH} "WinIsland adds a macOS-style menu bar, Dynamic Island and Dock to Windows.$\r$\n$\r$\nThis installer is per-user: it does not need administrator rights, and it lets you choose the install folder. Settings are saved in that folder, so pick a location your account can write to.$\r$\n$\r$\nThe device battery protocols are provided by BatteryHub (GPL-3.0); its source is bundled with the project."
LangString WelcomeText ${LANG_SIMPCHINESE} "WinIsland 在 Windows 上提供 macOS 风格的顶部栏、灵动岛和 Dock。$\r$\n$\r$\n安装按当前用户进行，不需要管理员权限，可以自行选择安装位置。程序会把 settings.ini 和 dock.ini 保存在安装目录，请选择一个当前账号可写的文件夹。$\r$\n$\r$\n外设电量协议来自 BatteryHub（GPL-3.0），源码随项目一起提供。"

LangString DirText ${LANG_ENGLISH} "WinIsland saves settings.ini and dock.ini in this folder. Choose a folder your account can write to; the default is under your local app data."
LangString DirText ${LANG_SIMPCHINESE} "WinIsland 会把 settings.ini 和 dock.ini 保存在安装目录。请选择当前账号可写的文件夹，默认位于本机应用数据目录。"

LangString RunText ${LANG_ENGLISH} "Launch WinIsland"
LangString RunText ${LANG_SIMPCHINESE} "立即启动 WinIsland"

LangString ProjectPage ${LANG_ENGLISH} "Project page on GitHub"
LangString ProjectPage ${LANG_SIMPCHINESE} "GitHub 项目主页"

LangString AppRunning ${LANG_ENGLISH} "WinIsland is running. Close it and continue?"
LangString AppRunning ${LANG_SIMPCHINESE} "WinIsland 正在运行，是否关闭它并继续安装？"

LangString SecDesktop ${LANG_ENGLISH} "Desktop shortcut"
LangString SecDesktop ${LANG_SIMPCHINESE} "桌面快捷方式"
LangString DescDesktop ${LANG_ENGLISH} "Create a WinIsland shortcut on the desktop."
LangString DescDesktop ${LANG_SIMPCHINESE} "在桌面创建 WinIsland 快捷方式。"

LangString SecStartMenu ${LANG_ENGLISH} "Start Menu shortcut"
LangString SecStartMenu ${LANG_SIMPCHINESE} "开始菜单快捷方式"
LangString DescStartMenu ${LANG_ENGLISH} "Create a WinIsland folder in the Start Menu, including an uninstall shortcut."
LangString DescStartMenu ${LANG_SIMPCHINESE} "在开始菜单创建 WinIsland 文件夹，并放入卸载快捷方式。"

LangString UninstallShortcut ${LANG_ENGLISH} "Uninstall WinIsland"
LangString UninstallShortcut ${LANG_SIMPCHINESE} "卸载 WinIsland"

LangString RemoveConfig ${LANG_ENGLISH} "Also delete settings.ini and dock.ini?$\r$\n$\r$\nChoose No to keep your settings for a later reinstall."
LangString RemoveConfig ${LANG_SIMPCHINESE} "是否同时删除 settings.ini 和 dock.ini？$\r$\n$\r$\n选择“否”会保留设置，方便以后重新安装。"

; ---------------------------------------------------------------- 安装

Function .onInit
  !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Section "-Core"
  SectionIn RO

  ; 覆盖安装前先关掉正在运行的实例，否则 exe / dll 无法替换
  FindWindow $0 "WinIslandNativeWindow" "WinIsland Menu Bar"
  ${If} $0 != 0
    MessageBox MB_OKCANCEL|MB_ICONEXCLAMATION "$(AppRunning)" IDOK +2
    Abort
    nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM ${APP_EXE}'
    Sleep 800
  ${EndIf}

  SetOutPath "$INSTDIR"
  File "..\MacIslandApp\WinIsland.exe"
  File "..\MacIslandApp\WinIslandTaskbarHost.dll"
  File /nonfatal "..\MacIslandApp\batteryhub_ffi.dll"
  File "..\LICENSE"
  File /oname=README.md "..\MacIslandApp\README.md"

  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKCU "Software\WinIsland" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKCU "${UNINST_KEY}" "URLInfoAbout" "${APP_URL}"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "${UNINST_KEY}" "EstimatedSize" "$0"
SectionEnd

Section "$(SecDesktop)" SEC_DESKTOP
  CreateShortCut "$DESKTOP\WinIsland.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
SectionEnd

Section "$(SecStartMenu)" SEC_STARTMENU
  !insertmacro MUI_STARTMENU_WRITE_BEGIN Application
  CreateDirectory "$SMPROGRAMS\$StartMenuFolder"
  CreateShortCut "$SMPROGRAMS\$StartMenuFolder\WinIsland.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortCut "$SMPROGRAMS\$StartMenuFolder\$(UninstallShortcut).lnk" "$INSTDIR\Uninstall.exe"
  !insertmacro MUI_STARTMENU_WRITE_END
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SEC_DESKTOP} "$(DescDesktop)"
  !insertmacro MUI_DESCRIPTION_TEXT ${SEC_STARTMENU} "$(DescStartMenu)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

; ---------------------------------------------------------------- 卸载

Section "Uninstall"
  nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM ${APP_EXE}'
  Sleep 500

  Delete "$DESKTOP\WinIsland.lnk"

  !insertmacro MUI_STARTMENU_GETFOLDER Application $StartMenuFolder
  Delete "$SMPROGRAMS\$StartMenuFolder\WinIsland.lnk"
  Delete "$SMPROGRAMS\$StartMenuFolder\$(UninstallShortcut).lnk"
  RMDir "$SMPROGRAMS\$StartMenuFolder"

  Delete "$INSTDIR\WinIsland.exe"
  Delete /REBOOTOK "$INSTDIR\WinIslandTaskbarHost.dll"
  Delete "$INSTDIR\batteryhub_ffi.dll"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\Uninstall.exe"

  DeleteRegKey HKCU "${UNINST_KEY}"
  DeleteRegKey HKCU "Software\WinIsland"

  IfSilent keep_config
  MessageBox MB_YESNO|MB_ICONQUESTION "$(RemoveConfig)" IDNO keep_config
  Delete "$INSTDIR\settings.ini"
  Delete "$INSTDIR\dock.ini"
  keep_config:
  RMDir "$INSTDIR"
SectionEnd
