#Requires -Version 5.1
param([Parameter(Mandatory=$true)][string]$Port,[string]$Hex="",[string]$Avrdude="avrdude")
$ErrorActionPreference='Stop'
if(!$Hex){$Hex=Join-Path $PSScriptRoot 'build/NANO-P03-AS.hex'}
$Hex=(Resolve-Path -LiteralPath $Hex).Path
& (Join-Path $PSScriptRoot 'tools/Check-Hex.ps1') -Hex $Hex
# Explicit invocation only. Urboot application upload, no chip erase/fuse/EEPROM writes.
& $Avrdude '-c' 'urclock' '-p' 'm328pb' '-P' $Port '-b' '115200' '-D' '-xnometadata' '-U' "flash:w:${Hex}:i"
if($LASTEXITCODE -ne 0){throw 'Urboot upload/verify failed'}
Write-Host 'FLASH/VERIFY PASS (avrdude exit 0)'
