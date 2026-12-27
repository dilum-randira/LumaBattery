[Setup]
AppId=LumaBattery
AppName=LumaBattery
AppVersion=0.2.0
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\LumaBattery
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=dist
OutputBaseFilename=LumaBattery-Setup
UninstallDisplayIcon={app}\LumaBattery.exe
[Files]
Source: "target\release\LumaBattery.exe"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{userprograms}\LumaBattery"; Filename: "{app}\LumaBattery.exe"
