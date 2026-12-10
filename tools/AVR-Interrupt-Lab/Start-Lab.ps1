# Download a pinned revision, build, optionally upload application, then run GUI.
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [ValidatePattern('^COM[0-9]+$')][string]$Port="COM4",
 [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-Interrupt-Lab",
 [string]$Python="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe",
 [string]$Toolchain="$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin",
 [switch]$Upload,
 [switch]$Run,
 [switch]$InstallMissingPyserial
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Set -Python to an existing Python executable: $Python"}
$lab=Join-Path $Root ("versions\"+$Revision.Substring(0,12))
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-Interrupt-Lab"
$files=@("README.md","firmware/monitor.c","firmware/Build.ps1","firmware/verify_image.py","service/server.py","web/index.html")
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
Set-Location $lab
$Revision | Set-Content -Encoding ascii SOURCE_REVISION.txt
$oldPythonPath=$env:PYTHONPATH
Start-Transcript -Path (Join-Path $lab ("lab-"+(Get-Date -Format "yyyyMMdd-HHmmss")+".log"))
try{
 & $Python -m py_compile service/server.py firmware/verify_image.py
 & pwsh -NoProfile -ExecutionPolicy Bypass -File .\firmware\Build.ps1 -Toolchain $Toolchain -Python $Python
 & $Python .\firmware\verify_image.py .\firmware\monitor.hex
 if(!$Upload -and !$Run){Write-Host "BUILD ONLY. No MCU writes.";return}
 foreach($p in @(8765,8766)){if(Get-NetTCPConnection -LocalPort $p -State Listen -ErrorAction SilentlyContinue){throw "Close existing lab service on $p first."}}
 $deps=Join-Path $lab ".deps"
 if(Test-Path $deps){$env:PYTHONPATH=$deps}
 $state=& $Python -c "import importlib.util; print('present' if importlib.util.find_spec('serial') else 'missing')"
 if($state -eq "missing"){
  if(!$InstallMissingPyserial){throw "pyserial missing; pass -InstallMissingPyserial for isolated installation."}
  & $Python -m pip install --disable-pip-version-check --no-deps --target $deps pyserial==3.5
  $env:PYTHONPATH=$deps
 }
 & $Python -c "import serial; from serial.tools import list_ports; print([p.device for p in list_ports.comports()])"
 if($Upload){
  $avrdude=(Get-Command avrdude.exe -CommandType Application -All | Select-Object -First 1).Source
  & $avrdude -c urclock -p m328pb -P $Port -b 115200 -n -A -v
  $hex=(Resolve-Path .\firmware\monitor.hex).Path
  & $Python .\firmware\verify_image.py $hex
  $expected=(Get-FileHash $hex -Algorithm SHA256).Hash
  $stream=[System.IO.File]::OpenRead($hex)
  try{
   if((Get-FileHash -InputStream $stream -Algorithm SHA256).Hash -cne $expected){throw "HEX changed"}
   & $avrdude -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U ("flash:w:{0}:i" -f $hex)
  }finally{$stream.Dispose()}
 }
 if($Run){
  & $Python -c "from saleae import automation; print('Logic 2 API import OK')"
  & $Python service/server.py --port $Port --open
 }
}finally{$env:PYTHONPATH=$oldPythonPath;Stop-Transcript}
