param(
 [string]$Python="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe",
 [string]$Output="$env:USERPROFILE\Desktop\NANO\AVR-Interrupt-Lab\P9-P14-runs",
 [switch]$SelfTest
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Python not found: $Python"}
$rev="22f3e11b4fa4b6760015340940e1125f9bae12d9"
$dir=Join-Path $env:USERPROFILE "Desktop\NANO\AVR-Interrupt-Lab\P9-P14\$($rev.Substring(0,12))"
New-Item -ItemType Directory -Force $dir | Out-Null
$script=Join-Path $dir "run_p9_p14.py"
$url="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$rev/labs/NANO-04-Interrupts/02-INT0-INT1/run_p9_p14.py"
Invoke-WebRequest -Uri $url -OutFile "$script.download"
if(Test-Path $script){
 if((Get-FileHash $script).Hash -ne (Get-FileHash "$script.download").Hash){Remove-Item "$script.download";throw "Local script differs"}
 Remove-Item "$script.download"
}else{Move-Item "$script.download" $script}
Get-FileHash $script -Algorithm SHA256
if($SelfTest){& $Python $script --self-test;exit $LASTEXITCODE}
& $Python $script --run --output $Output
exit $LASTEXITCODE
