#requires -Version 7.3
param(
 [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-TimerIRQ-Lab",
 [ValidatePattern('^COM[0-9]+$')][string]$Port="COM4",
 [ValidateSet('legacy','full')][string]$Layout="legacy",
 [string]$InstalledRevision="75f90190ee3fbda68ddcd7314962f8ce62e6b3a2",
 [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$installed=Join-Path $Root ("versions\"+$InstalledRevision.Substring(0,12))
$python=Join-Path $installed ".venv\Scripts\python.exe"
$service=Join-Path $installed "service\server.py"
foreach($file in @($python,$service)){
 if(!(Test-Path -LiteralPath $file -PathType Leaf)){throw "Missing installed component: $file"}
}
$sourceRevision=(Get-Content -LiteralPath (Join-Path $installed "SOURCE_REVISION.txt") -Raw).Trim()
if($sourceRevision -cne $InstalledRevision){throw "Installed revision mismatch"}
foreach($p in @(8765,8766,8767)){
 if(Get-NetTCPConnection -LocalPort $p -State Listen -ErrorAction SilentlyContinue){throw "Stop old lab service on $p (Ctrl+C in its PowerShell)."}
}
$run=Join-Path $Root ("extensions\"+$Revision.Substring(0,12))
New-Item -ItemType Directory -Force $run | Out-Null
$script=Join-Path $run "run_h6_h7.py"
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-TimerIRQ-Lab"
Invoke-WebRequest "$base/host/run_h6_h7.py" -OutFile ($script+".download")
if(Test-Path -LiteralPath $script){
 if((Get-FileHash $script).Hash -cne (Get-FileHash ($script+".download")).Hash){throw "Local runner differs"}
 Remove-Item ($script+".download")
}else{Move-Item ($script+".download") $script}
# Confirm the installed service is byte-for-byte identical to the accepted source.
$reference=Join-Path $run "accepted-server.py"
Invoke-WebRequest "https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$InstalledRevision/tools/AVR-TimerIRQ-Lab/service/server.py" -OutFile $reference
if((Get-FileHash $service).Hash -cne (Get-FileHash $reference).Hash){throw "Installed service source mismatch"}
& $python -I -m py_compile $script
& $python -I $script --service $service --port $Port --layout $Layout --output (Join-Path $run "runs")
