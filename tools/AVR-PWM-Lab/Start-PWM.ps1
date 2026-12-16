#requires -Version 7.3
[CmdletBinding()]
param(
 [ValidateSet('Probe','Build','Upload','Web','Batch')][string]$Action='Build',
 [ValidatePattern('^COM[0-9]+$')][string]$Port='COM4',
 [string]$Python,
 [string]$Toolchain,
 [ValidateRange(2000000,100000000)][int]$SampleRate=2000000,
 [ValidateSet('H1','H2','H3','H4','H5A','H5B','H6','H7','H8','H9','H10')][string[]]$Cases=@('H1','H2','H3','H4','H5A','H5B','H6','H7','H8','H9','H10')
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if(!$Python){
 $local=Join-Path $PSScriptRoot '.venv\Scripts\python.exe'
 $known=Join-Path $env:USERPROFILE 'Tools\Saleae-Automation\.venv\Scripts\python.exe'
 if(Test-Path -LiteralPath $local -PathType Leaf){$Python=$local}
 elseif(Test-Path -LiteralPath $known -PathType Leaf){$Python=$known}
 else{$Python=(Get-Command python.exe -CommandType Application -ErrorAction Stop).Source}
}
if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw 'Specify -Python path to existing python.exe'}
& $Python -I -c "import sys; assert sys.version_info >= (3,9); print(sys.version)"
Push-Location $PSScriptRoot
try{
 if($Action -eq 'Build'){
  if(!$Toolchain){
   $cmd=Get-Command avr-gcc.exe -CommandType Application -ErrorAction SilentlyContinue
   if($cmd){$Toolchain=Split-Path $cmd.Source -Parent}
   else{$Toolchain=Join-Path $env:USERPROFILE 'Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin'}
  }
  foreach($n in @('avr-gcc.exe','avr-objcopy.exe','avr-objdump.exe','avr-nm.exe','avr-size.exe')){
   if(!(Test-Path -LiteralPath (Join-Path $Toolchain $n) -PathType Leaf)){throw "Missing $n : set -Toolchain"}
  }
  $stamp=Get-Date -Format 'yyyyMMdd-HHmmssfff'
  $log="BUILD-$stamp.log"
  Start-Transcript -Path $log
  $status='INCOMPLETE_OR_FAIL'
  try{
   foreach($n in @('monitor.elf','monitor.hex','monitor.lst','monitor.nm','monitor.map','gcc-version.txt','build-info.json')){
    $p=Join-Path firmware $n
    if(Test-Path -LiteralPath $p){Remove-Item -LiteralPath $p}
   }
   if(Test-Path FLASH_VERIFIED_SHA256.txt){Remove-Item -LiteralPath FLASH_VERIFIED_SHA256.txt}
   & $Python -I -m unittest discover -s tests -v
   if($LASTEXITCODE -ne 0){throw 'Self test failed'}
   $gcc=Join-Path $Toolchain 'avr-gcc.exe'
   & $gcc --version | Set-Content -Encoding utf8 firmware/gcc-version.txt
   & $gcc -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror '-Wl,-Map=firmware/monitor.map' -o firmware/monitor.elf firmware/monitor.c
   & (Join-Path $Toolchain 'avr-objcopy.exe') -O ihex -R .eeprom firmware/monitor.elf firmware/monitor.hex
   & (Join-Path $Toolchain 'avr-objdump.exe') -d -S firmware/monitor.elf | Set-Content -Encoding utf8 firmware/monitor.lst
   & (Join-Path $Toolchain 'avr-nm.exe') -n firmware/monitor.elf | Set-Content -Encoding utf8 firmware/monitor.nm
   & (Join-Path $Toolchain 'avr-size.exe') firmware/monitor.elf
   & $Python -I firmware/verify_image.py firmware/monitor.hex
   $symbols=Get-Content firmware/monitor.nm -Raw
   if($symbols -match '(?m)^[0-9A-Fa-f]+\s+T\s+__vector_\d+\s*$'){throw 'Unexpected strong ISR'}
   & $Python -I firmware/build_manifest.py
   $status='BUILD_PASS'
   Write-Host 'BUILD PASS. No MCU programming.'
  }finally{
   Stop-Transcript
   $receipt="BUILD-$stamp.json"
   [ordered]@{status=$status;version='0.2.0-PWM';upload=$false} | ConvertTo-Json | Set-Content -Encoding utf8 $receipt
   $zip="BUILD-$stamp.zip"
   $items=@($log,$receipt,'firmware','service','web','tests','Start-PWM.ps1','README.md','SOURCE_FILES.txt')
   foreach($extra in @('Install-PWM.ps1','SOURCE_REVISION.txt','SOURCE_SHA256.txt','host-freeze.txt')){
    if(Test-Path -LiteralPath $extra){$items+=$extra}
   }
   Compress-Archive -LiteralPath $items -DestinationPath $zip
   Write-Host "BUILD_ARCHIVE=$((Resolve-Path $zip).Path)"
  }
  return
 }
 # Do not let two labs own the same UART or analyzer.
 foreach($p in @(8765,8766,8767,8768,8769,8770)){
  if(Get-NetTCPConnection -LocalPort $p -State Listen -ErrorAction SilentlyContinue){throw "Close old lab service on $p first."}
 }
 & $Python -I -c "import serial; from serial.tools import list_ports; print([(p.device,p.description) for p in list_ports.comports()])"
 $ports=@(& $Python -I -c "from serial.tools import list_ports; print('\n'.join(p.device for p in list_ports.comports()))")
 if($Port -notin $ports){throw "Port $Port not enumerated: $($ports -join ', ')"}
 if($Action -eq 'Probe'){
  & $Python -I service/server.py --port $Port --probe
  return
 }
 & $Python -I firmware/build_manifest.py --verify
 & $Python -I firmware/verify_image.py firmware/monitor.hex
 if($Action -eq 'Upload'){
  $avrdude=(Get-Command avrdude.exe -CommandType Application -ErrorAction Stop).Source
  & $avrdude -c urclock -p m328pb -P $Port -b 115200 -n -A -v
  $hex=(Resolve-Path firmware/monitor.hex).Path
  $hash=(Get-FileHash -LiteralPath $hex -Algorithm SHA256).Hash
  if(Test-Path FLASH_VERIFIED_SHA256.txt){Remove-Item -LiteralPath FLASH_VERIFIED_SHA256.txt}
  & $avrdude -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U ("flash:w:{0}:i" -f $hex)
  if((Get-FileHash -LiteralPath $hex -Algorithm SHA256).Hash -cne $hash){throw 'HEX changed'}
  $hash | Set-Content -Encoding ascii FLASH_VERIFIED_SHA256.txt
  Write-Host "APPLICATION FLASH VERIFIED: $hash"
  return
 }
 & $Python -I -c "import serial; from saleae import automation; print('HOST_IMPORT_PASS')"
 if($Action -eq 'Web'){& $Python -I service/server.py --port $Port --rate $SampleRate --open}
 elseif($Action -eq 'Batch'){
  & $Python -I service/server.py --port $Port --rate $SampleRate --batch --cases @Cases
 }
}finally{Pop-Location}
