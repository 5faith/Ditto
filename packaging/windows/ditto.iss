; Inno Setup script for the cross-platform Ditto build.
#ifndef MyAppVersion
#define MyAppVersion "4.0.0"
#endif

[Setup]
AppName=Ditto
AppVersion={#MyAppVersion}
AppPublisher=Ditto
DefaultDirName={autopf}\Ditto
DefaultGroupName=Ditto
OutputDir=..\..\dist
OutputBaseFilename=Ditto-{#MyAppVersion}-windows-x64-setup
SetupIconFile=..\..\resources\ditto.ico
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Files]
Source: "..\..\stage\Ditto.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\stage\share\ditto\*"; DestDir: "{app}\share\ditto"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Ditto"; Filename: "{app}\Ditto.exe"; IconFilename: "{app}\Ditto.exe"
Name: "{autodesktop}\Ditto"; Filename: "{app}\Ditto.exe"; IconFilename: "{app}\Ditto.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop icon"; GroupDescription: "Additional icons:"

[Run]
Filename: "{app}\Ditto.exe"; Description: "Launch Ditto"; Flags: nowait postinstall skipifsilent
