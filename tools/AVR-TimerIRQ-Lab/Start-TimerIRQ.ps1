#requires -Version 7.3
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [ValidatePattern('^COM[0-9]+$')][string]$Port,
 [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-TimerIRQ-Lab",
 [string]$Python,
 [string]$Toolchain,
 [switch]$Upload,
 [switch]$Run
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if(!$Python){
 $p=Get-Command py.exe -CommandType Application -ErrorAction SilentlyContinue
 if($p){$Python=& $p.Source -3 -I -c "import sys; print(sys.executable)"}
 else{
  $known="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe"
  if(Test-Path -LiteralPath $known -PathType Leaf){$Python=$known}
  else{$cmd=Get-Command python.exe -CommandType Application -ErrorAction Stop;$Python=$cmd.Source}
 }
}
if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Set -Python to an existing Python executable"}
& $Python -I -c "import sys; assert sys.version_info >= (3,9), 'Python 3.9+ required'; print(sys.version)"
if(!$Toolchain){
 $gcc=Get-Command avr-gcc.exe -CommandType Application -ErrorAction SilentlyContinue
 if($gcc){$Toolchain=Split-Path $gcc.Source -Parent}
 else{$Toolchain="$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin"}
}
foreach($n in @("avr-gcc.exe","avr-objcopy.exe","avr-objdump.exe","avr-nm.exe","avr-size.exe")){
 if(!(Test-Path -LiteralPath (Join-Path $Toolchain $n) -PathType Leaf)){throw "Missing $n; pass -Toolchain <bin>"}
}
$lab=Join-Path ([IO.Path]::GetFullPath($Root)) ("versions\"+$Revision.Substring(0,12))
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-TimerIRQ-Lab"
$files=@("README.md","firmware/monitor.c","firmware/verify_image.py","service/server.py","service/requirements.txt","web/index.html")
New-Item -ItemType Directory -Force $lab | Out-Null
foreach($f in $files){
 $dest=Join-Path $lab $f
 New-Item -ItemType Directory -Force (Split-Path $dest -Parent) | Out-Null
 $tmp=$dest+".download"
 Invoke-WebRequest -Uri "$base/$f" -OutFile $tmp
 if(Test-Path -LiteralPath $dest){
  if((Get-FileHash $dest).Hash -cne (Get-FileHash $tmp).Hash){Remove-Item $tmp;throw "Local file differs: $dest"}
  Remove-Item $tmp
 }else{Move-Item $tmp $dest}
}
$oldPath=$env:PYTHONPATH;$oldHome=$env:PYTHONHOME;$oldSite=$env:PYTHONNOUSERSITE
$env:PYTHONPATH=$null;$env:PYTHONHOME=$null;$env:PYTHONNOUSERSITE="1"
Push-Location $lab
Start-Transcript -Path ("lab-"+(Get-Date -Format "yyyyMMdd-HHmmssfff")+".log")
try{
 $Revision | Set-Content -Encoding ascii SOURCE_REVISION.txt
 & $Python -I -m py_compile service/server.py firmware/verify_image.py
 & $Python -I service/server.py --self-test
 $gcc=Join-Path $Toolchain 'avr-gcc.exe'
 $objcopy=Join-Path $Toolchain 'avr-objcopy.exe'
 $objdump=Join-Path $Toolchain 'avr-objdump.exe'
 $nm=Join-Path $Toolchain 'avr-nm.exe'
 $size=Join-Path $Toolchain 'avr-size.exe'
 & $gcc --version
 & $gcc -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror '-Wl,-Map=firmware/monitor.map' -o firmware/monitor.elf firmware/monitor.c
 & $objcopy -O ihex -R .eeprom firmware/monitor.elf firmware/monitor.hex
 & $objdump -d -S firmware/monitor.elf | Set-Content -Encoding utf8 firmware/monitor.lst
 & $nm -n firmware/monitor.elf | Set-Content -Encoding utf8 firmware/monitor.nm
 & $size firmware/monitor.elf
 & $Python -I firmware/verify_image.py firmware/monitor.hex
 $symbols=Get-Content firmware/monitor.nm -Raw
 $actual=@([regex]::Matches($symbols,'(?m)^[0-9a-fA-F]+\s+T\s+__vector_(\d+)\s*$') | ForEach-Object {[int]$_.Groups[1].Value} | Sort-Object)
 if(($actual -join ',') -cne "7,8,9,10,11,12,13,14,15,16,32,33,34,35,41,42,43,44"){throw "Wrong strong ISR vectors: $actual"}
 $hash=Get-FileHash firmware/monitor.hex -Algorithm SHA256
 $hash.Hash | Set-Content -Encoding ascii HEX_SHA256.txt
 Write-Host "BUILD PASS; HEX_SHA256=$($hash.Hash); strong ISR vectors 18/18"
 if(!$Upload -and !$Run){Write-Host "Build only. No MCU writes. $lab";return}
 foreach($p in @(8765,8766,8767)){if(Get-NetTCPConnection -LocalPort $p -State Listen -ErrorAction SilentlyContinue){throw "Close old lab service on $p first."}}
 $venv=Join-Path $lab ".venv"
 $hostPython=Join-Path $venv "Scripts\python.exe"
 if(!(Test-Path -LiteralPath $hostPython -PathType Leaf)){
  & $Python -I -m venv $venv
 }
 & $hostPython -I -m pip install --disable-pip-version-check -r service/requirements.txt
 & $hostPython -I -m pip check
 & $hostPython -I -c "import serial; from saleae import automation; print('HOST_IMPORT_PASS')"
 & $hostPython -I -m pip freeze | Set-Content -Encoding utf8 host-freeze.txt
 $ports=@(& $hostPython -I -c "from serial.tools import list_ports; print('\n'.join(p.device for p in list_ports.comports()))" | Where-Object {$_ -match '^COM[0-9]+
  $avrdude=(Get-Command avrdude.exe -CommandType Application -All | Select-Object -First 1).Source
  & $avrdude -c urclock -p m328pb -P $Port -b 115200 -n -A -v
  $hex=(Resolve-Path firmware/monitor.hex).Path
  & $Python -I firmware/verify_image.py $hex
  if((Get-FileHash $hex -Algorithm SHA256).Hash -cne $hash.Hash){throw "HEX changed"}
  & $avrdude -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U ("flash:w:{0}:i" -f $hex)
 }
 if($Run){ & $hostPython -I service/server.py --port $Port --open }
}finally{
 $env:PYTHONPATH=$oldPath;$env:PYTHONHOME=$oldHome;$env:PYTHONNOUSERSITE=$oldSite
 Stop-Transcript
 Pop-Location
}
})
 if(!$Port){if($ports.Count -ne 1){throw "Specify -Port COMn. Available: $($ports -join ', ')"};$Port=$ports[0]}
 if($Port -notin $ports){throw "Port $Port not enumerated; available: $($ports -join ', ')"}
 Write-Host "Selected port: $Port"
 if($Upload){
  $avrdude=(Get-Command avrdude.exe -CommandType Application -All | Select-Object -First 1).Source
  & $avrdude -c urclock -p m328pb -P $Port -b 115200 -n -A -v
  $hex=(Resolve-Path firmware/monitor.hex).Path
  & $Python -I firmware/verify_image.py $hex
  if((Get-FileHash $hex -Algorithm SHA256).Hash -cne $hash.Hash){throw "HEX changed"}
  & $avrdude -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U ("flash:w:{0}:i" -f $hex)
 }
 if($Run){ & $hostPython -I service/server.py --port $Port --open }
}finally{
 $env:PYTHONPATH=$oldPath;$env:PYTHONHOME=$oldHome;$env:PYTHONNOUSERSITE=$oldSite
 Stop-Transcript
 Pop-Location
}
