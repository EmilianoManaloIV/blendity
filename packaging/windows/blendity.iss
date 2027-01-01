; SPDX-License-Identifier: GPL-2.0-or-later
; Blendity's Windows installer (task 0076), for Inno Setup 6: a per-user install (no administrator needed) into
; %LOCALAPPDATA%\Programs\Blendity-<version>, Start menu and optional desktop shortcuts, .scene files opening in Blendity, and an
; uninstaller in Settings > Apps. Built by `build.bat installer` or the release workflow:
;   ISCC /DAppVersion=1.2.7 /DDist=..\..\dist\windows /DIcons=<dir with blendity.ico> packaging\windows\blendity.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef Dist
  #define Dist "..\..\dist\windows"
#endif
#ifndef Icons
  #define Icons "..\..\build\icons"
#endif

[Setup]
AppId=Blendity-{#AppVersion}
AppName=Blendity
AppVersion={#AppVersion}
AppPublisher=Emiliano Manalo
AppPublisherURL=https://github.com/EmilianoManaloIV/blendity
; {autopf}: %LOCALAPPDATA%\Programs for one user, Program Files when installing for everyone.
DefaultDirName={autopf}\Blendity-{#AppVersion}
DefaultGroupName=Blendity {#AppVersion}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\..\LICENSE
OutputDir=..\..\dist\installers
OutputBaseFilename=Blendity-Setup-{#AppVersion}
SetupIconFile={#Icons}\blendity.ico
UninstallDisplayIcon={app}\blendity.ico
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ChangesAssociations=yes
; Updates from inside Blendity (task 0079): it closes itself; [Run] starts it again after a silent install.
CloseApplications=yes

[Types]
Name: "full"; Description: "Blendity with Blender's libraries (recommended)"
Name: "lite"; Description: "Blendity only (dependency-free; the libraries can be added later)"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "program"; Description: "Blendity"; Types: full lite custom; Flags: fixed
Name: "libs"; Description: "Blender's libraries (Embree, OpenImageDenoise, OpenColorIO, Jolt, FFmpeg...)"; Types: full

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "sceneassoc"; Description: "Open .scene files with Blendity"; GroupDescription: "File types:"

[Files]
Source: "{#Dist}\Blendity.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: program
; The full build and Blender's libraries (task 0080): Blendity hands over to them when they load.
Source: "{#Dist}\Blendity-full.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: libs
Source: "{#Dist}\*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist; Components: libs
Source: "{#Dist}\datafiles\*"; DestDir: "{app}\datafiles"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Components: libs
; The GPU shaders the build compiled (task 0211): the first GPU view doesn't wait for them.
Source: "{#Dist}\shaders\*"; DestDir: "{app}\shaders"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist; Components: libs
Source: "{#Dist}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "..\..\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\docs\MANUAL.md"; DestDir: "{app}\docs"; Flags: ignoreversion
; The Live Link bridges, for the Live Link window's Install a Bridge (task 0278); the Unreal plugin's replay session with it
Source: "..\..\bridges\*"; DestDir: "{app}\bridges"; Excludes: "__pycache__,*.pyc"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\..\tests\fixtures\livelink_stream.bin"; DestDir: "{app}\bridges\unreal\BlendityLiveLink\Resources"; Flags: ignoreversion
Source: "{#Icons}\blendity.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Blendity {#AppVersion}"; Filename: "{app}\Blendity.exe"; IconFilename: "{app}\blendity.ico"
Name: "{autodesktop}\Blendity {#AppVersion}"; Filename: "{app}\Blendity.exe"; IconFilename: "{app}\blendity.ico"; Tasks: desktopicon

[Registry]
; Per user (HKCU\Software\Classes), so no administrator is needed; removed with the uninstaller.
Root: HKA; Subkey: "Software\Classes\.scene"; ValueType: string; ValueName: ""; ValueData: "Blendity.Scene.{#AppVersion}"; Flags: uninsdeletekeyifempty; Tasks: sceneassoc
Root: HKA; Subkey: "Software\Classes\Blendity.Scene.{#AppVersion}"; ValueType: string; ValueName: ""; ValueData: "Blendity Scene"; Flags: uninsdeletekey; Tasks: sceneassoc
Root: HKA; Subkey: "Software\Classes\Blendity.Scene.{#AppVersion}\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\blendity.ico"; Tasks: sceneassoc
Root: HKA; Subkey: "Software\Classes\Blendity.Scene.{#AppVersion}\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Blendity.exe"" ""%1"""; Tasks: sceneassoc

[InstallDelete]
; Installed without the libraries over an install that had them: the old full build mustn't stay to be handed over to.
Type: files; Name: "{app}\Blendity-full.exe"; Components: not libs
Type: files; Name: "{app}\*.dll"; Components: not libs
Type: filesandordirs; Name: "{app}\datafiles"; Components: not libs

[Run]
Filename: "{app}\Blendity.exe"; Flags: nowait skipifnotsilent; Check: UpdatedFromBlendity
Filename: "{app}\Blendity.exe"; Description: "{cm:LaunchProgram,Blendity}"; Flags: nowait postinstall skipifsilent

[Code]
// An update started from inside Blendity (task 0079) runs silently: start Blendity again when it is done. A silent
// install from a script (CI, an administrator) doesn't, unless it asks with /RESTARTBLENDITY.
function UpdatedFromBlendity: Boolean;
begin
  Result := (Pos('/RESTARTBLENDITY', UpperCase(GetCmdTail)) > 0);
end;

// An older uninstaller must leave a newer editor's default association alone.
procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  DefaultApp: String;
begin
  if Step <> usUninstall then Exit;
  if RegQueryStringValue(HKA, 'Software\Classes\.scene', '', DefaultApp) then
    if DefaultApp = 'Blendity.Scene.{#AppVersion}' then
      RegDeleteValue(HKA, 'Software\Classes\.scene', '');
end;
