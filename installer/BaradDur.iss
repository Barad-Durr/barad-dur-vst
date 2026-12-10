; Inno Setup script: Windows installer for Barad-Dur
[Setup]
AppName=Barad-Dur
AppVersion=1.0.0
AppPublisher=BaradDur Audio
DefaultDirName={autopf}\Barad-Dur
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=..
OutputBaseFilename=BaradDur-Windows-Setup
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
Compression=lzma
SolidCompression=yes

[Files]
; the plugin itself goes to the standard VST3 folder, every DAW looks there
Source: "..\dist\Barad-Dur.vst3\*"; DestDir: "{commoncf64}\VST3\Barad-Dur.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
; standalone program
Source: "..\dist\Barad-Dur.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Barad-Dur"; Filename: "{app}\Barad-Dur.exe"
