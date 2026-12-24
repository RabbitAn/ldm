; NeatDM Windows 安装程序脚本（NSIS，Unicode）
; 用法：
;   makensis /DVERSION=1.0.0 /DSTAGE_DIR=<绝对路径>\dist\win-stage ^
;            /DOUTFILE=<绝对路径>\dist\neatdm-linux-1.0.0-windows-x64-setup.exe ^
;            packaging\windows\neatdm.nsi
; 安装到当前用户目录（无需管理员权限），卸载保留 %APPDATA%\NeatDM 用户数据。

Unicode true
RequestExecutionLevel user

!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "1.0.0"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "..\..\dist\win-stage"
!endif
!ifndef OUTFILE
  !define OUTFILE "neatdm-linux-${VERSION}-windows-x64-setup.exe"
!endif

!define APP_NAME "NeatDM"

Name "${APP_NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\NeatDM"
InstallDirRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "InstallLocation"
BrandingText "${APP_NAME}"

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "${STAGE_DIR}\*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateDirectory "$SMPROGRAMS\NeatDM"
  CreateShortcut "$SMPROGRAMS\NeatDM\NeatDM.lnk" "$INSTDIR\neatdm-linux.exe" "" "$INSTDIR\neatdm-linux.exe" 0
  CreateShortcut "$DESKTOP\NeatDM.lnk" "$INSTDIR\neatdm-linux.exe" "" "$INSTDIR\neatdm-linux.exe" 0

  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "DisplayName" "NeatDM"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "Publisher" "RabbitAn"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM" "DisplayIcon" "$INSTDIR\neatdm-linux.exe"
SectionEnd

Section "Uninstall"
  SetOutPath "$TEMP"
  Delete "$DESKTOP\NeatDM.lnk"
  Delete "$SMPROGRAMS\NeatDM\NeatDM.lnk"
  RMDir "$SMPROGRAMS\NeatDM"

  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeatDM"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NeatDM"
SectionEnd
