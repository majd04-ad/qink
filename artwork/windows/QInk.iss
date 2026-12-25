; SPDX-FileCopyrightText: 2026 Majd Abu Diab
; SPDX-License-Identifier: GPL-3.0-or-later
;
; The Windows installer, made with Inno Setup from the folder the Windows zip holds (ADR 0054).
; .github/workflows/release.yml runs it:
;
;   ISCC /DVersion=1.0.0 /DNumber=1.0.0 /DFolder=C:\path\to\dist\QInk /OC:\output artwork\windows\QInk.iss
;
; Version is what people see (0.5.0-beta.1), Number its numbers alone, Folder what is installed.

#ifndef Version
  #error Version is not given
#endif
#ifndef Number
  #error Number is not given
#endif
#ifndef Folder
  #error Folder is not given
#endif

[Setup]
; What Windows knows QInk by: never changed, or a newer QInk would be installed beside the older.
AppId={{F20BE866-AEAD-4F63-AF63-AC3CE9095643}
AppName=QInk
AppVersion={#Version}
AppVerName=QInk {#Version}
AppPublisher=Majd Abu Diab
AppPublisherURL=https://github.com/majd04-ad/qink
AppSupportURL=https://github.com/majd04-ad/qink/issues
AppUpdatesURL=https://github.com/majd04-ad/qink/releases
VersionInfoVersion={#Number}
OutputBaseFilename=QInk-{#Version}-setup
SetupIconFile=QInk.ico
UninstallDisplayIcon={app}\QInk.exe
UninstallDisplayName=QInk
WizardStyle=modern
; For the user alone unless they choose everybody: that needs no administrator.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
DefaultDirName={autopf}\QInk
DisableProgramGroupPage=yes
; What Qt 6.8 runs on.
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
Compression=lzma2/max
SolidCompression=yes
ChangesAssociations=yes
; Windows would close a running QInk without its asking about unsaved work: see QInkRuns below.
CloseApplications=no

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#Folder}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\QInk"; Filename: "{app}\QInk.exe"
Name: "{autodesktop}\QInk"; Filename: "{app}\QInk.exe"; Tasks: desktopicon

; HKA is the user's part of the registry, or everybody's, as installed. .qink and .moj files are QInk's
; own; for PDFs and Xournal++'s files it is only offered in Open With, and what opens them stays.
[Registry]
Root: HKA; Subkey: "Software\Classes\QInk.Document"; ValueType: string; ValueData: "QInk document"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\QInk.Document\DefaultIcon"; ValueType: string; ValueData: "{app}\QInk.exe,0"
Root: HKA; Subkey: "Software\Classes\QInk.Document\shell\open\command"; ValueType: string; ValueData: """{app}\QInk.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\QInk.Pdf"; ValueType: string; ValueData: "PDF document"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\QInk.Pdf\shell\open\command"; ValueType: string; ValueData: """{app}\QInk.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\QInk.Xournal"; ValueType: string; ValueData: "Xournal++ document"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\QInk.Xournal\shell\open\command"; ValueType: string; ValueData: """{app}\QInk.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\.qink"; ValueType: string; ValueData: "QInk.Document"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.qink\OpenWithProgids"; ValueType: string; ValueName: "QInk.Document"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.moj"; ValueType: string; ValueData: "QInk.Document"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.moj\OpenWithProgids"; ValueType: string; ValueName: "QInk.Document"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.pdf\OpenWithProgids"; ValueType: string; ValueName: "QInk.Pdf"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.xopp\OpenWithProgids"; ValueType: string; ValueName: "QInk.Xournal"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.xoj\OpenWithProgids"; ValueType: string; ValueName: "QInk.Xournal"; ValueData: ""; Flags: uninsdeletevalue

[Run]
Filename: "{app}\QInk.exe"; Description: "{cm:LaunchProgram,QInk}"; Flags: nowait postinstall skipifsilent

; Settings, copies of unsaved work and kept drawings lie in the user's own folders, and nothing here
; removes them: they are there again when QInk is.
[Code]
const
  CloseFirst = 'QInk is open. Save your work and close all its windows, then try again.';

// Whether the installed QInk runs: Windows lets nobody write to a program that does.
function QInkRuns: Boolean;
var
  Name: String;
  Stream: TFileStream;
begin
  Result := False;
  Name := ExpandConstant('{app}\QInk.exe');
  if not FileExists(Name) then
    Exit;
  try
    Stream := TFileStream.Create(Name, fmOpenReadWrite or fmShareExclusive);
    Stream.Free;
  except
    Result := True;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  while QInkRuns do
    if SuppressibleMsgBox(CloseFirst, mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY then
    begin
      Result := CloseFirst;
      Exit;
    end;
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  while QInkRuns do
    if SuppressibleMsgBox(CloseFirst, mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY then
    begin
      Result := False;
      Exit;
    end;
end;
