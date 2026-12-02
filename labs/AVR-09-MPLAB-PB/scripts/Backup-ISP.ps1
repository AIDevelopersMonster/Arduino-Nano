# Read-only ISP backup. New helper; run using PowerShell 7.
# Disconnect USB-UART power before connecting USBasp. No writes or chip erase.
param([string]$Destination = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) ('ISP-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))))
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $Destination) { throw 'Destination already exists; choose a fresh directory.' }
$null = New-Item -ItemType Directory -Path $Destination
$Destination = (Resolve-Path -LiteralPath $Destination).Path
Push-Location $Destination
try {
    & avrdude -c usbasp-clone -p m328pb -n -A `
        -U flash:r:flash.bin:r -U eeprom:r:eeprom.bin:r `
        -U lfuse:r:lfuse.bin:r -U hfuse:r:hfuse.bin:r `
        -U efuse:r:efuse.bin:r -U lock:r:lock.bin:r
    if ($LASTEXITCODE -ne 0) { throw 'ISP read failed.' }
    $sizes = @{ 'flash.bin'=32768; 'eeprom.bin'=1024; 'lfuse.bin'=1; 'hfuse.bin'=1; 'efuse.bin'=1; 'lock.bin'=1 }
    foreach ($name in $sizes.Keys) {
        if ((Get-Item -LiteralPath $name).Length -ne $sizes[$name]) { throw "Unexpected size: $name" }
    }
    Get-ChildItem *.bin | Sort-Object Name | ForEach-Object {
        '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash, $_.Name
    } | Set-Content SHA256SUMS.txt -Encoding ascii
    Get-Content SHA256SUMS.txt
    foreach ($name in 'lfuse','hfuse','efuse','lock') {
        '{0,-8} = 0x{1:X2}' -f $name, [IO.File]::ReadAllBytes((Join-Path $Destination "$name.bin"))[0]
    }
    "ISP BACKUP: PASS ($Destination)"
} finally { Pop-Location }
