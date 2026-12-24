; Loofah Windows 安装程序脚本（NSIS，Unicode）
; 用法：
;   makensis /DVERSION=2.0.0 /DSTAGE_DIR=<绝对路径>\dist\win-stage ^
;            /DOUTFILE=<绝对路径>\dist\loofah-2.0.0-windows-x64-setup.exe ^
;            packaging\windows\loofah.nsi
; 安装到当前用户目录（无需管理员权限），卸载保留 %APPDATA%\Loofah 用户数据。

Unicode true
RequestExecutionLevel user

!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "2.0.0"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "..\..\dist\win-stage"
!endif
!ifndef OUTFILE
  !define OUTFILE "loofah-${VERSION}-windows-x64-setup.exe"
!endif

!define APP_NAME "Loofah"

Name "${APP_NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\Loofah"
InstallDirRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "InstallLocation"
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

  CreateDirectory "$SMPROGRAMS\Loofah"
  CreateShortcut "$SMPROGRAMS\Loofah\Loofah.lnk" "$INSTDIR\loofah.exe" "" "$INSTDIR\loofah.exe" 0
  CreateShortcut "$DESKTOP\Loofah.lnk" "$INSTDIR\loofah.exe" "" "$INSTDIR\loofah.exe" 0

  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "DisplayName" "Loofah"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "Publisher" "RabbitAn"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah" "DisplayIcon" "$INSTDIR\loofah.exe"
SectionEnd

Section "Uninstall"
  SetOutPath "$TEMP"
  Delete "$DESKTOP\Loofah.lnk"
  Delete "$SMPROGRAMS\Loofah\Loofah.lnk"
  RMDir "$SMPROGRAMS\Loofah"

  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Loofah"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Loofah"
SectionEnd
