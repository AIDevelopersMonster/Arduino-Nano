# Host-only convenience entry point for the accepted CTC baseline.
param(
    [ValidatePattern('^COM[0-9]+$')][string]$Port="COM4",
    [string]$SaleaePython="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe",
    [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-Peripheral-Lab\logic2",
    [switch]$InstallMissingPyserial
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$rev="5237c9c01949dff75c4fa81263f01f03e0678f45"
$url="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$rev/tools/AVR-Peripheral-Lab/Start-Logic2-Lab.ps1"
$temp=Join-Path $env:TEMP ("AVRPL-verified-"+[guid]::NewGuid().ToString("N")+".ps1")
try{
    Invoke-WebRequest -Uri $url -OutFile $temp
    $argsForLauncher=@("-NoProfile","-ExecutionPolicy","Bypass","-File",$temp,"-Revision",$rev,"-Port",$Port,"-SaleaePython",$SaleaePython,"-Root",$Root)
    if($InstallMissingPyserial){$argsForLauncher+="-InstallMissingPyserial"}
    & pwsh @argsForLauncher
}finally{
    if(Test-Path -LiteralPath $temp){Remove-Item -LiteralPath $temp}
}
