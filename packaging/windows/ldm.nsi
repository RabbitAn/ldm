; LDM Windows 安装程序脚本（NSIS，Unicode）
; 用法：
;   makensis /DVERSION=3.0.0 /DSTAGE_DIR=<绝对路径>\dist\win-stage ^
;            /DOUTFILE=<绝对路径>\dist\ldm-3.0.0-windows-x64-setup.exe ^
;            packaging\windows\ldm.nsi
; 安装到当前用户目录（无需管理员权限），卸载保留 %APPDATA%\LDM 用户数据。

Unicode true
RequestExecutionLevel user

!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "3.0.0"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "..\..\dist\win-stage"
!endif
!ifndef OUTFILE
  !define OUTFILE "ldm-${VERSION}-windows-x64-setup.exe"
!endif

!define APP_NAME "LDM"

Name "${APP_NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\LDM"
InstallDirRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "InstallLocation"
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

  CreateDirectory "$SMPROGRAMS\LDM"
  CreateShortcut "$SMPROGRAMS\LDM\LDM.lnk" "$INSTDIR\ldm.exe" "" "$INSTDIR\ldm.exe" 0
  CreateShortcut "$DESKTOP\LDM.lnk" "$INSTDIR\ldm.exe" "" "$INSTDIR\ldm.exe" 0

  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "DisplayName" "LDM"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "Publisher" "RabbitAn"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM" "DisplayIcon" "$INSTDIR\ldm.exe"
SectionEnd

Section "Uninstall"
  SetOutPath "$TEMP"
  Delete "$DESKTOP\LDM.lnk"
  Delete "$SMPROGRAMS\LDM\LDM.lnk"
  RMDir "$SMPROGRAMS\LDM"

  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\LDM"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "LDM"
SectionEnd
