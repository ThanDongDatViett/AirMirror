; Inno Setup script. Build with build.ps1.
[Setup]
AppId={{6F0B6C1E-3C0B-4C55-9C0F-7E0A2B7C41D5}
AppName=AirMirror
AppVersion={#Version}
AppPublisher=AirMirror
DefaultDirName={autopf}\AirMirror
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
AppMutex=AirMirror.App
SetupIconFile=..\app\AirMirror\AirMirror.ico
UninstallDisplayIcon={app}\AirMirror.exe
OutputDir=out
OutputBaseFilename=AirMirror-Setup-{#Version}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

[Messages]
WelcomeLabel1=Cài đặt AirMirror
SetupAppTitle=Cài đặt AirMirror
SetupWindowTitle=Cài đặt AirMirror
WizardReady=Sẵn sàng cài đặt
ReadyLabel1=AirMirror sẽ được cài vào máy tính này.
ReadyLabel2a=Bấm Cài đặt để tiếp tục.
ReadyLabel2b=Bấm Cài đặt để tiếp tục.
WizardSelectTasks=Tùy chọn
SelectTasksDesc=Bạn muốn thêm gì nữa?
SelectTasksLabel2=Chọn mục bạn muốn rồi bấm Tiếp.
WizardInstalling=Đang cài đặt
InstallingLabel=Vui lòng chờ trong khi AirMirror được cài đặt.
FinishedHeadingLabel=Đã cài xong AirMirror
FinishedLabel=Bạn có thể mở AirMirror từ menu Start.
FinishedLabelNoIcons=Bạn có thể mở AirMirror từ menu Start.
ClickFinish=Bấm Hoàn tất để đóng cửa sổ này.
ButtonNext=&Tiếp
ButtonBack=&Quay lại
ButtonInstall=&Cài đặt
ButtonCancel=Hủy
ButtonFinish=&Hoàn tất
SetupAppRunningError=AirMirror đang mở.%n%nHãy đóng AirMirror rồi bấm OK để tiếp tục, hoặc Cancel để thoát.
UninstallAppRunningError=AirMirror đang mở.%n%nHãy đóng AirMirror rồi bấm OK để tiếp tục, hoặc Cancel để thoát.

[Tasks]
Name: desktopicon; Description: "Tạo biểu tượng trên màn hình Desktop"

[InstallDelete]
; files of an older version must not mix with the new ones
Type: filesandordirs; Name: "{app}\core"

[Files]
Source: "stage\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\AirMirror"; Filename: "{app}\AirMirror.exe"
Name: "{autodesktop}\AirMirror"; Filename: "{app}\AirMirror.exe"; Tasks: desktopicon

[Run]
; lets the iPhone reach the receiver: private networks and local devices only
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""AirMirror"""; Flags: runhidden; StatusMsg: "Đang mở tường lửa cho mạng nhà..."
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""AirMirror"" dir=in action=allow program=""{app}\core\bin\uxplay.exe"" profile=private remoteip=localsubnet"; Flags: runhidden
Filename: "{app}\AirMirror.exe"; Description: "Mở AirMirror"; Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""AirMirror"""; Flags: runhidden; RunOnceId: "Firewall"
