; Inno Setup script for the cross-platform Ditto build.
#ifndef MyAppVersion
#define MyAppVersion "4.0.2"
#endif

[Setup]
AppName=RDitto
AppVersion={#MyAppVersion}
AppPublisher=RDitto
DefaultDirName={autopf}\RDitto
DefaultGroupName=RDitto
OutputDir=..\..\dist
OutputBaseFilename=RDitto_{#MyAppVersion}_x64-setup
SetupIconFile=..\..\resources\ditto.ico
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Files]
Source: "..\..\stage\RDitto.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\stage\share\ditto\*"; DestDir: "{app}\share\ditto"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\RDitto"; Filename: "{app}\RDitto.exe"; IconFilename: "{app}\RDitto.exe"
Name: "{autodesktop}\RDitto"; Filename: "{app}\RDitto.exe"; IconFilename: "{app}\RDitto.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop icon"; GroupDescription: "Additional icons:"

[Run]
Filename: "{app}\RDitto.exe"; Description: "Launch RDitto"; Flags: nowait postinstall skipifsilent
