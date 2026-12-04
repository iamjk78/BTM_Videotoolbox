; Inno Setup skript pro BTM Videotoolbox.
; Kompilace v CI:  iscc /DAppVersion=0.1 /DSourceDir=..\dist\BTMVideotoolbox setup.iss
;
; Uživatelská data nejsou relevantní (aplikace nemá konfiguraci mimo
; QSettings v registru), instalátor pouze zkopíruje appku s bundlovaným
; FFmpeg (viz vcpkg.json + .github/workflows/release.yml).

#ifndef AppVersion
  #define AppVersion "0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\dist\BTMVideotoolbox"
#endif

[Setup]
AppId={{6F1A9C3E-4D8B-4A5E-9C2F-3B8E7D1A6F42}}
AppName=BTM Videotoolbox
AppVersion={#AppVersion}
AppPublisher=Jiri Krejci
AppPublisherURL=https://github.com/iamjk78/BTM_Videotoolbox
DefaultDirName={autopf}\BTMVideotoolbox
DefaultGroupName=BTM Videotoolbox
UninstallDisplayIcon={app}\BTMVideotoolbox.exe
OutputBaseFilename=BTMVideotoolbox-Setup
OutputDir=output
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
; Výchozí instalace bez oprávnění správce (do profilu uživatele).
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
CloseApplications=yes

[Languages]
Name: "czech"; MessagesFile: "compiler:Languages\Czech.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; \
    GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; \
    Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\BTM Videotoolbox"; Filename: "{app}\BTMVideotoolbox.exe"
Name: "{autodesktop}\BTM Videotoolbox"; Filename: "{app}\BTMVideotoolbox.exe"; \
    Tasks: desktopicon

[Run]
; Bez "skipifsilent" — appka se má sama spustit i po tiché instalaci
; z in-app aktualizace (UpdateChecker, /VERYSILENT), ne jen při ruční
; instalaci z instalátoru.
Filename: "{app}\BTMVideotoolbox.exe"; \
    Description: "{cm:LaunchProgram,BTM Videotoolbox}"; \
    Flags: nowait postinstall
