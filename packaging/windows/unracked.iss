; Inno Setup script for the Windows installer. Built by
; packaging/windows/package.sh, which passes:
;   /DVersion=1.2.3 /DStageDir=<dir with VST3\, CLAP\, LICENSE.txt, README.txt>
;   /DOutputDir=<dir>
;
; Installs VST3 into Common Files\VST3 and CLAP into Common Files\CLAP,
; the standard locations every host scans. Installing "for me only"
; uses the per-user equivalents (%LOCALAPPDATA%\Programs\Common\...).

#ifndef Version
  #error Pass /DVersion=MAJOR.MINOR.PATCH
#endif
#ifndef StageDir
  #error Pass /DStageDir=...
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
; Never change AppId: it is how upgrades find the installed copy.
AppId={{0C0CC76D-B228-4388-931B-7E4C3110C1D3}
AppName=Unracked
AppVersion={#Version}
AppVerName=Unracked {#Version}
AppPublisher=Little Fish Audio
AppPublisherURL=https://github.com/stevelittlefish/unracked-vst
AppSupportURL=https://github.com/stevelittlefish/unracked-vst/issues
AppUpdatesURL=https://github.com/stevelittlefish/unracked-vst/releases
DefaultDirName={autopf64}\Little Fish Audio\Unracked
DisableDirPage=yes
DisableProgramGroupPage=yes
LicenseFile={#StageDir}\LICENSE.txt
OutputDir={#OutputDir}
OutputBaseFilename=Unracked-{#Version}-Windows-x64-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Unracked {#Version}

[Types]
Name: "full"; Description: "VST3 and CLAP"
Name: "custom"; Description: "Choose formats"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugins"; Types: full custom
Name: "clap"; Description: "CLAP plugins"; Types: full custom

[Files]
Source: "{#StageDir}\VST3\*"; DestDir: "{autocf64}\VST3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\CLAP\*"; DestDir: "{autocf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#StageDir}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\README.txt"; DestDir: "{app}"; Flags: ignoreversion
