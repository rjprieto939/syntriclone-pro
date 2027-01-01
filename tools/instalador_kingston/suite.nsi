; Instalador unico de XStudio Suite + maquinas del usuario. PRIVADO: lleva sus ROM y sonidos. No publicar.
Unicode true
!include LogicLib.nsh
!include MUI2.nsh
!include x64.nsh
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\{7D3C2B1A-5E44-4C8B-9B1E-5C1A0F5E2D11}_is1"
Name "XStudio Suite Completo"
OutFile "${SALIDA}"
RequestExecutionLevel admin
SetCompressor lzma
SetCompressorDictSize 64
ManifestDPIAware true
ShowInstDetails show
SpaceTexts none
Var App
Var Modo
!define MUI_ICON "${ICONO}"
!define MUI_WELCOMEPAGE_TITLE "XStudio Suite Completo"
!define MUI_WELCOMEPAGE_TEXT "Instala todo de una vez: XStudio Suite, la Kingston 90s Workstation, la MPC3000 y todas las maquinas, con sus sistemas, sonidos, fotos y manuales, y los VST3 para otros programas.$\r$\n$\r$\nNo tienes que buscar ninguna carpeta ni tener internet. Pulsa Instalar y espera unos minutos."
!define MUI_FINISHPAGE_TITLE "Listo"
!define MUI_FINISHPAGE_TEXT "Tienes en el escritorio los accesos a XStudio Suite y a la Kingston.$\r$\n$\r$\nLa primera vez que abras la Kingston dejala abierta unos minutos: prepara los sonidos del ASR-10, la M1, el Proteus y el U-110."
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Abrir XStudio Suite ahora"
!define MUI_FINISHPAGE_RUN_FUNCTION Abrir
!define MUI_FINISHPAGE_NOAUTOCLOSE
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_LANGUAGE "Spanish"

Function Abrir
  Exec '"$WINDIR\explorer.exe" "$App\XStudio Suite.exe"'      ; sin permisos de administrador
FunctionEnd
Function .onInit
  SetShellVarContext current
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Hace falta Windows de 64 bits."
    Abort
  ${EndIf}
FunctionEnd

Section "Todo"
  SetShellVarContext current
  SetRegView 64
  InitPluginsDir
  SetOutPath "$PLUGINSDIR"
  DetailPrint "Preparando XStudio Suite..."
  SetCompress off
  File "/oname=suite.exe" "${SUITE}"
  SetCompress auto
  ; si ya habia una instalacion solo para este usuario, se actualiza esa misma
  StrCpy $Modo "/ALLUSERS"
  ReadRegStr $0 HKCU "${KEY}" "InstallLocation"
  ${If} $0 != ""
    StrCpy $Modo "/CURRENTUSER"
  ${EndIf}
  DetailPrint "Instalando XStudio Suite (unos minutos)..."
  ExecWait '"$PLUGINSDIR\suite.exe" /SP- /SILENT /SUPPRESSMSGBOXES /NORESTART /LANG=spanish $Modo /TASKS="desktopicon,xs10icon,assocsclp,vst3folder"' $1
  Delete "$PLUGINSDIR\suite.exe"
  ClearErrors
  ReadRegStr $App HKCU "${KEY}" "InstallLocation"
  ${If} $App == ""
    ReadRegStr $App HKLM "${KEY}" "InstallLocation"
  ${EndIf}
  ${If} $App == ""
    StrCpy $App "$PROGRAMFILES64\XStudio Suite"
  ${EndIf}
  StrCpy $2 $App 1 -1
  ${If} $2 == "\"
    StrCpy $App $App -1
  ${EndIf}
  ${If} $1 != 0
  ${OrIfNot} ${FileExists} "$App\XStudio Suite.exe"
    MessageBox MB_ICONSTOP "XStudio Suite no se instalo (codigo $1). Si XStudio o la Kingston estan abiertos, cierralos y prueba otra vez."
    Abort "No se pudo instalar XStudio Suite."
  ${EndIf}
  DetailPrint "XStudio Suite instalado en $App"

  DetailPrint "Instalando sonidos, sistemas y fotos de las maquinas..."
  SetOutPath "$DOCUMENTS\XStudio\Kingston"
  File "datos\Kingston sonidos.k9p"
  SetOutPath "$DOCUMENTS\XStudio\Sonidos MPC60"
  File "datos\Sonidos MPC60\*.*"
  SetOutPath "$DOCUMENTS\XStudio"
  File "datos\ESTUDIO MIDI.txt"
  SetOutPath "$DOCUMENTS\XStudio\Kits XStudio"
  File /r "datos\Kits XStudio\*.*"
  SetOutPath "$DOCUMENTS\XStudio Maquinas"
  File /r "datos\maquinas\*.*"

  DetailPrint "Instalando los VST3 para otros programas..."
  CreateDirectory "$COMMONFILES64\VST3"
  CopyFiles /SILENT "$App\Plugins\*.vst3" "$COMMONFILES64\VST3"
  ${If} ${FileExists} "$App\Plugins\MPC3000 Studio\MPC3000 Studio.vst3\*.*"
    CopyFiles /SILENT "$App\Plugins\MPC3000 Studio\MPC3000 Studio.vst3" "$COMMONFILES64\VST3"
    CreateDirectory "$APPDATA\MPC3000-Studio\mame"
    CopyFiles /SILENT "$App\Plugins\MPC3000 Studio\MPC3000-MAME\*.*" "$APPDATA\MPC3000-Studio\mame"
    CreateDirectory "$APPDATA\MPC3000-Studio\roms\mpc3000"
    CopyFiles /SILENT "$DOCUMENTS\XStudio Maquinas\mpc3000\MPC.SYS" "$APPDATA\MPC3000-Studio\roms\mpc3000\mpc.sys"
  ${EndIf}
  SetOutPath "$App\Plugins"
  CreateShortcut "$DESKTOP\Kingston 90s Workstation.lnk" "$App\Plugins\Kingston 90s Workstation.exe"
  ClearErrors
  DetailPrint "Todo instalado."
SectionEnd
