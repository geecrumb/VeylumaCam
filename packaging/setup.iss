[Setup]
AppId=VeylumaCam
AppName=VeylumaCam
AppVersion={#VeylumaVersion}
DefaultDirName={autopf}\VeylumaCam
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
DisableProgramGroupPage=yes
DisableDirPage=yes
UninstallDisplayIcon={app}\VeylumaCam.exe
OutputDir=..\packages
OutputBaseFilename=VeylumaCam-{#VeylumaVersion}-Windows-x64-Setup
SetupIconFile=..\cpp\app.ico
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
[Files]
Source: "..\stage\*"; DestDir: "{app}"; Excludes: "VeylumaCamera.dll"; Flags: ignoreversion recursesubdirs
Source: "..\stage\VeylumaCamera.dll"; DestDir: "{app}"; Flags: ignoreversion regserver 64bit
[Icons]
Name: "{autoprograms}\VeylumaCam"; Filename: "{app}\VeylumaCam.exe"
[Run]
Filename: "{app}\VeylumaCam.exe"; Description: "Launch VeylumaCam"; Flags: postinstall nowait skipifsilent
