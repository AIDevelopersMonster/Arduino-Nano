#Requires -Version 5.1
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
$out = Join-Path ([IO.Path]::GetTempPath()) ('therm-host-' + [guid]::NewGuid().ToString('N'))
try {
    New-Item -ItemType Directory $out | Out-Null
    $src = @(Get-ChildItem .\tests\stubs -Recurse -Filter '*.java' | ForEach-Object FullName)
    $src += @(Get-ChildItem .\ThermControl -Filter '*.java' | ForEach-Object FullName)
    $src += (Resolve-Path .\tests\TestTherm.java).Path
    & javac -encoding UTF-8 -d $out @src
    if ($LASTEXITCODE -ne 0) { throw 'Java compile failed' }
    & java '-Djava.awt.headless=true' -cp $out TestTherm
    if ($LASTEXITCODE -ne 0) { throw 'Host regression failed' }
} finally { Pop-Location; Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue }
