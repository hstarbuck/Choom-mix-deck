; Inno Setup script. Build:  ISCC.exe packaging\ChoomMixDeck.iss /DExeDir="C:\path\to\build\ChoomMixDeck_artefacts\Release"
#ifndef ExeDir
  #define ExeDir "..\build\ChoomMixDeck_artefacts\Release"
#endif
[Setup]
AppName=CHOOM MIX DECK
AppVersion=0.1.0
AppPublisher=CHOOM
DefaultDirName={autopf}\CHOOM MIX DECK
DefaultGroupName=CHOOM MIX DECK
OutputBaseFilename=ChoomMixDeck-Setup-0.1.0
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
[Files]
Source: "{#ExeDir}\CHOOM MIX DECK.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: isreadme
Source: "..\docs\*"; DestDir: "{app}\docs"; Flags: recursesubdirs
[Icons]
Name: "{group}\CHOOM MIX DECK"; Filename: "{app}\CHOOM MIX DECK.exe"
Name: "{autodesktop}\CHOOM MIX DECK"; Filename: "{app}\CHOOM MIX DECK.exe"; Tasks: desktopicon
[Tasks]
Name: "desktopicon"; Description: "Create a desktop icon"
[Run]
Filename: "{app}\CHOOM MIX DECK.exe"; Parameters: "--selftest"; Description: "Run the engine self-test"; Flags: postinstall nowait skipifsilent unchecked
