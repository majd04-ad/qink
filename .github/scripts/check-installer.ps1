# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Installs QInk with the Windows installer given, installs it again over itself, and uninstalls it, for the
# user alone and then for everybody, and throws where one of them did not do what it should. For the
# runners of GitHub Actions: it writes to the user's settings, and wants an administrator.
param([Parameter(Mandatory)][string]$Setup)
$ErrorActionPreference = "Stop"
$env:QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES = "1" # --version prints, rather than show a message box

function Test-That($what, $holds) {
    if (-not $holds) { throw "not so: $what" }
    "ok: $what"
}

function Invoke-Program($program, $arguments) {
    (Start-Process $program -ArgumentList $arguments -Wait -PassThru).ExitCode
}

# The unnamed value of a key, or nothing.
function Get-Default($key) {
    if (Test-Path -LiteralPath $key) { (Get-Item -LiteralPath $key).GetValue("") }
}

# What the uninstaller must leave: the settings, and a copy of unsaved work.
$kept = @("$env:LOCALAPPDATA\QInk\QInk.conf", "$env:APPDATA\QInk\recovery\kept.qink")
foreach ($file in $kept) {
    New-Item -ItemType Directory -Force (Split-Path $file) | Out-Null
    Set-Content $file "kept"
}

$ways = @(
    @{ Way = "/CURRENTUSER"; App = "$env:LOCALAPPDATA\Programs\QInk"; Classes = "HKCU:\Software\Classes"; Menu = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\QInk.lnk" },
    @{ Way = "/ALLUSERS"; App = "$env:ProgramFiles\QInk"; Classes = "HKLM:\Software\Classes"; Menu = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\QInk.lnk" }
)
foreach ($way in $ways) {
    "== $($way.Way)"
    $exe = "$($way.App)\QInk.exe"
    $quiet = @("/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART")
    $install = $quiet + $way.Way

    Test-That "it installs" ((Invoke-Program $Setup $install) -eq 0)
    Test-That "QInk is where it should be" (Test-Path $exe)
    Test-That "QInk starts" ((Invoke-Program $exe "--version") -eq 0)
    Test-That "it is in the Start menu" (Test-Path $way.Menu)
    Test-That ".qink files are QInk's" ((Get-Default "$($way.Classes)\.qink") -eq "QInk.Document")
    Test-That "they open in it" ((Get-Default "$($way.Classes)\QInk.Document\shell\open\command") -eq "`"$exe`" `"%1`"")
    foreach ($type in @(".pdf", ".xopp")) {
        Test-That "$type files offer it in Open With" ((Get-Item -LiteralPath "$($way.Classes)\$type\OpenWithProgids").GetValueNames() -match "^QInk\.")
    }

    # As if QInk ran: its program cannot be written to.
    $uninstaller = "$($way.App)\unins000.exe"
    $running = [IO.File]::Open($exe, "Open", "Read", "Read")
    try {
        Test-That "it does not install over a running QInk" ((Invoke-Program $Setup $install) -ne 0)
        Invoke-Program $uninstaller $quiet | Out-Null
        Test-That "nor uninstall one" (Test-Path $exe)
    } finally {
        $running.Close()
    }

    Test-That "it installs over an older one" ((Invoke-Program $Setup $install) -eq 0)
    Test-That "which is not installed twice" (-not (Test-Path "$($way.App)\unins001.exe"))

    $before = $kept | ForEach-Object { (Get-FileHash $_).Hash } # QInk has started, and may have written its settings
    Test-That "it uninstalls" ((Invoke-Program $uninstaller $quiet) -eq 0)
    # The uninstaller deletes itself last, from a copy of it.
    for ($i = 0; $i -lt 40 -and (Test-Path $way.App); ++$i) { Start-Sleep -Milliseconds 500 }
    Test-That "its folder is gone" (-not (Test-Path $way.App))
    Test-That "it is gone from the Start menu" (-not (Test-Path $way.Menu))
    Test-That ".qink files are nobody's again" (-not (Get-Default "$($way.Classes)\.qink"))
    Test-That "its kinds of file are gone" (-not (Test-Path "$($way.Classes)\QInk.*"))
    Test-That "nothing offers it for PDFs" (-not ((Get-Item -LiteralPath "$($way.Classes)\.pdf\OpenWithProgids" -ErrorAction SilentlyContinue).Property -match "^QInk\."))
    $after = $kept | ForEach-Object { (Get-FileHash $_).Hash } # throws for one that is gone
    Test-That "the user's files are as they were" ("$after" -eq "$before")
}
