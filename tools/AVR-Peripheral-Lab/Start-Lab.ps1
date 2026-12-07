# Bootstrap, compile, verify, optionally upload, open GUI.
param(
    [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
    [ValidatePattern('^COM[0-9]+$')][string]$Port,
    [switch]$Upload,
    [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-Peripheral-Lab"
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$lab=Join-Path $Root ("versions\"+$Revision.Substring(0,12))
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-Peripheral-Lab"
$files=@(
    "README.md",".gitignore","devices/ATmega328PB.json",
    "firmware/monitor.c","firmware/Build.ps1","firmware/verify_image.py","firmware/verify_registers.py",
    "service/core.py","service/server.py","service/requirements.txt",
    "web/index.html","tests/test_core.py","tests/test_image.py",
    "docs/ARCHITECTURE.md","docs/PROTOCOL.md","docs/CODEX-HANDOFF.md","docs/PREFLIGHT-0.1.1.md"
)
New-Item -ItemType Directory -Force $lab | Out-Null
Write-Host "=== SOURCE $Revision ===" -ForegroundColor Cyan
foreach($f in $files){
    $dest=Join-Path $lab $f
    New-Item -ItemType Directory -Force (Split-Path $dest -Parent) | Out-Null
    $tmp=$dest+".download"
    Invoke-WebRequest -Uri "$base/$f" -OutFile $tmp
    if(Test-Path -LiteralPath $dest){
        if((Get-FileHash -LiteralPath $dest).Hash -cne (Get-FileHash -LiteralPath $tmp).Hash){
            Remove-Item -LiteralPath $tmp
            throw "Local source differs; use a fresh Root: $dest"
        }
        Remove-Item -LiteralPath $tmp
    }else{Move-Item -LiteralPath $tmp -Destination $dest}
}
Set-Location $lab
$Revision | Set-Content -Encoding ascii .\SOURCE_REVISION.txt
Start-Transcript -Path (Join-Path $lab ("preflight-"+(Get-Date -Format "yyyyMMdd-HHmmss")+".log"))
try{
    # Resolve one real executable, not the Windows Store alias or an array.
    $pythonCmd=Get-Command python.exe -CommandType Application -All |
        Where-Object { $_.Source -notmatch '\\Microsoft\\WindowsApps\\' } |
        Select-Object -First 1
    if(-not $pythonCmd){throw "No real python.exe found on PATH"}
    $python=[string]$pythonCmd.Source
    Write-Host "Python executable: $python"
    & $python --version
    Write-Host "=== HOST TESTS ===" -ForegroundColor Cyan
    & $python -m unittest discover -s tests -v
    Write-Host "=== AVR BUILD + IMAGE RANGE ===" -ForegroundColor Cyan
    & pwsh -NoProfile -ExecutionPolicy Bypass -File ".\firmware\Build.ps1" -Python $python
    & $python .\firmware\verify_image.py .\firmware\monitor.hex
    if(-not $Upload){
        Write-Host "BUILD ONLY. No MCU writes." -ForegroundColor Green
        return
    }
    # The monitor uses only pyserial. Logic 2 is optional until capture.
    & $python -c "import serial; print('Serial import OK')"
    & $python -c "import importlib.util; print('Logic 2: package detected' if importlib.util.find_spec('saleae') else 'Logic 2: optional package not installed; register control remains available')"
    if(Get-NetTCPConnection -LocalPort 8765 -State Listen -ErrorAction SilentlyContinue){
        throw "Local port 8765 is already in use. Close the prior Lab Service."
    }
    $ports=@((& $python -c "import json;from serial.tools import list_ports;print(json.dumps([{'port':p.device,'vid':p.vid,'description':p.description} for p in list_ports.comports()]))") | ConvertFrom-Json)
    if(-not $Port){
        $ch=@($ports | Where-Object { $_.vid -eq 0x1A86 -or $_.description -match 'CH340|CH341|CH34' })
        if($ch.Count -ne 1){
            $ports | Format-Table port,description,vid
            throw "Pass -Port COMn explicitly; unique CH340 not found."
        }
        $Port=$ch[0].port
    }
    if($Port -notin @($ports.port)){throw "COM port not present: $Port"}
    Write-Host "=== URBOOT READ-ONLY CHECK: $Port ===" -ForegroundColor Cyan
    $avrdudeCmd=Get-Command avrdude.exe -CommandType Application -All |
        Select-Object -First 1
    if(-not $avrdudeCmd){throw "avrdude.exe not found on PATH"}
    $avrdude=[string]$avrdudeCmd.Source
    Write-Host "AVRDUDE executable: $avrdude"
    & $avrdude -c urclock -p m328pb -P $Port -b 115200 -n -A -v
    $hex=(Resolve-Path .\firmware\monitor.hex).Path
    $expected=(Get-FileHash $hex -Algorithm SHA256).Hash
    Write-Host "Application HEX SHA256: $expected"
    Write-Host "Urboot profile: boot 0x7E80..0x7FFF, no fuse writes, no chip erase."
    Write-Host "=== UPLOAD APPLICATION ONLY: $Port ===" -ForegroundColor Cyan
    $stream=[System.IO.File]::OpenRead($hex)
    try{
        if((Get-FileHash -InputStream $stream -Algorithm SHA256).Hash -cne $expected){throw "HEX changed"}
        $operation=("flash:w:{0}:i" -f $hex)
        & $avrdude -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U $operation
    }finally{$stream.Dispose()}
    Write-Host "=== START MONITOR GUI ===" -ForegroundColor Green
    Write-Host "Keep terminal open. Stop with Ctrl+C. Monitor: 38400 baud."
    & $python .\service\server.py --port $Port --open
}finally{Stop-Transcript}
