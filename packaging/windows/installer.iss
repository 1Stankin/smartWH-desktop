[Setup]
AppId={{BC34524F-9985-437D-AFD5-B7E6E37CBD18}
AppName=Smart Warehouse Desktop
AppVersion={#AppVersion}
AppPublisher=1Stankin
DefaultDirName={localappdata}\Programs\Smart Warehouse Desktop
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
DisableProgramGroupPage=yes
SetupIconFile=smartwh.ico
UninstallDisplayIcon={app}\smartWH-desktop.exe
OutputBaseFilename={#OutputBase}
OutputDir={#DistDir}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Smart Warehouse Desktop"; Filename: "{app}\smartWH-desktop.exe"; IconFilename: "{app}\smartWH-desktop.exe"; AppUserModelID: "1Stankin.SmartWarehouse.Desktop"
