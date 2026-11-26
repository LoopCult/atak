#define AppVer GetEnv("ATAK_VERSION")
[Setup]
AppName=Atak
AppVersion={#AppVer}
AppPublisher=Loop Cult
AppPublisherURL=https://loopcult.com
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
Uninstallable=yes
OutputDir=..\out
OutputBaseFilename=Atak-{#AppVer}-Windows
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2
LicenseFile=..\LICENSE

[Files]
Source: "..\stage\Atak.vst3\*"; DestDir: "{commoncf64}\VST3\Atak.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion
