; ---------------------------------------------------------------------------
; Instalador offline de XStudio Suite para Windows 10/11 (x64) - Inno Setup 6
; Compilar:  ISCC.exe /DAppVersion=1.0.0 installer\installer.iss
; Espera el ejecutable en  dist\XStudio Suite.exe  (lo genera el workflow de CI)
; ---------------------------------------------------------------------------

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#define AppName "XStudio Suite"
#define AppExe "XStudio Suite.exe"
#define AppPublisher "XStudio Suite Project"
#define AppURL "https://github.com/rjprieto939/syntriclone-pro"

[Setup]
AppId={{7D3C2B1A-5E44-4C8B-9B1E-5C1A0F5E2D11}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\{#AppExe}
SetupIconFile=..\resources\icon.ico
OutputDir=Output
OutputBaseFilename=XStudioSuite-Setup-{#AppVersion}-x64
; diccionario grande: los plugins comparten mucho codigo y asi solo se guarda una vez
Compression=lzma2/max
LZMADictionarySize=131072
LZMAUseSeparateProcess=yes
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequiredOverridesAllowed=dialog
ChangesAssociations=yes
VersionInfoVersion={#AppVersion}
VersionInfoDescription={#AppName} - editor de audio y DAW multipista

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "xs10icon"; Description: "Icono en el escritorio para XS-10 (ASR10-Studio standalone)"; GroupDescription: "{cm:AdditionalIcons}"
Name: "assocsclp"; Description: "Asociar los proyectos multipista (.sclp) con {#AppName}"; GroupDescription: "Asociaciones de archivos:"
Name: "vst3folder"; Description: "Crear la carpeta estandar de plugins VST3 e instalar ChromaSuite, PolyMemory, VocalStudio Pro, y todas las maquinas de estudio en ella"; GroupDescription: "Plugins:"; Flags: unchecked

[Dirs]
; carpeta unica de proyectos (la misma que usa el programa); no se borra al desinstalar
Name: "{userdocs}\XStudio\Proyectos"; Flags: uninsneveruninstall
Name: "{userdocs}\XStudio\Proyectos\Crear"; Flags: uninsneveruninstall
Name: "{userdocs}\XStudio\Proyectos\Multipista"; Flags: uninsneveruninstall
Name: "{userdocs}\XStudio\Proyectos\Exportaciones"; Flags: uninsneveruninstall
Name: "{userdocs}\XStudio\Proyectos\Autoguardado"; Flags: uninsneveruninstall
Name: "{commoncf64}\VST3"; Tasks: vst3folder; Check: IsAdminInstallMode

[Files]
Source: "..\dist\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\XStudio Suite.pdb"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\xtraker-engine\*"; DestDir: "{app}\xtraker-engine"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
; ChromaSuite: el VST3 en la carpeta de la app y, si la instalacion es para todos, tambien en la carpeta VST3 comun
Source: "..\dist\Plugins\ChromaSuite.vst3\*"; DestDir: "{app}\Plugins\ChromaSuite.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\ChromaSuite.vst3\*"; DestDir: "{commoncf64}\VST3\ChromaSuite.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\ChromaSuite.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\PolyMemory.vst3\*"; DestDir: "{app}\Plugins\PolyMemory.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\PolyMemory.vst3\*"; DestDir: "{commoncf64}\VST3\PolyMemory.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\PolyMemory.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\VocalStudio Pro.vst3\*"; DestDir: "{app}\Plugins\VocalStudio Pro.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\VocalStudio Pro.vst3\*"; DestDir: "{commoncf64}\VST3\VocalStudio Pro.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\VocalStudio Pro.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\ASR10-Studio.vst3\*"; DestDir: "{app}\Plugins\ASR10-Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\ASR10-Studio.vst3\*"; DestDir: "{commoncf64}\VST3\ASR10-Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\ASR10-Studio.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-12 Turbo.vst3\*"; DestDir: "{app}\Plugins\XS-12 Turbo.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-12 Turbo.vst3\*"; DestDir: "{commoncf64}\VST3\XS-12 Turbo.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\XS-12 Turbo.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-81.vst3\*"; DestDir: "{app}\Plugins\XS-81.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-81.vst3\*"; DestDir: "{commoncf64}\VST3\XS-81.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\XS-81.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-50.vst3\*"; DestDir: "{app}\Plugins\XS-50.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-50.vst3\*"; DestDir: "{commoncf64}\VST3\XS-50.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\XS-50.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-01.vst3\*"; DestDir: "{app}\Plugins\XS-01.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\PLANET PHATT Studio.vst3\*"; DestDir: "{app}\Plugins\PLANET PHATT Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\TRITON Studio.vst3\*"; DestDir: "{app}\Plugins\TRITON Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\EMULATOR III Studio.vst3\*"; DestDir: "{app}\Plugins\EMULATOR III Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\EMULATOR II Studio.vst3\*"; DestDir: "{app}\Plugins\EMULATOR II Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\M1 Studio.vst3\*"; DestDir: "{app}\Plugins\M1 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\M1 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\M1 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\TR-707 Studio.vst3\*"; DestDir: "{app}\Plugins\TR-707 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\TR-707 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\TR-707 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\HR-16 Studio.vst3\*"; DestDir: "{app}\Plugins\HR-16 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\HR-16 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\HR-16 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\MPC60 Studio.vst3\*"; DestDir: "{app}\Plugins\MPC60 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\MPC60 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\MPC60 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\PROTEUS Studio.vst3\*"; DestDir: "{app}\Plugins\PROTEUS Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\PROTEUS Studio.vst3\*"; DestDir: "{commoncf64}\VST3\PROTEUS Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\U-110 Studio.vst3\*"; DestDir: "{app}\Plugins\U-110 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\U-110 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\U-110 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\DX100 Studio.vst3\*"; DestDir: "{app}\Plugins\DX100 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\MPC HYBRID Studio.vst3\*"; DestDir: "{app}\Plugins\MPC HYBRID Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\DX100 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\DX100 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\MPC HYBRID Studio.vst3\*"; DestDir: "{commoncf64}\VST3\MPC HYBRID Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\B-16 Studio.vst3\*"; DestDir: "{app}\Plugins\B-16 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\Consola 1604.vst3\*"; DestDir: "{app}\Plugins\Consola 1604.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\XS-01.vst3\*"; DestDir: "{commoncf64}\VST3\XS-01.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\PLANET PHATT Studio.vst3\*"; DestDir: "{commoncf64}\VST3\PLANET PHATT Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\TRITON Studio.vst3\*"; DestDir: "{commoncf64}\VST3\TRITON Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\EMULATOR III Studio.vst3\*"; DestDir: "{commoncf64}\VST3\EMULATOR III Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\EMULATOR II Studio.vst3\*"; DestDir: "{commoncf64}\VST3\EMULATOR II Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\B-16 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\B-16 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\Consola 1604.vst3\*"; DestDir: "{commoncf64}\VST3\Consola 1604.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\XS-01.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\B-16 Studio.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Consola 1604.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Kingston 90s Workstation.vst3\*"; DestDir: "{app}\Plugins\Kingston 90s Workstation.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\Kingston 90s Workstation.vst3\*"; DestDir: "{commoncf64}\VST3\Kingston 90s Workstation.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\Kingston 90s Workstation.exe"; DestDir: "{app}\Plugins"; Flags: ignoreversion skipifsourcedoesntexist
; las maquinas de estudio por separado: un solo programa que abre la maquina de su nombre (el instalador lo guarda una vez)
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "M1 Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "TR-707 Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "HR-16 Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "MPC60 Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "PROTEUS Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "U-110 Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "DX100 Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "MPC HYBRID Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "PLANET PHATT Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "TRITON Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "EMULATOR III Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Maquinas Clasicas.exe"; DestDir: "{app}\Plugins"; DestName: "EMULATOR II Studio.exe"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Sonidos reales\*"; DestDir: "{app}\Plugins\Sonidos reales"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\Plugins\Sonidos reales\*"; DestDir: "{commoncf64}\VST3\Sonidos reales"; Flags: ignoreversion skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Plugins\MPC3000 Studio\*"; DestDir: "{app}\Plugins\MPC3000 Studio"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\dist\Plugins\MPC3000 Studio\MPC3000 Studio.vst3\*"; DestDir: "{commoncf64}\VST3\MPC3000 Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Tasks: vst3folder; Check: IsAdminInstallMode
Source: "..\dist\Manuales\*.pdf"; DestDir: "{app}\Manuales"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\README.md"; DestDir: "{app}"; DestName: "LEEME.md"; Flags: ignoreversion
; Codificador MP3 opcional: si el CI deja lame.exe en dist\, se incluye
Source: "..\dist\lame.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{group}\Proyectos de XStudio"; Filename: "{userdocs}\XStudio\Proyectos"
Name: "{group}\Manuales"; Filename: "{app}\Manuales"; Check: DirExists(ExpandConstant('{app}\Manuales'))
Name: "{group}\{cm:UninstallProgram,{#AppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon
Name: "{group}\XS-10 (ASR10-Studio)"; Filename: "{app}\Plugins\ASR10-Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\ASR10-Studio.exe'))
Name: "{group}\XS-12 Turbo"; Filename: "{app}\Plugins\XS-12 Turbo.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\XS-12 Turbo.exe'))
Name: "{group}\XS-81"; Filename: "{app}\Plugins\XS-81.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\XS-81.exe'))
Name: "{group}\XS-50"; Filename: "{app}\Plugins\XS-50.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\XS-50.exe'))
Name: "{group}\XS-01"; Filename: "{app}\Plugins\XS-01.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\XS-01.exe'))
Name: "{group}\B-16 Studio"; Filename: "{app}\Plugins\B-16 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\B-16 Studio.exe'))
Name: "{group}\Consola 1604"; Filename: "{app}\Plugins\Consola 1604.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\Consola 1604.exe'))
Name: "{group}\Kingston 90s Workstation"; Filename: "{app}\Plugins\Kingston 90s Workstation.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\Kingston 90s Workstation.exe'))
Name: "{group}\M1 Studio"; Filename: "{app}\Plugins\M1 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\M1 Studio.exe'))
Name: "{group}\TR-707 Studio"; Filename: "{app}\Plugins\TR-707 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\TR-707 Studio.exe'))
Name: "{group}\HR-16 Studio"; Filename: "{app}\Plugins\HR-16 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\HR-16 Studio.exe'))
Name: "{group}\MPC60 Studio"; Filename: "{app}\Plugins\MPC60 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\MPC60 Studio.exe'))
Name: "{group}\PROTEUS Studio"; Filename: "{app}\Plugins\PROTEUS Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\PROTEUS Studio.exe'))
Name: "{group}\U-110 Studio"; Filename: "{app}\Plugins\U-110 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\U-110 Studio.exe'))
Name: "{group}\DX100 Studio"; Filename: "{app}\Plugins\DX100 Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\DX100 Studio.exe'))
Name: "{group}\MPC HYBRID Studio"; Filename: "{app}\Plugins\MPC HYBRID Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\MPC HYBRID Studio.exe'))
Name: "{group}\PLANET PHATT Studio"; Filename: "{app}\Plugins\PLANET PHATT Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\PLANET PHATT Studio.exe'))
Name: "{group}\TRITON Studio"; Filename: "{app}\Plugins\TRITON Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\TRITON Studio.exe'))
Name: "{group}\EMULATOR III Studio"; Filename: "{app}\Plugins\EMULATOR III Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\EMULATOR III Studio.exe'))
Name: "{group}\EMULATOR II Studio"; Filename: "{app}\Plugins\EMULATOR II Studio.exe"; WorkingDir: "{app}\Plugins"; Check: FileExists(ExpandConstant('{app}\Plugins\EMULATOR II Studio.exe'))
Name: "{group}\MPC3000 Studio"; Filename: "{app}\Plugins\MPC3000 Studio\MPC3000 Studio.exe"; WorkingDir: "{app}\Plugins\MPC3000 Studio"; Check: FileExists(ExpandConstant('{app}\Plugins\MPC3000 Studio\MPC3000 Studio.exe'))
Name: "{autodesktop}\XS-10 (ASR10-Studio)"; Filename: "{app}\Plugins\ASR10-Studio.exe"; WorkingDir: "{app}\Plugins"; Tasks: xs10icon; Check: FileExists(ExpandConstant('{app}\Plugins\ASR10-Studio.exe'))

[Registry]
Root: HKA; Subkey: "Software\Classes\.sclp"; ValueType: string; ValueName: ""; ValueData: "SyntriClonePro.Session"; Flags: uninsdeletevalue; Tasks: assocsclp
Root: HKA; Subkey: "Software\Classes\SyntriClonePro.Session"; ValueType: string; ValueName: ""; ValueData: "Sesion multipista de {#AppName}"; Flags: uninsdeletekey; Tasks: assocsclp
Root: HKA; Subkey: "Software\Classes\SyntriClonePro.Session\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"; Tasks: assocsclp
Root: HKA; Subkey: "Software\Classes\SyntriClonePro.Session\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""; Tasks: assocsclp
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".wav"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".flac"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".ogg"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".mp3"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".aiff"; ValueData: ""

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#StringChange(AppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
