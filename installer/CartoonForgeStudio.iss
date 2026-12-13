; ---------------------------------------------------------------------------
; CartoonForge Studio - Windows installer (Inno Setup 6, TD-042).
;
; Built by scripts\make-installer.bat, which first gathers the files to ship
; into build\installer\stage and passes:
;   /DAppVersion=0.8.16  /DStageDir=<stage folder>  /DOutputDir=<output folder>
; ---------------------------------------------------------------------------

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef StageDir
  #error StageDir is not set: run scripts\make-installer.bat
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

#define AppName "CartoonForge Studio"
#define AppExe "CartoonForgeStudio.exe"

[Setup]
AppId={{6D1F0B5E-6C1B-4E2B-9C6A-CF0A55E1D0A1}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\{#AppExe}
OutputDir={#OutputDir}
OutputBaseFilename=CartoonForgeStudio-{#AppVersion}-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; For this user (no administrator needed) unless the user chooses all users.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autoprograms}\{#AppName} User Guide"; Filename: "{app}\docs\USER_GUIDE.md"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent

; Uninstalling removes only what was installed: projects, settings and
; downloaded models (voices, drawing, story writer) stay where they are.
