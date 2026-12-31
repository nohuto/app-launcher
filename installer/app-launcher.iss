#define AppId "489be660-9779-4a50-b989-f72ac01b18a8"
#define AppName "AppLauncher"
#define AppExeName "app-launcher.exe"
#define InstanceName "app-launcher"
#define BuildDir "..\\build\\x64-release\\Release"
#define AppVersion GetFileVersionString(AddBackslash(BuildDir) + AppExeName)
#define DataDir "{localappdata}\Noverse\AppLauncher"

[Setup]
AppId={#AppId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=nohuto
AppPublisherURL=https://github.com/nohuto/app-launcher
AppSupportURL=https://discord.noverse.dev
AppUpdatesURL=https://github.com/nohuto/app-launcher/releases
VersionInfoVersion={#AppVersion}
AppCopyright=(C) 2026 nohuto
DefaultDirName={#DataDir}
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
SetupIconFile=..\resources\launcher.ico
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppExeName}
; custom images avoid the dark default
WizardSmallImageFile=images\small-*.png
WizardImageFile=images\large-*.png
WizardSmallImageFileDynamicDark=images\small-*.png
WizardImageFileDynamicDark=images\large-*.png
SolidCompression=yes
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.14393
PrivilegesRequired=lowest
WizardStyle=modern dynamic
OutputDir=..\build\dist
OutputBaseFilename=app-launcher-Setup-{#AppVersion}-x64

[Tasks]
Name: "startup"; Description: "Start with Windows"; Flags: checkedonce
Name: "startmenu"; Description: "Start menu shortcut"; Flags: checkedonce

[Files]
Source: "{#BuildDir}\{#AppExeName}"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Tasks: startmenu

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "{#InstanceName}"; ValueData: """{app}\{#AppExeName}"""; Tasks: startup
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "{#InstanceName}"; Flags: uninsdeletevalue

[Code]
var
  WasRunning: Boolean;

procedure StopLauncher;
var
  Window: HWND;
  Tries: Integer;
begin
  Window := FindWindowByClassName('{#InstanceName}');
  if Window = 0 then
    Exit;
  WasRunning := True;
  PostMessage(Window, $10, 0, 0); // WM_CLOSE
  while CheckForMutexes('{#InstanceName}') and (Tries < 100) do begin
    Sleep(50);
    Tries := Tries + 1;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopLauncher;
  Result := '';
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssDone) and not WizardSilent then
    WasRunning := False;
end;

procedure DeinitializeSetup;
var
  Code: Integer;
begin
  if WasRunning then
    Exec(ExpandConstant('{app}\{#AppExeName}'), '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Folder: String;
begin
  if CurUninstallStep = usUninstall then
    StopLauncher;
  if CurUninstallStep <> usPostUninstall then
    Exit;
  Folder := ExpandConstant('{#DataDir}');
  if not RemoveDir(Folder) and DirExists(Folder) and not UninstallSilent then
    if MsgBox('Also remove AppLauncher''s data? This deletes your preferences, theme presets and launch history.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
      DelTree(Folder, True, True, True);
  RemoveDir(ExtractFileDir(Folder));
end;

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Start AppLauncher (Ctrl+Space opens it)"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: files; Name: "{#DataDir}\catalog.*"
