; PsiphonOverXray Inno Setup script (compiled by scripts/build-deploy.sh on
; Windows when ISCC is available; pass /DAppVersion=, /DSrcDir=, /DOutDir=).
; SrcDir is the deployed build tree (PsiphonOverXray.exe + Qt runtime from
; windeployqt + helper binaries). The wizard sidebar image lives next to
; this script (wizard-sidebar.bmp, regenerated from the app icon artwork).

#define AppName "PsiphonOverXray"
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SrcDir
  #define SrcDir "..\..\build\Release"
#endif
#ifndef OutDir
  #define OutDir "..\..\dist"
#endif
#ifndef SetupArch
  #define SetupArch "x64"
#endif

[Setup]
AppId={{7E4A2C10-3B8F-4D5A-9E21-1F0A5B6C7D8E}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=PsiphonOverXray
AppPublisherURL=https://github.com/
DefaultDirName={autopf}\PsiphonOverXray
DefaultGroupName=PsiphonOverXray
DisableProgramGroupPage=yes
OutputDir={#OutDir}
OutputBaseFilename=PsiphonOverXray-{#AppVersion}-windows-installer-{#SetupArch}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern dynamic
LicenseFile=LICENSE.apache.txt
WizardImageFile=wizard-sidebar.bmp
SetupIconFile=PsiphonOverXray-installer.ico
UninstallDisplayIcon={app}\PsiphonOverXray.exe
ArchitecturesAllowed=x64compatible arm64
ArchitecturesInstallIn64BitMode=x64compatible arm64

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "persian"; MessagesFile: "Persian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SrcDir}\PsiphonOverXray.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SrcDir}\xray.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SrcDir}\sing-box.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SrcDir}\psiphon-tunnel-core.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SrcDir}\wintun.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SrcDir}\libcronet.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SrcDir}\*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#SrcDir}\platforms\*"; DestDir: "{app}\platforms"; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist
Source: "{#SrcDir}\imageformats\*"; DestDir: "{app}\imageformats"; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist
Source: "{#SrcDir}\tls\*"; DestDir: "{app}\tls"; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist
Source: "{#SrcDir}\qml\*"; DestDir: "{app}\qml"; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist
Source: "{#SrcDir}\resources\*"; DestDir: "{app}\resources"; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist
Source: "THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\PsiphonOverXray"; Filename: "{app}\PsiphonOverXray.exe"
Name: "{autodesktop}\PsiphonOverXray"; Filename: "{app}\PsiphonOverXray.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\PsiphonOverXray.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
