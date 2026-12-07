# Host-only Logic 2 integration. No build, flash, fuse, USBasp, or loader operations.
param(
    [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Revision,
    [ValidatePattern('^COM[0-9]+$')][string]$Port="COM4",
    [string]$SaleaePython="$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe",
    [string]$Root="$env:USERPROFILE\Desktop\NANO\AVR-Peripheral-Lab\logic2",
    [switch]$InstallMissingPyserial
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if(!(Test-Path -LiteralPath $SaleaePython -PathType Leaf)){
    throw "Existing Saleae Python not found: $SaleaePython"
}
if(Get-NetTCPConnection -LocalPort 8765 -State Listen -ErrorAction SilentlyContinue){
    throw "Close previous Lab Service with Ctrl+C; port 8765 is already occupied."
}
$lab=Join-Path $Root $Revision.Substring(0,12)
$base="https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$Revision/tools/AVR-Peripheral-Lab"
$files=@("service/server.py","service/core.py","service/logic2_probe.py","devices/ATmega328PB.json","web/index.html","tests/test_core.py","docs/LOGIC2-ACCEPTANCE.md")
New-Item -ItemType Directory -Force $lab | Out-Null
foreach($file in $files){
    $dest=Join-Path $lab $file
    New-Item -ItemType Directory -Force (Split-Path $dest -Parent) | Out-Null
    $tmp=$dest+".download"
    Invoke-WebRequest -Uri "$base/$file" -OutFile $tmp
    if(Test-Path -LiteralPath $dest){
        if((Get-FileHash -LiteralPath $dest).Hash -cne (Get-FileHash -LiteralPath $tmp).Hash){
            Remove-Item -LiteralPath $tmp
            throw "Local file differs. Preserve it; select a new Root: $dest"
        }
        Remove-Item -LiteralPath $tmp
    }else{Move-Item -LiteralPath $tmp -Destination $dest}
}
Set-Location $lab
$Revision | Set-Content -Encoding ascii .\SOURCE_REVISION.txt
$oldPythonPath=$env:PYTHONPATH
Start-Transcript -Path (Join-Path $lab ("logic2-"+(Get-Date -Format "yyyyMMdd-HHmmss")+".log"))
try{
    # Only add a project-private package directory. The working Saleae venv is unchanged.
    $deps=Join-Path $lab ".deps"
    if(Test-Path -LiteralPath $deps){
        $env:PYTHONPATH=$deps
    }
    & $SaleaePython -c "from saleae import automation; from importlib.metadata import version; print('logic2-automation',version('logic2-automation'))"
    $serialState=& $SaleaePython -c "import importlib.util; print('present' if importlib.util.find_spec('serial') else 'missing')"
    if($serialState -eq "missing"){
        if(!$InstallMissingPyserial){throw "pyserial missing. Use -InstallMissingPyserial to install only into this lab's .deps."}
        & $SaleaePython -m pip install --disable-pip-version-check --no-deps --target $deps pyserial==3.5
        $env:PYTHONPATH=$deps
    }
    & $SaleaePython -m unittest discover -s tests -p test_core.py -v
    & $SaleaePython service/logic2_probe.py
    Write-Host "=== START HOST ONLY; NO FLASH WRITES ===" -ForegroundColor Green
    Write-Host "Open Timer0, 1000 Hz, Run and measure. Reports are local under $lab\runs."
    & $SaleaePython service/server.py --port $Port --open
}finally{
    $env:PYTHONPATH=$oldPythonPath
    Stop-Transcript
}
