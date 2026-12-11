# NANO-04.3H: pinned-source BUILD ONLY; never programs the MCU.
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [string]$Toolchain="$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin",
 [string]$Python="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe",
 [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-PCINT-Lab"
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$run=Join-Path $Root ("builds\"+$Revision.Substring(0,12)+"-"+(Get-Date -Format "yyyyMMdd-HHmmssfff"))
New-Item -ItemType Directory -Force $run | Out-Null
Set-Location $run
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-PCINT-Lab"
$Revision | Set-Content -Encoding ascii SOURCE_REVISION.txt
$ok=$false
Start-Transcript -Path build.log
try{
 foreach($f in @("monitor.c","verify_image.py")){
  Invoke-WebRequest -Uri "$base/firmware/$f" -OutFile $f
 }
 if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Set -Python to existing Python executable: $Python"}
 $gcc=Join-Path $Toolchain 'avr-gcc.exe'
 $objcopy=Join-Path $Toolchain 'avr-objcopy.exe'
 $objdump=Join-Path $Toolchain 'avr-objdump.exe'
 $nm=Join-Path $Toolchain 'avr-nm.exe'
 $size=Join-Path $Toolchain 'avr-size.exe'
 & $gcc --version
 & $gcc -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror -o monitor.elf monitor.c
 & $objcopy -O ihex -R .eeprom monitor.elf monitor.hex
 & $objdump -d -S monitor.elf | Set-Content -Encoding utf8 monitor.lst
 & $nm -n monitor.elf | Set-Content -Encoding utf8 monitor.nm
 & $size monitor.elf
 & $Python verify_image.py monitor.hex
 $symbols=Get-Content monitor.nm -Raw
 if($symbols -notmatch '(?m)^[0-9a-fA-F]+\s+T\s+__vector_5\s*$'){throw "PCINT2 handler not found"}
 if($symbols -match '(?m)^[0-9a-fA-F]+\s+T\s+__vector_(1|2)\s*$'){throw "Unexpected INT0/INT1 handler"}
 Get-FileHash monitor.c,monitor.elf,monitor.hex,monitor.lst,monitor.nm,verify_image.py -Algorithm SHA256 | Format-Table -AutoSize
 Get-FileHash monitor.c,monitor.elf,monitor.hex,monitor.lst,monitor.nm,verify_image.py -Algorithm SHA256 | Select-Object Algorithm,Hash,@{Name='File';Expression={Split-Path $_.Path -Leaf}} | ConvertTo-Json | Set-Content -Encoding utf8 SHA256.json
 $ok=$true
 Write-Host "BUILD PASS. No MCU writes. Review ELF/listing before upload."
}catch{
 Write-Host ("BUILD FAILED: "+$_.Exception.Message)
}finally{
 Stop-Transcript
}
$status=if($ok){"BUILD_PASS"}else{"BUILD_FAIL"}
$status | Set-Content -Encoding ascii BUILD_STATUS.txt
$zip=$run+".zip"
$names=@("SOURCE_REVISION.txt","monitor.c","verify_image.py","monitor.elf","monitor.hex","monitor.lst","monitor.nm","SHA256.json","build.log","BUILD_STATUS.txt")
$files=@($names | Where-Object {Test-Path -LiteralPath $_ -PathType Leaf} | ForEach-Object {(Resolve-Path -LiteralPath $_).Path})
Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
Write-Host "RESULT_ARCHIVE=$zip"
if(!$ok){exit 1}
