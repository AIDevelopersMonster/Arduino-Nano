#requires -Version 7.3
[CmdletBinding()]
param(
 [ValidateSet('Check','Setup','List','Probe','Build','Upload','Web','Batch')][string]$Action='Check',
 [ValidateSet('NANO-05.2H','NANO-05.3H')][string]$Lab='NANO-05.2H',
 [ValidatePattern('^COM[0-9]+$')][string]$Port,
 [string]$Python,
 [string]$Toolchain,
 [string]$Avrdude,
 [ValidateRange(2000000,100000000)][int]$SampleRate=2000000,
 [string[]]$Cases=@()
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$Root=$PSScriptRoot
$LabRoot=Join-Path $Root "labs\$Lab"
$Results=Join-Path $Root "results\$Lab"
$Requirements=Join-Path $LabRoot 'service\requirements.txt'
if(!(Test-Path -LiteralPath $Requirements -PathType Leaf)){throw "Lab not installed: $LabRoot"}
function Find-Exe([string]$Name,[string[]]$Candidates){
    $all=@($Candidates)+@((Get-Command $Name -CommandType Application -All -ErrorAction SilentlyContinue).Source)
    foreach($p in $all){
        if($p -and $p -notmatch '\\WindowsApps\\' -and (Test-Path -LiteralPath $p -PathType Leaf)){
            return (Resolve-Path -LiteralPath $p).Path
        }
    }
    return $null
}
$ImportCheck="import sys; assert sys.version_info >= (3,9); import serial; from saleae import automation; import importlib.metadata as m; assert m.version('pyserial') == '3.5' and m.version('logic2-automation') == '1.0.11'; print('HOST_IMPORT_PASS',sys.executable)"
function Find-HostPython {
    $choices=@()
    if($Python){
        $choices+=@($Python)
    }else{
        $choices+=@(
            (Join-Path $Root '.venv\Scripts\python.exe')
            (Join-Path $Root 'AVR-PWM-Lab\.venv\Scripts\python.exe')
            (Join-Path $env:USERPROFILE 'Tools\Saleae-Automation\.venv\Scripts\python.exe')
        )
        $choices+=@((Get-Command python.exe -CommandType Application -All -ErrorAction SilentlyContinue).Source)
    }
    foreach($p in ($choices|Where-Object {$_}|Select-Object -Unique)){
        if($p -match '\\WindowsApps\\' -or !(Test-Path -LiteralPath $p -PathType Leaf)){continue}
        try{
            $result= & $p -I -c $ImportCheck 2>$null
            if($LASTEXITCODE -eq 0 -and "$result" -like 'HOST_IMPORT_PASS*'){
                Write-Host $result
                return (Resolve-Path -LiteralPath $p).Path
            }
        }catch{}
    }
    return $null
}
function Find-BasePython {
    if($Python){
        if(!(Test-Path -LiteralPath $Python -PathType Leaf)){throw "Invalid -Python path"}
        return (Resolve-Path -LiteralPath $Python).Path
    }
    $py=Find-Exe 'py.exe' @()
    if($py){
        try{
            $q=(& $py -3 -I -c "import sys; print(sys.executable)").Trim()
            if(Test-Path -LiteralPath $q -PathType Leaf){return $q}
        }catch{}
    }
    return (Find-Exe 'python.exe' @())
}
$HostPython=Find-HostPython
if($Action -eq 'Setup'){
    if($HostPython){
        Write-Host "SETUP_REUSE=$HostPython"
    }else{
        $base=Find-BasePython
        if(!$base){throw 'Install Python 3.9+ from python.org, then rerun Setup.'}
        & $base -I -c "import sys; assert sys.version_info >= (3,9); print(sys.version)"
        $venv=Join-Path $Root '.venv'
        $local=Join-Path $venv 'Scripts\python.exe'
        if(!(Test-Path -LiteralPath $local -PathType Leaf)){
            & $base -I -m venv $venv
        }
        & $local -I -m pip install --disable-pip-version-check -r $Requirements
        & $local -I -m pip check
        & $local -I -c $ImportCheck
        $HostPython=$local
        Write-Host "SETUP_CREATED_OR_REPAIRED=$HostPython"
    }
    Write-Host 'Only the course Python environment was prepared; no MCU programming.'
    return
}
$gccCandidates=@()
if($Toolchain){$gccCandidates+=Join-Path $Toolchain 'avr-gcc.exe'}
else{
    $gccCandidates+=Join-Path $Root 'tools\avr-gcc\bin\avr-gcc.exe'
    $gccCandidates+=Join-Path $env:USERPROFILE 'Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin\avr-gcc.exe'
    $toolRoots=@((Join-Path $Root 'tools\avr-gcc'),(Join-Path $env:USERPROFILE 'Tools\AVR-GCC'))
    foreach($r in $toolRoots){if(Test-Path -LiteralPath $r){$gccCandidates+=@(Get-ChildItem -LiteralPath $r -Filter 'avr-gcc.exe' -File -Recurse -Depth 4 -ErrorAction SilentlyContinue|Select-Object -ExpandProperty FullName)}}
}
$gcc=Find-Exe 'avr-gcc.exe' $gccCandidates
if($Toolchain -and (!$gcc -or !(Test-Path -LiteralPath (Join-Path $Toolchain 'avr-gcc.exe') -PathType Leaf))){throw 'Invalid -Toolchain (expected directory containing avr-gcc.exe)'}
$avrdudePath=Find-Exe 'avrdude.exe' @($Avrdude,(Join-Path $Root 'tools\avrdude\avrdude.exe'),(Join-Path $env:USERPROFILE 'Tools\AVRDUDE\8.3\avrdude.exe'))
if($Avrdude -and !(Test-Path -LiteralPath $Avrdude -PathType Leaf)){throw 'Invalid -Avrdude (expected path to avrdude.exe)'}
$logicListening=[bool](Get-NetTCPConnection -LocalPort 10430 -State Listen -ErrorAction SilentlyContinue)
if($Action -eq 'Check'){
    Write-Host "ROOT=$Root"
    Write-Host "LAB=$LabRoot"
    Write-Host "PYTHON=$HostPython"
    Write-Host "AVR_GCC=$gcc"
    Write-Host "AVRDUDE=$avrdudePath"
    Write-Host "COM_PORTS=$([System.IO.Ports.SerialPort]::GetPortNames() -join ',')"
    Write-Host "LOGIC2_AUTOMATION_LISTENING=$logicListening"
    if($HostPython){& $HostPython -I -c "import serial; from serial.tools import list_ports; print([(p.device,p.description) for p in list_ports.comports()])"}
    if($gcc){& $gcc --version | Select-Object -First 1}
    if(!$HostPython){Write-Host 'No compatible Python environment: use -Action Setup.'}
    if(!$gcc){Write-Host 'AVR-GCC missing: install separately or specify -Toolchain.'}
    if(!$avrdudePath){Write-Host 'AVRDUDE missing: install separately or specify -Avrdude.'}
    if(!$logicListening){Write-Host 'Open Logic 2 and enable Automation Server (localhost:10430).'}
    return
}
if($Lab -eq 'NANO-05.3H' -and $Action -eq 'Web'){throw 'NANO-05.3H v0.1.2: local web panel suspended pending security review; use Batch.'}
if(!$HostPython){throw 'No compatible host Python. Run -Action Setup or pass -Python to an existing compatible environment.'}
if($Action -in @('Probe','Upload','Web','Batch')){
    if(!$Port){throw 'Choose COM port from Check; specify -Port COMx.'}
    if($Port -notin [System.IO.Ports.SerialPort]::GetPortNames()){throw "Port not enumerated: $Port"}
    # Never have two lab services manipulating UART/Logic 2 at once.
    foreach($p in 8765..8770){
        if(Get-NetTCPConnection -LocalPort $p -State Listen -ErrorAction SilentlyContinue){throw "Close old lab service on TCP port $p first."}
    }
}
if($Action -eq 'Batch' -and !$logicListening){throw 'Open Logic 2 and enable Automation Server port 10430 before Batch.'}
Push-Location $LabRoot
try{
    if($Action -eq 'List'){
        & $HostPython -I -B service/server.py --list
        return
    }
    if($Action -eq 'Probe'){
        & $HostPython -I -B service/server.py --port $Port --probe
        return
    }
    if($Action -eq 'Build'){
        if(!$gcc){throw 'AVR-GCC not found; specify -Toolchain.'}
        $bin=Split-Path -Parent $gcc
        foreach($n in 'avr-objcopy.exe','avr-objdump.exe','avr-nm.exe','avr-size.exe'){
            if(!(Test-Path -LiteralPath (Join-Path $bin $n) -PathType Leaf)){throw "AVR tool missing: $n"}
        }
        New-Item -ItemType Directory -Force -Path $Results | Out-Null
        $stamp=Get-Date -Format 'yyyyMMdd-HHmmssfff'
        $log=Join-Path $Results "BUILD-$stamp.log"
        $receipt=Join-Path $Results "BUILD-$stamp.json"
        $zip=Join-Path $Results "BUILD-$stamp.zip"
        $status='INCOMPLETE_OR_FAIL'
        Start-Transcript -Path $log
        try{
            if(Test-Path -LiteralPath 'FLASH_VERIFIED_SHA256.txt'){Remove-Item -LiteralPath 'FLASH_VERIFIED_SHA256.txt'}
            # Remove only stale files owned by this lab, never another lab or prior ZIP.
            foreach($n in 'monitor.elf','monitor.hex','monitor.lst','monitor.nm','monitor.map','gcc-version.txt','build-info.json'){
                $f=Join-Path firmware $n
                if(Test-Path -LiteralPath $f){Remove-Item -LiteralPath $f}
            }
            & $HostPython -I -B -m unittest discover -s tests -v
            & $gcc --version | Set-Content -Encoding utf8 firmware/gcc-version.txt
            & $gcc -mmcu=atmega328pb -DF_CPU=16000000UL -std=gnu11 -Os -g -Wall -Wextra -Werror '-Wl,-Map=firmware/monitor.map' -o firmware/monitor.elf firmware/monitor.c
            & (Join-Path $bin 'avr-objcopy.exe') -O ihex -R .eeprom firmware/monitor.elf firmware/monitor.hex
            & (Join-Path $bin 'avr-objdump.exe') -d -S firmware/monitor.elf | Set-Content -Encoding utf8 firmware/monitor.lst
            & (Join-Path $bin 'avr-nm.exe') -n firmware/monitor.elf | Set-Content -Encoding utf8 firmware/monitor.nm
            & (Join-Path $bin 'avr-size.exe') firmware/monitor.elf
            & $HostPython -I -B firmware/verify_image.py firmware/monitor.hex
            if((Get-Content firmware/monitor.nm -Raw) -match '(?m)^[0-9A-Fa-f]+\s+T\s+__vector_\d+\s*$'){throw 'Unexpected strong ISR'}
            & $HostPython -I -B firmware/build_manifest.py
            $status='BUILD_PASS';Write-Host 'BUILD PASS. No MCU programming.'
        }finally{
            Stop-Transcript
            [ordered]@{status=$status;lab=$Lab;python=$HostPython;avr_gcc=$gcc;upload=$false} | ConvertTo-Json | Set-Content -Encoding utf8 $receipt
            $archiveItems=@($log,$receipt,'firmware','service','tests','README.md','SOURCE_FILES.txt','QA-STATUS.md',(Join-Path $Root 'Start-Nano.ps1'))
            if($Lab -eq 'NANO-05.2H'){$archiveItems+=@('web')}
            if($Lab -eq 'NANO-05.3H'){$archiveItems+=@('UI-STATUS.md')}
            Compress-Archive -LiteralPath $archiveItems -DestinationPath $zip
            Write-Host "BUILD_ARCHIVE=$zip"
        }
        return
    }
    & $HostPython -I -B firmware/build_manifest.py --verify
    & $HostPython -I -B firmware/verify_image.py firmware/monitor.hex
    if($Action -eq 'Upload'){
        if(!$avrdudePath){throw 'AVRDUDE not found; specify -Avrdude.'}
        # Explicit Upload only; verify target and application range, never change fuses/lock/bootloader.
        & $avrdudePath -c urclock -p m328pb -P $Port -b 115200 -n -A -v
        $hex=(Resolve-Path firmware/monitor.hex).Path
        $hash=(Get-FileHash -LiteralPath $hex -Algorithm SHA256).Hash
        if(Test-Path -LiteralPath FLASH_VERIFIED_SHA256.txt){Remove-Item -LiteralPath FLASH_VERIFIED_SHA256.txt}
        & $avrdudePath -p m328pb -c urclock -P $Port -b 115200 -D -x nometadata -v -U ("flash:w:{0}:i" -f $hex)
        if((Get-FileHash -LiteralPath $hex -Algorithm SHA256).Hash -cne $hash){throw 'HEX changed'}
        $hash | Set-Content -Encoding ascii FLASH_VERIFIED_SHA256.txt
        Write-Host "APPLICATION FLASH VERIFIED: $hash"
        return
    }
    if($Action -eq 'Web'){
        & $HostPython -I -B service/server.py --port $Port --rate $SampleRate --results $Results --open
    }elseif($Action -eq 'Batch'){
        if($Cases.Count){
            & $HostPython -I -B service/server.py --port $Port --rate $SampleRate --results $Results --batch --cases @Cases
        }else{
            & $HostPython -I -B service/server.py --port $Port --rate $SampleRate --results $Results --batch
        }
    }
}finally{Pop-Location}
