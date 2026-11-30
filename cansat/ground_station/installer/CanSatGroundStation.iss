; ============================================================
;  CanSat 지상국 Windows 설치 프로그램 (Inno Setup 6)
;  먼저 PyInstaller 로 dist\CanSatGroundStation\ (onedir) 를 만든 뒤
;  ISCC.exe CanSatGroundStation.iss  로 컴파일합니다.
;  (build_installer.bat 또는 GitHub Actions 가 자동으로 해 줍니다)
; ============================================================
#define AppName "CanSat 지상국"
#define AppExe "CanSatGroundStation.exe"
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#define LangDir AddBackslash(CompilerPath) + "Languages\"

[Setup]
AppId={{6F1B3C2A-9D4E-4C7B-8E21-CA5A7E0C4F31}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=CanSat Team
DefaultDirName={autopf}\CanSat Ground Station
DefaultGroupName={#AppName}
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppExe}
SetupIconFile=..\icon.ico
OutputDir=..\dist
OutputBaseFilename=CanSatGroundStation-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; 관리자 권한 없이도 설치 가능 (설치 화면에서 '모든 사용자' 선택 시 관리자 권한 요청)
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DisableProgramGroupPage=yes

[Languages]
#if FileExists(LangDir + "Korean.isl")
Name: "korean"; MessagesFile: "compiler:Languages\Korean.isl"
#endif
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "..\dist\CanSatGroundStation\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autoprograms}\CanSat 기록 폴더"; Filename: "{userdocs}\CanSat_logs"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Dirs]
Name: "{userdocs}\CanSat_logs"; Flags: uninsneveruninstall

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
