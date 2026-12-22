param(
    [string]$QtDir = "$HOME\Qt\6.8.3\msvc2022_64",
    [string]$Exe = (Join-Path $PSScriptRoot 'build-msvc\Release\BlinkControl.exe'),
    [string]$Dist = (Join-Path $PSScriptRoot 'dist')
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Release EXE not found: $Exe" }
$deploy = Join-Path $QtDir 'bin\windeployqt.exe'
if (-not (Test-Path -LiteralPath $deploy -PathType Leaf)) { throw "windeployqt not found: $deploy" }
if (-not $env:VCToolsRedistDir) { throw 'Open Visual Studio Developer PowerShell x64 first (VCToolsRedistDir missing).' }
$crt = Join-Path $env:VCToolsRedistDir 'x64\Microsoft.VC143.CRT'
if (-not (Test-Path -LiteralPath $crt -PathType Container)) { throw "MSVC x64 redistributable directory not found: $crt" }
$crtFiles = @(Get-ChildItem -LiteralPath $crt -Filter '*.dll' -File)
if (-not $crtFiles.Count) { throw "No redistributable DLLs at $crt" }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$stage = Join-Path $Dist "BlinkControl-win64-$stamp"
$zip = "$stage.zip"
if ((Test-Path -LiteralPath $stage) -or (Test-Path -LiteralPath $zip)) { throw "Output already exists: $stage" }
New-Item -ItemType Directory -Path $stage -Force | Out-Null
$app = Join-Path $stage 'BlinkControl.exe'
Copy-Item -LiteralPath $Exe -Destination $app
$oldPath = $env:PATH
try {
    $env:PATH = "$(Join-Path $QtDir 'bin');$oldPath"
    & $deploy --release --no-compiler-runtime --no-translations --dir $stage $app
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed: exit $LASTEXITCODE" }
} finally { $env:PATH = $oldPath }
# App-local Microsoft CRT: copy only from the official redistributable directory.
$crtFiles | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $stage }
@'
[Paths]
Prefix=.
Plugins=.
'@ | Set-Content -LiteralPath (Join-Path $stage 'qt.conf') -Encoding ascii
$required = @('BlinkControl.exe','Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll','Qt6SerialPort.dll','platforms\qwindows.dll','msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll')
foreach ($rel in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $stage $rel) -PathType Leaf)) { throw "Missing deployment dependency: $rel" }
}
@'
KONTAKTS | NANO-P00.4 Blink Control
Windows 10/11 x64. Extract the entire folder, then double-click BlinkControl.exe.
No Qt SDK, Visual Studio or Python installation is needed for this package.
The CH340 USB-UART driver must already be working on the target PC.
The Nano needs the existing Blink Control firmware; no automatic flashing.
Select the actual COM port, Connect, Start blink, Stop blink.
Stop blink before disconnecting if you want the LED off.
Keep all included DLL and plugin files together.
This is a local test package. Verify on a clean Windows x64 PC.
'@ | Set-Content -LiteralPath (Join-Path $stage 'README.txt') -Encoding utf8
@'
Qt is dynamically linked. Qt 6.8.3 for MSVC 2022 x64 was used in the tested setup.
Qt licensing and third-party notices: https://doc.qt.io/qt-6.8/licensing.html
Qt open-source obligations: https://www.qt.io/development/open-source-lgpl-obligations
Corresponding Qt 6.8.3 source archive directory: https://download.qt.io/archive/qt/6.8/6.8.3/single/
MSVC runtime DLLs are taken from the Visual Studio redistributable directory.
Application sources: https://github.com/AIDevelopersMonster/Arduino-Nano/tree/main/labs/ZYA0031-IoT-Training-Kit/Arduino-IDE/P00/Blink-Control/Qt
Before publishing a binary archive to third parties, review the applicable redistribution licenses, provide their required notices/license texts and source access. This local deployment script does not certify redistribution compliance.
'@ | Set-Content -LiteralPath (Join-Path $stage 'THIRD-PARTY-NOTICES.txt') -Encoding utf8
# Preserve any license material shipped with this Qt installation.
$licenses = Join-Path $QtDir 'LICENSES'
if (Test-Path -LiteralPath $licenses -PathType Container) {
    Copy-Item -LiteralPath $licenses -Destination (Join-Path $stage 'Qt-LICENSES') -Recurse
}
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
$hash = Get-FileHash -LiteralPath $zip -Algorithm SHA256
"$($hash.Hash)  $([IO.Path]::GetFileName($zip))" | Set-Content -LiteralPath "$zip.sha256.txt" -Encoding ascii
Write-Host "PACKAGE FILES CHECK PASS"
Write-Host "EXE: $app"
Write-Host "ZIP: $zip"
Write-Host "SHA256: $($hash.Hash)"
Write-Host "Clean-PC launch and serial test still required."
