; FreeHEIC installer (Inno Setup 6.3 or later)
; SPDX-License-Identifier: LGPL-3.0-or-later
;
; Build:  iscc /DAppVersion=1.0.0 /DDistDir=..\dist /DAppURL=https://github.com/OWNER/FreeHEIC installer\FreeHEIC.iss
; DistDir must contain x64\, x86\ and arm64\ folders, each with
; FreeHeicCodec.dll, FreeHevcDecoder.dll, heic2jpg.exe and FreeHeicCheck.exe.
;
; Silent install:   FreeHEIC-Setup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
; Without video:    add /COMPONENTS="photos,convert"

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
; Numeric version for the file properties (tags like 1.1.0-rc1 are not numeric).
#ifndef AppVersionNumeric
  #define AppVersionNumeric AppVersion
#endif
#ifndef AppURL
  #define AppURL "https://github.com/"
#endif
#ifndef DistDir
  #define DistDir "..\dist"
#endif

[Setup]
; Never change AppId: upgrades and uninstall rely on it.
AppId={{6F2B8C1E-4D3A-4E7B-9C21-5A8F0D3E7B14}
AppName=FreeHEIC
AppVersion={#AppVersion}
AppVerName=FreeHEIC {#AppVersion}
AppPublisher=FreeHEIC contributors
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
AppComments=Open-source HEIC photo and HEVC video support for Windows
DefaultDirName={autopf}\FreeHEIC
DefaultGroupName=FreeHEIC
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible or arm64
ArchitecturesInstallIn64BitMode=x64compatible or arm64
MinVersion=10.0.17763
WizardStyle=modern
OutputDir=..\out
OutputBaseFilename=FreeHEIC-Setup-{#AppVersion}
; Moderate, non-solid compression: "max" solid LZMA makes the installer look
; packed/obfuscated to antivirus heuristics, for a saving of a few hundred KB.
Compression=lzma2/normal
SolidCompression=no
UninstallDisplayName=FreeHEIC
UninstallDisplayIcon={app}\heic2jpg.exe
; Explorer may have our DLLs loaded; replace them on restart instead of
; closing Explorer (restartreplace below).
CloseApplications=no
ChangesAssociations=yes
VersionInfoVersion={#AppVersionNumeric}
VersionInfoDescription=FreeHEIC Setup - HEIC photo and HEVC video support for Windows
VersionInfoCompany=FreeHEIC contributors
VersionInfoCopyright=Copyright (C) 2026 FreeHEIC contributors. LGPL-3.0-or-later.
VersionInfoProductName=FreeHEIC
VersionInfoProductVersion={#AppVersionNumeric}
VersionInfoProductTextVersion={#AppVersion}
VersionInfoOriginalFileName=FreeHEIC-Setup-{#AppVersion}.exe
SetupIconFile=..\resources\freeheic.ico

[Types]
Name: "full"; Description: "Photos, videos and Convert to JPG (recommended)"
Name: "photos"; Description: "Photos only"
Name: "custom"; Description: "Choose components"; Flags: iscustom

[Components]
Name: "photos";  Description: "HEIC photos: thumbnails, preview pane and opening in Windows apps"; Types: full photos custom; Flags: fixed
Name: "video";   Description: "HEVC (H.265) video decoder for Media Foundation apps"; Types: full custom
Name: "convert"; Description: """Convert to JPG"" in the right-click menu"; Types: full photos custom

[Files]
; --- Native 64-bit components (x64 or ARM64) ---
Source: "{#DistDir}\x64\FreeHeicCodec.dll";     DestDir: "{app}"; Components: photos;  Check: not IsArm64; Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "{#DistDir}\arm64\FreeHeicCodec.dll";   DestDir: "{app}"; Components: photos;  Check: IsArm64;     Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "{#DistDir}\x64\FreeHevcDecoder.dll";   DestDir: "{app}"; Components: video;   Check: (not IsArm64) and HasMediaFoundation; Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "{#DistDir}\arm64\FreeHevcDecoder.dll"; DestDir: "{app}"; Components: video;   Check: IsArm64 and HasMediaFoundation;     Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "{#DistDir}\x64\heic2jpg.exe";          DestDir: "{app}"; Components: photos;  Check: not IsArm64; Flags: ignoreversion
Source: "{#DistDir}\arm64\heic2jpg.exe";        DestDir: "{app}"; Components: photos;  Check: IsArm64;     Flags: ignoreversion
Source: "{#DistDir}\x64\FreeHeicCheck.exe";     DestDir: "{app}"; Components: photos;  Check: not IsArm64; Flags: ignoreversion
Source: "{#DistDir}\arm64\FreeHeicCheck.exe";   DestDir: "{app}"; Components: photos;  Check: IsArm64;     Flags: ignoreversion

; --- 32-bit components, for 32-bit apps (older Office, IrfanView 32-bit...) ---
Source: "{#DistDir}\x86\FreeHeicCodec.dll";     DestDir: "{app}\x86"; Components: photos; Flags: ignoreversion 32bit regserver restartreplace uninsrestartdelete
Source: "{#DistDir}\x86\FreeHevcDecoder.dll";   DestDir: "{app}\x86"; Components: video;  Check: HasMediaFoundation; Flags: ignoreversion 32bit regserver restartreplace uninsrestartdelete

; --- Documentation ---
Source: "..\README.md";       DestDir: "{app}"; Flags: ignoreversion
Source: "..\COPYING";         DestDir: "{app}"; Flags: ignoreversion
Source: "..\COPYING.LESSER";  DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
; "Convert to JPG" on .heic / .heif / .hif, whatever app owns the extension.
; (On Windows 11 it appears under "Show more options".)
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.heic\shell\FreeHEIC.ConvertToJpg"; ValueType: string; ValueName: ""; ValueData: "Convert to JPG"; Components: convert; Flags: uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.heic\shell\FreeHEIC.ConvertToJpg"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\heic2jpg.exe"",0"; Components: convert
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.heic\shell\FreeHEIC.ConvertToJpg\command"; ValueType: string; ValueName: ""; ValueData: """{app}\heic2jpg.exe"" ""%1"""; Components: convert

Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.heif\shell\FreeHEIC.ConvertToJpg"; ValueType: string; ValueName: ""; ValueData: "Convert to JPG"; Components: convert; Flags: uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.heif\shell\FreeHEIC.ConvertToJpg"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\heic2jpg.exe"",0"; Components: convert
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.heif\shell\FreeHEIC.ConvertToJpg\command"; ValueType: string; ValueName: ""; ValueData: """{app}\heic2jpg.exe"" ""%1"""; Components: convert

Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.hif\shell\FreeHEIC.ConvertToJpg"; ValueType: string; ValueName: ""; ValueData: "Convert to JPG"; Components: convert; Flags: uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.hif\shell\FreeHEIC.ConvertToJpg"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\heic2jpg.exe"",0"; Components: convert
Root: HKLM; Subkey: "SOFTWARE\Classes\SystemFileAssociations\.hif\shell\FreeHEIC.ConvertToJpg\command"; ValueType: string; ValueName: ""; ValueData: """{app}\heic2jpg.exe"" ""%1"""; Components: convert

; "Convert HEIC photos to JPG" on folders and folder backgrounds (any number of files).
Root: HKLM; Subkey: "SOFTWARE\Classes\Directory\shell\FreeHEIC.ConvertFolder"; ValueType: string; ValueName: ""; ValueData: "Convert HEIC photos to JPG"; Components: convert; Flags: uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\Classes\Directory\shell\FreeHEIC.ConvertFolder"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\heic2jpg.exe"",0"; Components: convert
Root: HKLM; Subkey: "SOFTWARE\Classes\Directory\shell\FreeHEIC.ConvertFolder\command"; ValueType: string; ValueName: ""; ValueData: """{app}\heic2jpg.exe"" ""%1"""; Components: convert
Root: HKLM; Subkey: "SOFTWARE\Classes\Directory\Background\shell\FreeHEIC.ConvertFolder"; ValueType: string; ValueName: ""; ValueData: "Convert HEIC photos here to JPG"; Components: convert; Flags: uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\Classes\Directory\Background\shell\FreeHEIC.ConvertFolder"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\heic2jpg.exe"",0"; Components: convert
Root: HKLM; Subkey: "SOFTWARE\Classes\Directory\Background\shell\FreeHEIC.ConvertFolder\command"; ValueType: string; ValueName: ""; ValueData: """{app}\heic2jpg.exe"" ""%V"""; Components: convert

[Icons]
Name: "{autoprograms}\FreeHEIC\Check FreeHEIC installation"; Filename: "{app}\FreeHeicCheck.exe"
Name: "{autoprograms}\FreeHEIC\Read me"; Filename: "{app}\README.md"
Name: "{autoprograms}\FreeHEIC\Uninstall FreeHEIC"; Filename: "{uninstallexe}"

[Run]
; Refresh Explorer's icons so existing .heic files get thumbnails right away.
Filename: "{sys}\ie4uinit.exe"; Parameters: "-show"; Flags: runhidden nowait skipifdoesntexist
Filename: "{app}\FreeHeicCheck.exe"; Description: "Check that everything works"; Flags: postinstall nowait skipifsilent unchecked

[Messages]
FinishedLabel=FreeHEIC is installed. HEIC photos now show thumbnails in File Explorer and open in apps that use Windows' image system (Photo Viewer, Paint, Office and others).%n%nIf a window was already showing your photos, press F5 to refresh it.


[Code]
// Windows "N" editions (and Server without the feature) have no Media
// Foundation; the video decoder can't load there, so don't offer it.
function HasMediaFoundation: Boolean;
begin
  Result := FileExists(ExpandConstant('{sys}\mfplat.dll'));
end;
