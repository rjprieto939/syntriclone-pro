; Instalador unico de la KINGSTON 90s WORKSTATION. PRIVADO: lleva las ROM y sonidos del usuario. No publicar.
Unicode true
!include LogicLib.nsh
!include MUI2.nsh
!include x64.nsh
!include FileFunc.nsh
!ifndef MINIMO
  !define MINIMO 60000000        ; el paquete viejo (sin MPC60 ni M1) pesa 42 MB
!endif
!define APP "Kingston 90s Workstation"
!define URL "https://github.com/rjprieto939/syntriclone-pro/actions/runs/51697640326/artifacts/17814670387"
!define REG "Software\Microsoft\Windows\CurrentVersion\Uninstall\Kingston90s"
Name "${APP}"
OutFile "${SALIDA}"
InstallDir "$PROGRAMFILES64\${APP}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
ManifestDPIAware true
ShowInstDetails show
Var Zip
Var Pegado
Var Tar
Var N
!define MUI_ICON "${ICONO}"
!define MUI_UNICON "${ICONO}"
!define MUI_WELCOMEPAGE_TITLE "Kingston 90s Workstation"
!define MUI_WELCOMEPAGE_TEXT "Instala todo de una vez: el programa, el VST3, las 13 maquinas con sus sistemas y fotos, los sonidos de los riddims y la MPC3000.$\r$\n$\r$\nNo tienes que buscar ninguna carpeta. Pulsa Instalar."
!define MUI_FINISHPAGE_TITLE "Listo"
!ifdef PROGRAMA
!define MUI_FINISHPAGE_TEXT "La primera vez deja el programa abierto unos minutos: prepara los sonidos del ASR-10, la M1, el Proteus y el U-110."
!else
!define MUI_FINISHPAGE_TEXT "La primera vez deja el programa abierto unos minutos: prepara los sonidos del ASR-10, la M1, el Proteus y el U-110.$\r$\n$\r$\nPara otra PC usa solo el archivo 'Kingston Instalador Completo.exe' de tu carpeta Descargas."
!endif
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Abrir la Kingston ahora"
!define MUI_FINISHPAGE_RUN_FUNCTION Abrir
!define MUI_FINISHPAGE_NOAUTOCLOSE
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Spanish"

Function Abrir
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\${APP}.exe"'      ; sin permisos de administrador
FunctionEnd

Function .onInit
  SetShellVarContext current
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Hace falta Windows de 64 bits."
    Abort
  ${EndIf}
!ifdef PROGRAMA
  StrCpy $Pegado 2          ; el programa va dentro: no hace falta nada mas
  Return
!endif
  StrCpy $Tar "$WINDIR\Sysnative\tar.exe"
  ${IfNot} ${FileExists} $Tar
    StrCpy $Tar "$SYSDIR\tar.exe"
  ${EndIf}
  !ifdef TAR
    StrCpy $Tar "${TAR}"
  !endif
  ${IfNot} ${FileExists} $Tar
    MessageBox MB_ICONSTOP "Hace falta Windows 10 (version 1803) o Windows 11."
    Abort
  ${EndIf}
  ; el programa va pegado al final de este mismo archivo?
  StrCpy $Pegado 0
  ClearErrors
  FileOpen $0 "$EXEPATH" r
  ${IfNot} ${Errors}
    FileSeek $0 -8 END
    FileRead $0 $1 8
    FileClose $0
    ${If} $1 == "KSTNFULL"
      StrCpy $Pegado 1
    ${EndIf}
  ${EndIf}
FunctionEnd

!macro Mirar CARPETA
  ${If} $Zip == ""
    Push "${CARPETA}"
    Call MirarEn
  ${EndIf}
!macroend
; busca un Kingston-Windows-x64*.zip nuevo y completo
Function MirarEn
  Pop $R0
  ClearErrors
  FindFirst $R1 $R2 "$R0\Kingston-Windows-x64*.zip"
  ${DoUntil} ${Errors}
    FileOpen $R3 "$R0\$R2" r
    ${IfNot} ${Errors}
      FileSeek $R3 0 END $R4
      FileClose $R3
      ${If} $R4 >= ${MINIMO}
        StrCpy $Zip "$R0\$R2"
      ${EndIf}
    ${EndIf}
    ClearErrors
    FindNext $R1 $R2
  ${Loop}
  FindClose $R1
  ClearErrors
FunctionEnd
Function Buscar
  StrCpy $Zip ""
  !insertmacro Mirar "$EXEDIR"
  !insertmacro Mirar "$PROFILE\Downloads"
  !insertmacro Mirar "$PROFILE\OneDrive\Downloads"
  !insertmacro Mirar "$DESKTOP"
  !insertmacro Mirar "$DOCUMENTS"
FunctionEnd

Section "Kingston"
  SetShellVarContext current
