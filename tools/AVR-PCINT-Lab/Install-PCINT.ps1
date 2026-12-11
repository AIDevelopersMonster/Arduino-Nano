# H0.1: upload ONLY the accepted H0 HEX, then UART wiring preflight.
param(
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
 [Parameter(Mandatory=$true)][string]$Archive,
 [ValidatePattern('^COM[0-9]+$')][string]$Port="COM4",
 [string]$Python="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe",
 [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-PCINT-Lab",
 [switch]$Upload
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if(!$Upload){throw "Explicit -Upload required. This replaces the application, not Urboot/fuses."}
$archivePath=(Resolve-Path -LiteralPath $Archive).Path
$zipHash="B3F5C49BD32F7199AE407CB2C63BC8FA2CFAEA29CB11352078EE24C342ABB398"
$hexHash="D116A1D2D55C63675CA48D85C6D2522DA4D2005008F6FFFCFF35E85BC704767C"
$sourceRev="a7e943624c47c69b6f4b8a85017c1646d1bc923c"
if((Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash -cne $zipHash){throw "Not the accepted H0 ZIP"}
if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Set -Python to existing Python executable"}
foreach($p in @(8765,8766)){if(Get-NetTCPConnection -LocalPort $p -State Listen -ErrorAction SilentlyContinue){throw "Close old lab service on $p first"}}
$avrdude=(Get-Command avrdude.exe -CommandType Application -All | Select-Object -First 1).Source
& $Python -c "import serial; print('pyserial',serial.__version__)"
$run=Join-Path $Root ("install\"+(Get-Date -Format "yyyyMMdd-HHmmssfff"))
New-Item -ItemType Directory -Force $run | Out-Null
Set-Location $run
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-PCINT-Lab"
$ok=$false
$stage="PREPARE"
Start-Transcript -Path install.log
try{
 Expand-Archive -LiteralPath $archivePath -DestinationPath accepted-build
 if((Get-Content .\accepted-build\SOURCE_REVISION.txt -Raw).Trim() -cne $sourceRev){throw "Wrong build source revision"}
 if((Get-Content .\accepted-build\BUILD_STATUS.txt -Raw).Trim() -cne "BUILD_PASS"){throw "Build status not PASS"}
 $hex=(Resolve-Path .\accepted-build\monitor.hex).Path
 if((Get-FileHash -LiteralPath $hex -Algorithm SHA256).Hash -cne $hexHash){throw "Wrong HEX"}
 Invoke-WebRequest -Uri "$base/host/preflight.py" -OutFile preflight.py
 & $Python -m py_compile preflight.py
 & $Python .\accepted-build\verify_image.py $hex
 $stage="SIGNATURE"
 & $avrdude -c urclock -p m328pb -P $Port -b 115200 -n -A -v
 $stage="FLASH"
 $stream=[System.IO.File]::OpenRead($hex)
 try{
  if((Get-FileHash -InputStream $stream -Algorithm SHA256).Hash -cne $hexHash){throw "HEX changed"}
  & $avrdude -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U ("flash:w:{0}:i" -f $hex)
 }finally{$stream.Dispose()}
 $stage="UART_PREFLIGHT"
 & $Python .\preflight.py --port $Port --report preflight.json
 $stage="COMPLETE"
 $ok=$true
}catch{
 Write-Host ("FAILED at "+$stage+": "+$_.Exception.Message)
 Write-Host "Do not repeat automatically. If state is unknown, RESET or power off."
}finally{
 Stop-Transcript
}
@{status=$(if($ok){"PASS"}else{"INCOMPLETE_OR_FAIL"});stage=$stage;source_revision=$sourceRev;installer_revision=$Revision;archive_sha256=$zipHash;hex_sha256=$hexHash} | ConvertTo-Json | Set-Content -Encoding utf8 install-status.json
$zip=$run+".zip"
$names=@("install.log","install-status.json","preflight.py","preflight.json")
$files=@($names | Where-Object {Test-Path -LiteralPath $_ -PathType Leaf} | ForEach-Object {(Resolve-Path -LiteralPath $_).Path})
Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
Write-Host "RESULT_ARCHIVE=$zip"
if(!$ok){exit 1}
