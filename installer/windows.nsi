Unicode true
!include "MUI2.nsh"
!ifndef STAGE
  !define STAGE "..\stage"
!endif
!ifndef VERSION
  !define VERSION "0.1.0"
!endif
Name "REBELS Tune"
OutFile "REBELS-Tune-Setup.exe"
InstallDir "$PROGRAMFILES64\REBELS Tune"
RequestExecutionLevel admin
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Italian"
!insertmacro MUI_LANGUAGE "English"

Section "Plugin VST3" SecVST3
  SetRegView 64
  SetOutPath "$COMMONFILES64\VST3"
  File /r "${STAGE}\VST3\REBELS Tune.vst3"
SectionEnd

Section "App Standalone" SecApp
  SetRegView 64
  SetOutPath "$INSTDIR"
  File "${STAGE}\Standalone\REBELS Tune.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\REBELS Tune"
  CreateShortcut "$SMPROGRAMS\REBELS Tune\REBELS Tune.lnk" "$INSTDIR\REBELS Tune.exe"
  CreateShortcut "$SMPROGRAMS\REBELS Tune\Disinstalla.lnk" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\REBELSTune" "DisplayName" "REBELS Tune"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\REBELSTune" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\REBELSTune" "Publisher" "Rebels Under Rain"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\REBELSTune" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
  SetRegView 64
  RMDir /r "$COMMONFILES64\VST3\REBELS Tune.vst3"
  Delete "$COMMONFILES64\VST3\REBELS Tune.vst3"
  Delete "$SMPROGRAMS\REBELS Tune\*.lnk"
  RMDir "$SMPROGRAMS\REBELS Tune"
  Delete "$INSTDIR\REBELS Tune.exe"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\REBELSTune"
SectionEnd