!ifndef PROGRAMA
  ${If} $Pegado == 1
    StrCpy $Zip "$EXEPATH"
    DetailPrint "El programa viene dentro de este instalador."
  ${Else}
    Call Buscar
    ${If} $Zip == ""
      MessageBox MB_OKCANCEL|MB_ICONINFORMATION "Solo falta el programa. Al aceptar se abre GitHub en tu navegador y se baja (68 MB). Entra con tu cuenta si te lo pide.$\r$\n$\r$\nNo cierres esta ventana: sigue sola cuando termine la descarga." IDOK bajar
      Abort "Cancelado."
      bajar:
      ExecShell "open" "${URL}"
      DetailPrint "Esperando la descarga del programa en tu carpeta Descargas..."
      StrCpy $N 0
      ${DoWhile} $Zip == ""
        Sleep 1000
        IntOp $N $N + 1
        ${If} $N > 1800
          MessageBox MB_ICONSTOP "No llego la descarga. Baja Kingston-Windows-x64.zip y abre otra vez este instalador."
          Abort "Falta el programa."
        ${EndIf}
        Call Buscar
      ${Loop}
      Sleep 2000
    ${EndIf}
    DetailPrint "Programa encontrado: $Zip"
  ${EndIf}
!endif

  CreateDirectory "$INSTDIR"
  SetOutPath "$INSTDIR"
  DetailPrint "Instalando el programa..."
!ifdef PROGRAMA
  ClearErrors
  File /r "${PROGRAMA}/*.*"
  StrCpy $0 0
  ${If} ${Errors}
    StrCpy $0 1
  ${EndIf}
!else
  nsExec::ExecToLog '"$Tar" -xf "$Zip" -C "$INSTDIR"'
  Pop $0
!endif
  ${If} $0 != 0
  ${OrIfNot} ${FileExists} "$INSTDIR\${APP}.exe"
    MessageBox MB_ICONSTOP "No pude instalar el programa. Si la Kingston esta abierta, cierrala y prueba otra vez. Si no, vuelve a bajar Kingston-Windows-x64.zip."
    Abort "No se pudo instalar el programa."
  ${EndIf}

  DetailPrint "Instalando sonidos, sistemas y fotos de las maquinas..."
  SetOutPath "$DOCUMENTS\XStudio\Kingston"
  File "datos\Kingston sonidos.k9p"
  SetOutPath "$DOCUMENTS\XStudio Maquinas"
  File /r "datos\maquinas\*.*"

  DetailPrint "Instalando los VST3..."
  CreateDirectory "$COMMONFILES64\VST3"
  CopyFiles /SILENT "$INSTDIR\${APP}.vst3" "$COMMONFILES64\VST3"
  ${If} ${FileExists} "$INSTDIR\Plugins\MPC3000 Studio\MPC3000 Studio.vst3\*.*"
    CopyFiles /SILENT "$INSTDIR\Plugins\MPC3000 Studio\MPC3000 Studio.vst3" "$COMMONFILES64\VST3"
    CreateDirectory "$APPDATA\MPC3000-Studio\mame"
    CopyFiles /SILENT "$INSTDIR\Plugins\MPC3000 Studio\MPC3000-MAME\*.*" "$APPDATA\MPC3000-Studio\mame"
    CreateDirectory "$APPDATA\MPC3000-Studio\roms\mpc3000"
    CopyFiles /SILENT "$DOCUMENTS\XStudio Maquinas\mpc3000\MPC.SYS" "$APPDATA\MPC3000-Studio\roms\mpc3000\mpc.sys"
  ${EndIf}
  ClearErrors

  SetOutPath "$INSTDIR"
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\${APP}.exe"
  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\${APP}.exe"
  WriteUninstaller "$INSTDIR\Desinstalar.exe"
  SetRegView 64
  WriteRegStr HKLM "${REG}" "DisplayName" "${APP}"
  WriteRegStr HKLM "${REG}" "UninstallString" '"$INSTDIR\Desinstalar.exe"'
  WriteRegStr HKLM "${REG}" "DisplayIcon" "$INSTDIR\${APP}.exe"

  ; un solo archivo para llevar: este instalador con el programa pegado detras
  ${If} $Pegado == 0
    DetailPrint "Creando el instalador de un solo archivo para otra PC..."
    InitPluginsDir
    FileOpen $0 "$PLUGINSDIR\fin.txt" w
    FileWrite $0 "KSTNFULL"
    FileClose $0
    CreateDirectory "$PROFILE\Downloads"
    nsExec::ExecToLog '"$SYSDIR\cmd.exe" /c copy /y /b "$EXEPATH"+"$Zip"+"$PLUGINSDIR\fin.txt" "$PROFILE\Downloads\Kingston Instalador Completo.exe"'
    Pop $0
    ${If} $0 != 0
      DetailPrint "No pude crear el instalador de un solo archivo (revisa el espacio libre)."
    ${EndIf}
  ${EndIf}
  DetailPrint "Todo instalado."
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$DESKTOP\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP}.lnk"
  RMDir /r "$COMMONFILES64\VST3\${APP}.vst3"
  RMDir /r "$INSTDIR\${APP}.vst3"
  RMDir /r "$INSTDIR\Plugins\MPC3000 Studio"
  RMDir "$INSTDIR\Plugins"
  Delete "$INSTDIR\${APP}.exe"
  Delete "$INSTDIR\LEEME.txt"
  Delete "$INSTDIR\Manual_Kingston.pdf"
  Delete "$INSTDIR\CREDITOS_SONIDOS.txt"
  Delete "$INSTDIR\LICENSE-MAME-BSD.txt"
  Delete "$INSTDIR\Desinstalar.exe"
  RMDir "$INSTDIR"
  SetRegView 64
  DeleteRegKey HKLM "${REG}"
SectionEnd
