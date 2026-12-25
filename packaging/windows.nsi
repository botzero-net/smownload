; Smownload per-user installer — NSIS 3, built-in zlib, MUI2 only.
; Defines (all absolute paths): OUTPUT, PAYLOAD, VERSION, ICONFILE,
; UNINSTALL_LIST. Example:
;   makensis /DOUTPUT=dist\Smownload-Setup-x64.exe /DPAYLOAD=stage\Smownload \
;     /DVERSION=0.1.1 /DICONFILE=stage\smownload.ico \
;     /DUNINSTALL_LIST=stage\uninstall-list.nsh packaging\windows.nsi
Unicode true

!ifndef OUTPUT
    !error "OUTPUT define required"
!endif
!ifndef PAYLOAD
    !error "PAYLOAD define required"
!endif
!ifndef VERSION
    !error "VERSION define required"
!endif
!ifndef ICONFILE
    !error "ICONFILE define required"
!endif
!ifndef UNINSTALL_LIST
    !error "UNINSTALL_LIST define required"
!endif

Name "Smownload"
OutFile "${OUTPUT}"
SetCompressor zlib
RequestExecutionLevel user

; Locked files are reported with Retry/Abort and cannot be skipped;
; in silent mode the installer aborts instead of waiting on the UI.
AllowSkipFiles off

!define MUI_ICON "${ICONFILE}"
!define MUI_UNICON "${ICONFILE}"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\smownload.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch Smownload"
!include "MUI2.nsh"
!include "LogicLib.nsh"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "Smownload"
VIAddVersionKey "FileDescription" "Smownload installer"
VIAddVersionKey "FileVersion" "${VERSION}.0"
VIAddVersionKey "ProductVersion" "${VERSION}.0"
VIAddVersionKey "LegalCopyright" "MIT, Smownload contributors"
VIAddVersionKey "CompanyName" "botzero-net"
VIAddVersionKey "Comments" "https://github.com/botzero-net/smownload"

; Fixed per-user location: never a user-chosen path, so the uninstaller
; can never be pointed at an arbitrary directory.
Function .onInit
    SetShellVarContext current
    SetRegView 64
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Smownload"
    ; Refuse to install into an occupied folder that isn't ours — an
    ; existing Smownload install (our files present) is an upgrade and is
    ; allowed to proceed.
    ${If} ${FileExists} "$INSTDIR\smownload.exe"
    ${AndIf} ${FileExists} "$INSTDIR\Uninstall.exe"
        ; upgrading an existing Smownload install
    ${ElseIf} ${FileExists} "$INSTDIR\*.*"
        MessageBox MB_ICONSTOP|MB_OK \
            "The folder '$INSTDIR' already contains files that were not installed by Smownload.$\r$\n$\r$\nClose Smownload or move that folder aside, then run the installer again." \
            /SD IDOK
        Abort
    ${EndIf}
FunctionEnd
Function un.onInit
    SetShellVarContext current
    SetRegView 64
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Smownload"
FunctionEnd

Section "Smownload" SecMain
    SetOutPath "$INSTDIR"
    File /r "${PAYLOAD}\*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    CreateShortcut "$SMPROGRAMS\Smownload.lnk" "$INSTDIR\smownload.exe" "" \
        "$INSTDIR\smownload.ico"

    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "DisplayName" "Smownload"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "Publisher" "botzero-net"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "DisplayIcon" '"$INSTDIR\smownload.ico"'
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "URLInfoAbout" "https://github.com/botzero-net/smownload"
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload" \
        "NoRepair" 1
SectionEnd

Section "Uninstall"
    ; If the app is locked (still running), stop before touching anything
    ; rather than leaving a half-removed install.
    ClearErrors
    Delete "$INSTDIR\smownload.exe"
    ${If} ${Errors}
        MessageBox MB_ICONSTOP|MB_OK \
            "Smownload appears to be running or its files are in use.$\r$\nClose it and run the uninstaller again." \
            /SD IDOK
        Abort
    ${EndIf}
    ; Only files the installer placed, enumerated at build time.
    !include "${UNINSTALL_LIST}"
    Delete "$SMPROGRAMS\Smownload.lnk"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Smownload"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
