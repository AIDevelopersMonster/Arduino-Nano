#requires -Version 7.3
# Clean workspace: build only. Optional fresh private Python venv; no device writes.
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [string]$Root="$env:USERPROFILE\Desktop\NANO-CLEAN-PCINT4",
 [string]$Python,
 [string]$Toolchain,
 [switch]$PrepareHost
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
function Find-Python {
 if($Python){
  if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Pass -Python <existing python.exe>"}
  return (Resolve-Path -LiteralPath $Python).Path
 }
 $launcher=Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue
 if($launcher){
  $p=& $launcher.Source -3 -I -c "import sys; print(sys.executable)"
  if($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $p -PathType Leaf)){return $p}
 }
 $cmd=Get-Command python.exe -CommandType Application -All -ErrorAction SilentlyContinue |
      Where-Object {$_.Source -notmatch '\\Microsoft\\WindowsApps\\'} | Select-Object -First 1
 if(!$cmd){throw "Python 3.9+ required. Install Python from python.org or pass -Python."}
 return $cmd.Source
}
$Python=Find-Python
if(!$Toolchain){
 $cmd=Get-Command avr-gcc.exe -CommandType Application -All -ErrorAction SilentlyContinue | Select-Object -First 1
 if($cmd){$Toolchain=Split-Path $cmd.Source -Parent}
 else{
  $known=Join-Path $env:USERPROFILE 'Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin'
  if(Test-Path (Join-Path $known 'avr-gcc.exe')){$Toolchain=$known}
  else{throw "AVR GNU Toolchain with ATmega328PB required (reference 4.0.0/GCC 15.1.0). Pass -Toolchain <bin> or add it to PATH."}
 }
}
$Toolchain=(Resolve-Path -LiteralPath $Toolchain).Path
foreach($name in @("avr-gcc.exe","avr-objcopy.exe","avr-objdump.exe","avr-nm.exe","avr-size.exe")){
 if(!(Test-Path -LiteralPath (Join-Path $Toolchain $name) -PathType Leaf)){throw "Missing tool: $name"}
}
$Root=[IO.Path]::GetFullPath($Root)
$run=Join-Path $Root ("builds\"+$Revision.Substring(0,12)+"-"+(Get-Date -Format "yyyyMMdd-HHmmssfff"))
New-Item -ItemType Directory -Path $run -Force | Out-Null
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-PCINT-Lab/v0.2"
$oldPath=$env:PYTHONPATH;$oldHome=$env:PYTHONHOME;$oldSite=$env:PYTHONNOUSERSITE
$env:PYTHONPATH=$null;$env:PYTHONHOME=$null;$env:PYTHONNOUSERSITE="1"
$ok=$false;$buildOK=$false;$hostStatus="NOT_REQUESTED"
Push-Location $run
Start-Transcript -Path build.log
try{
 $Revision | Set-Content -Encoding ascii SOURCE_REVISION.txt
 & $Python -I -c "import sys; assert sys.version_info >= (3,9), 'Python 3.9+ required'; print(sys.executable,sys.version)"
 Write-Host "Toolchain: $Toolchain"
 foreach($f in @("monitor.c","verify_image.py","requirements.txt","README.md")){
  Invoke-WebRequest -Uri "$base/$f" -OutFile $f
 }
 $gcc=Join-Path $Toolchain 'avr-gcc.exe'
 $objcopy=Join-Path $Toolchain 'avr-objcopy.exe'
 $objdump=Join-Path $Toolchain 'avr-objdump.exe'
 $nm=Join-Path $Toolchain 'avr-nm.exe'
 $size=Join-Path $Toolchain 'avr-size.exe'
 & $gcc --version
 & $gcc -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror -fstack-usage -Wl,-Map=monitor.map -o monitor.elf monitor.c
 & $objcopy -O ihex -R .eeprom monitor.elf monitor.hex
 & $objdump -d -S monitor.elf | Set-Content -Encoding utf8 monitor.lst
 & $nm -n monitor.elf | Set-Content -Encoding utf8 monitor.nm
 & $size monitor.elf
 & $Python -I verify_image.py monitor.hex
 $symbols=Get-Content monitor.nm -Raw
 $actual=@([regex]::Matches($symbols,'(?m)^[0-9a-fA-F]+\s+T\s+__vector_(\d+)\s*$') | ForEach-Object {[int]$_.Groups[1].Value} | Sort-Object)
 if(($actual -join ',') -cne "3,4,5,27"){throw "Wrong strong ISR vectors: $actual"}
 $buildFiles=@("monitor.c","verify_image.py","requirements.txt","README.md","monitor.elf","monitor.hex","monitor.lst","monitor.nm","monitor.map")
 Get-FileHash -LiteralPath $buildFiles -Algorithm SHA256 | Format-Table -AutoSize
 Get-FileHash -LiteralPath $buildFiles -Algorithm SHA256 | Select-Object Algorithm,Hash,@{Name='File';Expression={Split-Path $_.Path -Leaf}} | ConvertTo-Json | Set-Content -Encoding utf8 SHA256.json
 $buildOK=$true
 Write-Host "BUILD PASS. Strong ISR vector indices 3,4,5,27. No MCU writes."
 if($PrepareHost){
  $hostStatus="INCOMPLETE_OR_FAIL"
  # A brand-new environment under the unique build directory. No inherited .deps.
  $venv=Join-Path $run ".venv"
  & $Python -I -m venv $venv
  $hostPython=Join-Path $venv "Scripts\python.exe"
  & $hostPython -I -m pip install --disable-pip-version-check -r requirements.txt
  & $hostPython -I -m pip check
  & $hostPython -I -c "import serial; from saleae import automation; from importlib.metadata import version; print('pyserial',serial.__version__); print('logic2-automation',version('logic2-automation'))"
  & $hostPython -I -m pip freeze | Set-Content -Encoding utf8 host-freeze.txt
  $hostPython | Set-Content -Encoding utf8 HOST_PYTHON.txt
  $hostStatus="IMPORT_PASS"
  Write-Host "HOST_IMPORT_PASS. Fresh venv; no COM opened, no Logic 2 capture."
  Write-Host "HOST_PYTHON=$hostPython"
 }
 $ok=$true
}catch{
 Write-Host ("STOPPED: "+$_.Exception.Message)
}finally{
 $env:PYTHONPATH=$oldPath;$env:PYTHONHOME=$oldHome;$env:PYTHONNOUSERSITE=$oldSite
 Stop-Transcript
 Pop-Location
}
$status=if($buildOK){"BUILD_PASS"}else{"BUILD_FAIL"}
$status | Set-Content -Encoding ascii (Join-Path $run "BUILD_STATUS.txt")
@{build=$status;host=$hostStatus;success=$ok;revision=$Revision;python=$Python;toolchain=$Toolchain} | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $run "STATUS.json")
$zip=$run+".zip"
# Evidence only; never archive the venv or unrelated old lab files.
$files=@(Get-ChildItem -LiteralPath $run -File | Select-Object -ExpandProperty FullName)
Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
Write-Host "RESULT_ARCHIVE=$zip"
if(!$ok){exit 1}
