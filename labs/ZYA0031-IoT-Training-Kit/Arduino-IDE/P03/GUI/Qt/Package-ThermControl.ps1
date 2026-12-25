param(
    [string]$QtDir = $(if ($env:QT_DIR) { $env:QT_DIR } else { "$HOME\Qt\6.8.3\msvc2022_64" }),
    [string]$Exe = (Join-Path $PSScriptRoot 'build-msvc\Release\ThermControl.exe'),
    [string]$Dist = (Join-Path $PSScriptRoot 'dist')
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Release EXE not found: $Exe" }
$deploy = Join-Path $QtDir 'bin\windeployqt.exe'
if (-not (Test-Path -LiteralPath $deploy -PathType Leaf)) { throw "windeployqt not found: $deploy" }
if (-not $env:VCToolsRedistDir) { throw 'VCToolsRedistDir missing (run via Build-ThermControl-MSVC.cmd).' }
$crt = Join-Path $env:VCToolsRedistDir 'x64\Microsoft.VC143.CRT'
$crtFiles = @(Get-ChildItem -LiteralPath $crt -Filter '*.dll' -File)
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$stage = Join-Path $Dist "ThermControl-win64-$stamp"
$zip = "$stage.zip"
New-Item -ItemType Directory -Path $stage -Force | Out-Null
$app = Join-Path $stage 'ThermControl.exe'
Copy-Item -LiteralPath $Exe -Destination $app
$oldPath = $env:PATH
try {
    $env:PATH = "$(Join-Path $QtDir 'bin');$oldPath"
    & $deploy --release --no-compiler-runtime --no-translations --dir $stage $app
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed: exit $LASTEXITCODE" }
} finally { $env:PATH = $oldPath }
$crtFiles | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $stage }
@'
[Paths]
Prefix=.
Plugins=.
'@ | Set-Content -LiteralPath (Join-Path $stage 'qt.conf') -Encoding ascii
@'
Qt is dynamically linked (LGPLv3). Application sources:
https://github.com/AIDevelopersMonster/Arduino-Nano/tree/main/labs/ZYA0031-IoT-Training-Kit/Arduino-IDE/P03/GUI/Qt
'@ | Set-Content -LiteralPath (Join-Path $stage 'THIRD-PARTY-NOTICES.txt') -Encoding utf8
$licenses = Join-Path $QtDir 'LICENSES'
if (Test-Path -LiteralPath $licenses -PathType Container) {
    Copy-Item -LiteralPath $licenses -Destination (Join-Path $stage 'Qt-LICENSES') -Recurse
}
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
$hash = Get-FileHash -LiteralPath $zip -Algorithm SHA256
"$($hash.Hash)  $([IO.Path]::GetFileName($zip))" | Set-Content -LiteralPath "$zip.sha256.txt" -Encoding ascii
Write-Host "PACKAGE PASS: $zip"
Write-Host "SHA256: $($hash.Hash)"
