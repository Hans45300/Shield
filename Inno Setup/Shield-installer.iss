#define MyAppVersion "1.0.0"

[Setup]
AppName=Shield Synthesizer
AppVersion={#MyAppVersion}
AppPublisher=Marc Scheffer
AppPublisherURL=https://github.com/Hans45/Shield
AppSupportURL=https://github.com/Hans45/Shield/issues
AppUpdatesURL=https://github.com/Hans45/Shield/releases
DefaultDirName={autopf}\Shield
DefaultGroupName=Shield Synthesizer
AllowNoIcons=yes
LicenseFile=..\LICENSE
InfoBeforeFile=..\README.md
ShowLanguageDialog=yes
DisableWelcomePage=no
UninstallDisplayIcon={app}\Shield.exe
OutputDir=..\Installer
OutputBaseFilename=Shield-setup-{#MyAppVersion}
; SetupIconFile=images\inno setup graphics\Shield.ico
Compression=lzma2/ultra64
SolidCompression=yes
; WizardImageFile=images\inno setup graphics\Shield_wizard.png
; WizardImageFileDynamicDark=images\inno setup graphics\Shield_wizard.png
WizardStyle=modern dynamic windows11
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible
PrivilegesRequired=lowest

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Complete Installation"
Name: "factoryOnly"; Description: "Factory Patches Only Installation"
Name: "custom"; Description: "Custom Installation"; Flags: iscustom

[Components]
Name: "standalone"; Description: "Standalone Application"; Types: full custom factoryOnly
Name: "vst3"; Description: "VST3 Plugin"; Types: full custom factoryOnly
Name: "lv2"; Description: "LV2 Plugin"; Types: full custom factoryOnly
Name: "patches"; Description: "Patches Banks"; Types: full custom factoryOnly
Name: "Patches"; Description: "Factory Patches"; Types: full custom factoryOnly
Name: "DevicesProfiles"; Description: "Devices Profiles"; Types: full custom factoryOnly
[Dirs]
Name: "{userdocs}\Shield"; Flags: uninsneveruninstall; Check: not IsAdminInstallMode
Name: "{userdocs}\Shield\Patches"; Flags: uninsneveruninstall; Check: not IsAdminInstallMode
Name: "{commondocs}\Shield\Patches"; Flags: uninsneveruninstall
Name: "{commondocs}\Shield\Devices Profiles"; Flags: uninsneveruninstall

[Files]
; Application standalone (autonome - aucun DLL externe requis)
Source: "..\build\Shield_artefacts\Release\Standalone\Shield.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion

; Plugin VST3
Source: "..\build\Shield_artefacts\Release\VST3\Shield.vst3\*"; DestDir: "{commoncf}\VST3\Marc Scheffer\Shield.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
; Plugin LV2
Source: "..\build\Shield_artefacts\Release\LV2\Shield.lv2\*"; DestDir: "{commoncf}\LV2\Marc Scheffer"; Components: lv2; Flags: ignoreversion recursesubdirs createallsubdirs

; Documentation et licence
Source: "..\README.md"; DestDir: "{commondocs}\Shield"; Flags: ignoreversion; Check: IsAdminInstallMode
Source: "..\LICENSE"; DestDir: "{commondocs}\Shield"; Flags: ignoreversion; Check: IsAdminInstallMode
Source: "..\README.md"; DestDir: "{userdocs}\Shield"; Flags: ignoreversion; Check: not IsAdminInstallMode
Source: "..\LICENSE"; DestDir: "{userdocs}\Shield"; Flags: ignoreversion; Check: not IsAdminInstallMode

; Factory Presets (repertoire public pour les plugins)
Source: "..\patches\importable banks\*"; DestDir: "{commondocs}\Shield\Patches\"; Components: Patches; Flags: ignoreversion recursesubdirs createallsubdirs; Check: IsAdminInstallMode
Source: "..\patches\importable banks\*"; DestDir: "{userdocs}\Shield\Patches\"; Components: Patches; Flags: ignoreversion recursesubdirs createallsubdirs; Check: not IsAdminInstallMode

[Icons]
Name: "{group}\Shield Synthesizer"; Filename: "{app}\Shield.exe"; Components: standalone
Name: "{group}\Shield Readme"; Filename: "{commondocs}\Shield\README.md"
Name: "{group}\Shield License"; Filename: "{commondocs}\Shield\COPYING"
Name: "{group}\{cm:UninstallProgram,Shield}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Shield Synthesizer"; Filename: "{app}\Shield.exe"; Components: standalone; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked; Components: standalone

[Run]
Filename: "{app}\Shield.exe"; Description: "{cm:LaunchProgram,Shield Synthesizer}"; Flags: nowait postinstall skipifsilent; Components: standalone