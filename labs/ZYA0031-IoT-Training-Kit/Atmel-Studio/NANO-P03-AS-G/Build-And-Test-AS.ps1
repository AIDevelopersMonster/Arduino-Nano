#Requires -Version 5.1
<#
.SYNOPSIS
    Сборка bare-metal C проекта NANO-P03-AS-G v0.1 (avr-gcc), замер Flash/SRAM,
    прошивка через avrdude (Urboot UART0) и 26-пунктовый автотест THERM/1 на ATmega328PB.
#>
[CmdletBinding()]
param(
    [string]$Port = "",
    [int]$Baud = 115200,
    [switch]$SkipBuild,
    [switch]$SkipFlash,
    [switch]$SkipButton
)

$ErrorActionPreference = "Stop"
$RootDir = if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $PSScriptRoot } else { $PWD.Path }
$SrcDir  = Join-Path $RootDir "NANO-P03-AS-G"
if (-not (Test-Path -LiteralPath (Join-Path $SrcDir "main.c"))) {
    throw "Не найден main.c в $SrcDir"
}
$BuildDir = Join-Path $SrcDir "build"
$ElfFile  = Join-Path $BuildDir "NANO-P03-AS-G.elf"
$HexFile  = Join-Path $BuildDir "NANO-P03-AS-G.hex"

$stamp   = Get-Date -Format "yyyyMMdd_HHmmss"
$LogFile = Join-Path $RootDir ("p03_as_g_" + $stamp + ".log")
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$prevConsoleOut = [Console]::OutputEncoding
$prevOutEnc     = $OutputEncoding
[Console]::OutputEncoding = $Utf8NoBom
$OutputEncoding           = $Utf8NoBom
$script:LogLines  = New-Object System.Collections.Generic.List[string]
$script:PassCount = 0
$script:FailCount = 0
$script:SkipCount = 0

function Save-Log { [System.IO.File]::WriteAllText($LogFile, ($script:LogLines -join "`n") + "`n", $Utf8NoBom) }
function Write-Log {
    param([string]$Message, [string]$Color = "Gray")
    $script:LogLines.Add($Message)
    Write-Host $Message -ForegroundColor $Color
}
function Write-Section {
    param([string]$Title)
    Write-Log ""
    Write-Log ("=" * 76) "Cyan"
    Write-Log ("## " + $Title) "Cyan"
    Write-Log ("=" * 76) "Cyan"
}
function Record-Check {
    param([string]$Name, [bool]$Ok, [string]$Detail)
    if ($Ok) { $script:PassCount++; Write-Log ("[PASS] " + $Name + " — " + $Detail) "Green" }
    else     { $script:FailCount++; Write-Log ("[FAIL] " + $Name + " — " + $Detail) "Red" }
}
function Record-Skip {
    param([string]$Name, [string]$Reason)
    $script:SkipCount++; Write-Log ("[SKIP] " + $Name + " — " + $Reason) "Yellow"
}

function Find-FirstFile {
    param([string[]]$Patterns)
    foreach ($pat in $Patterns) {
        if ([string]::IsNullOrWhiteSpace($pat)) { continue }
        $items = @(Get-ChildItem -Path $pat -File -ErrorAction SilentlyContinue | Sort-Object FullName -Descending)
        if ($items.Count -gt 0) { return $items[0].FullName }
    }
    return $null
}

function Detect-AvrToolchain {
    $pf86  = ${env:ProgramFiles(x86)}
    $pf    = $env:ProgramFiles
    $local = $env:LOCALAPPDATA

    $gcc = (Get-Command avr-gcc -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue)
    if (-not $gcc) {
        $gcc = Find-FirstFile @(
            "$pf86\Atmel\Studio\7.0\toolchain\avr8\avr8-gnu-toolchain\bin\avr-gcc.exe",
            "$pf\Atmel\Studio\7.0\toolchain\avr8\avr8-gnu-toolchain\bin\avr-gcc.exe",
            "$pf86\Microchip\Studio\7.0\toolchain\avr8\avr8-gnu-toolchain\bin\avr-gcc.exe",
            "$local\Arduino15\packages\arduino\tools\avr-gcc\*\bin\avr-gcc.exe",
            "C:\Tools\avr-gcc\bin\avr-gcc.exe"
        )
    }

    $dfpRoot = $null
    foreach ($cand in @(
        "$pf86\Atmel\Studio\7.0\packs\atmel\ATmega_DFP\*",
        "$pf86\Microchip\Studio\7.0\packs\atmel\ATmega_DFP\*",
        "$local\Atmel\AtmelStudio\7.0\packs\atmel\ATmega_DFP\*",
        "$local\Microchip\MicrochipStudio\7.0\packs\atmel\ATmega_DFP\*"
    )) {
        $dirs = @(Get-ChildItem -Path $cand -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending)
        foreach ($d in $dirs) {
            if (Test-Path (Join-Path $d.FullName "gcc\dev\atmega328pb")) {
                $dfpRoot = $d.FullName
                break
            }
        }
        if ($dfpRoot) { break }
    }

    $dude = (Get-Command avrdude -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue)
    if (-not $dude) {
        $dude = Find-FirstFile @(
            "$local\Arduino15\packages\MiniCore\tools\avrdude\*\bin\avrdude.exe",
            "$local\Arduino15\packages\arduino\tools\avrdude\*\bin\avrdude.exe",
            "C:\Tools\avrdude\avrdude.exe"
        )
    }
    $dudeConf = $null
    if ($dude) {
        $dd = Split-Path -Parent $dude
        foreach ($rel in @("avrdude.conf", "..\etc\avrdude.conf", "..\avrdude.conf")) {
            $p = [System.IO.Path]::GetFullPath((Join-Path $dd $rel))
            if (Test-Path -LiteralPath $p -PathType Leaf) { $dudeConf = $p; break }
        }
    }

    return @{ Gcc = $gcc; Dfp = $dfpRoot; Avrdude = $dude; AvrdudeConf = $dudeConf }
}

if ([string]::IsNullOrWhiteSpace($Port)) {
    $ports = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique)
    if ($ports.Count -eq 1) {
        $ans = Read-Host ("COM port [Enter = " + $ports[0] + "]")
        $Port = if ([string]::IsNullOrWhiteSpace($ans)) { $ports[0] } else { $ans.Trim() }
    } elseif ($ports.Count -gt 1) {
        Write-Host ("Доступные порты: " + ($ports -join ", ")) -ForegroundColor Cyan
        $Port = (Read-Host "Введите номер или имя COM-порта Nano (напр. 4 или COM4)").Trim()
    } else {
        throw "COM-порты не обнаружены."
    }
}
$Port = $Port.Trim()
if ($Port -match '^\d+$') { $Port = "COM" + $Port }
elseif ($Port -match '^(?i)com(\d+)$') { $Port = "COM" + $matches[1] }

$tc = Detect-AvrToolchain
Write-Log "# Лог сборки и автоматической проверки NANO-P03-AS-G v0.1 (Bare-Metal C / Atmel Studio)" "White"
Write-Log ("# Дата/время : " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss zzz"))
Write-Log ("# Порт / Baud: " + $Port + " / " + $Baud + " 8N1")

Write-Section "Шаг 0. Bare-Metal сборка (avr-gcc) и прошивка (avrdude urclock)"
if ($SkipBuild) {
    Record-Skip "Сборка avr-gcc" "-SkipBuild"
} else {
    if (-not $tc.Gcc) { throw "Не найден avr-gcc (установите Atmel/Microchip Studio 7 или MiniCore)." }
    $binDir  = Split-Path -Parent $tc.Gcc
    $objcopy = Join-Path $binDir "avr-objcopy.exe"
    $avrsize = Join-Path $binDir "avr-size.exe"
    if (-not (Test-Path $objcopy)) { $objcopy = "avr-objcopy" }
    if (-not (Test-Path $avrsize)) { $avrsize = "avr-size" }

    $gccVer = (& $tc.Gcc --version 2>&1 | Select-Object -First 1)
    Write-Log ("# avr-gcc: " + $gccVer) "DarkGray"
    if ($tc.Dfp) { Write-Log ("# ATmega_DFP: " + ($tc.Dfp -replace '[A-Za-z]:\\Users\\[^\\]+\\', '%USERPROFILE%\')) "DarkGray" }

    New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null
    $srcs = @("main.c", "hal_328pb.c", "uart0.c", "twi0_rtc.c", "adc_sensors.c", "controller.c", "protocol.c")
    $dfpArgs = @()
    if ($tc.Dfp) {
        $dfpArgs += @("-B", (Join-Path $tc.Dfp "gcc\dev\atmega328pb"), "-I", (Join-Path $tc.Dfp "include"))
    }
    $objs = @()
    $compOk = $true
    foreach ($s in $srcs) {
        $srcPath = Join-Path $SrcDir $s
        $objPath = Join-Path $BuildDir ($s -replace '\.c$', '.o')
        $objs += $objPath
        $args = @("-mmcu=atmega328pb", "-DF_CPU=16000000UL", "-Os", "-std=gnu99", "-Wall", "-Wextra",
                  "-ffunction-sections", "-fdata-sections", "-fpack-struct", "-fshort-enums", "-flto") +
                $dfpArgs + @("-c", $srcPath, "-o", $objPath)
        $out = & $tc.Gcc @args 2>&1
        if ($out) { foreach ($ln in $out) { Write-Log ("  " + $ln) } }
        if ($LASTEXITCODE -ne 0) { $compOk = $false; break }
    }
    if ($compOk) {
        $linkArgs = $objs + @("-mmcu=atmega328pb", "-Os", "-flto", "-Wl,--gc-sections") + $dfpArgs + @("-lm", "-o", $ElfFile)
        $lout = & $tc.Gcc @linkArgs 2>&1
        if ($lout) { foreach ($ln in $lout) { Write-Log ("  " + $ln) } }
        if ($LASTEXITCODE -ne 0) { $compOk = $false }
    }
    if ($compOk) {
        & $objcopy -O ihex -R .eeprom $ElfFile $HexFile
        if ($LASTEXITCODE -ne 0) { $compOk = $false }
    }
    Record-Check "Компиляция bare-metal C99 (avr-gcc -Os -flto)" $compOk ("hex = " + (Test-Path $HexFile))
    if (-not $compOk) { Save-Log; throw "Ошибка компиляции avr-gcc." }

    $szOut = & $avrsize $ElfFile 2>&1
    foreach ($ln in $szOut) { Write-Log ("  " + ([string]$ln).Replace($RootDir + "\", "")) "Yellow" }
    Write-Log "  (Для сравнения: Arduino IDE P03 v0.3 занимал Flash=30080 Б / 92%, SRAM=1219 Б / 59%)" "DarkGray"
}

if ($SkipFlash) {
    Record-Skip "Прошивка avrdude" "-SkipFlash"
} else {
    if (-not $tc.Avrdude) { throw "Не найден avrdude (установите MiniCore или добавьте avrdude в PATH)." }
    if (-not (Test-Path $HexFile)) { throw "Не найден $HexFile." }
    $dArgs = @()
    if ($tc.AvrdudeConf) { $dArgs += @("-C", $tc.AvrdudeConf) }
    $dArgs += @("-c", "urclock", "-p", "m328pb", "-P", $Port, "-b", "$Baud", "-D", "-xnometadata", "-U", ("flash:w:" + $HexFile + ":i"))
    $upOut = & $tc.Avrdude @dArgs 2>&1
    $upRc = $LASTEXITCODE
    foreach ($ln in $upOut) {
        if ($ln -match 'bytes of flash|avrdude|error|Error|verified') {
            Write-Log ("  " + ([string]$ln -replace '[A-Za-z]:\\Users\\[^\\]+\\', '%USERPROFILE%\'))
        }
    }
    Record-Check "Загрузка HEX на $Port (avrdude urclock)" ($upRc -eq 0) ("exit code = " + $upRc)
    if ($upRc -ne 0) { Save-Log; throw "Ошибка загрузки." }
    Start-Sleep -Milliseconds 500
}

$sp = New-Object System.IO.Ports.SerialPort $Port, $Baud, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
$sp.NewLine = "`n"; $sp.Encoding = [System.Text.Encoding]::ASCII
$sp.ReadTimeout = 200; $sp.WriteTimeout = 1000; $sp.DtrEnable = $true; $sp.RtsEnable = $true

function Drain-Serial {
    param([int]$DurationMs = 500, [string]$StopRegex = "", [switch]$InteractiveKeys)
    $list = New-Object System.Collections.Generic.List[string]
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $DurationMs) {
        if ($InteractiveKeys) {
            try { if ([Console]::KeyAvailable -and ([Console]::ReadKey($true).Key -eq [ConsoleKey]::Enter)) { break } } catch {}
        }
        try {
            $ln = $sp.ReadLine().TrimEnd("`r", "`n")
            if ($ln.Length -gt 0) {
                $list.Add($ln)
                Write-Log ("  < " + $ln)
                if ($StopRegex -and ($ln -match $StopRegex)) { break }
            }
        } catch [System.TimeoutException] { continue }
    }
    return $list
}

function Send-Cmd {
    param([string]$Cmd, [int]$WaitMs = 400, [string]$StopRegex = "")
    Write-Log ("  > " + $Cmd) "White"
    $sp.WriteLine($Cmd)
    return (Drain-Serial -DurationMs $WaitMs -StopRegex $StopRegex)
}

try {
    $sp.Open()

    Write-Section "Шаг 1. Старт THERM/1, 4 таймера (T1..T4), PRTIM0=1 (без Arduino Core) и DIAG"
    $boot = Drain-Serial -DurationMs 2800 -StopRegex '^REGS '
    $hasBanner = ($boot | Where-Object { $_ -eq "THERM/1" }).Count -gt 0
    Record-Check "Баннер THERM/1" $hasBanner ($(if ($hasBanner) { "получен" } else { "не найден" }))
    $rgBoot = $boot | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    Record-Check "Регистры 328PB (PRR0=0x34 PRTIM0=OFF, T1/T2/T3/T4, DIDR0=0x02, ACSR=0x80)" (
        ($rgBoot -match 'PRR0=0x34') -and ($rgBoot -match 'ICR=999') -and ($rgBoot -match 'T3:0x0D/') -and ($rgBoot -match 'T4:0x0B/') -and ($rgBoot -match 'DIDR0=0x02') -and ($rgBoot -match 'ACSR=0x80')
    ) ([string]$rgBoot)

    $info = Send-Cmd "INFO" -WaitMs 300 -StopRegex '^INFO '
    Record-Check "Команда INFO (NANO-P03-AS-G BARE-METAL)" (($info -join " ") -match 'INFO NANO-P03-AS-G') ([string]($info -join " | "))

    $diag = Send-Cmd "DIAG" -WaitMs 500 -StopRegex '^DIAG '
    $diagLn = $diag | Where-Object { $_ -match '^DIAG VCC=' } | Select-Object -First 1
    $mcutOk = ($diagLn -match 'MCUT=(-?\d+\.\d+)C') -and ([double]$matches[1] -gt -10.0) -and ([double]$matches[1] -lt 85.0)
    Record-Check "Самодиагностика 328PB (VCC Bandgap + ADC8 -10..85°C + TWI0 RTC)" (($null -ne $diagLn) -and $mcutOk) ([string]$diagLn)

    Write-Section "Шаг 2. Бонус AS-G: прямой ввод TONOFF (как W3001) + THRESH + все 4 топологии"
    $null = Send-Cmd "EEPROM DEFAULTS" -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "DELAY 0 0 0 0"   -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "SENSOR SIM"      -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "OUTTYPE PWM"     -WaitMs 250 -StopRegex '^STATE '

    $ton = Send-Cmd "TONOFF 22.0 26.0" -WaitMs 400 -StopRegex '^STATE '
    Record-Check "TONOFF 22.0 26.0 -> 1H ONOFF SP=24.00, H_ON=22.00 H_OFF=26.00" (
        (($ton -join " ") -match 'H_ON=22\.00 H_OFF=26\.00') -and (($ton -join " ") -match 'STATE RUN ONOFF 1H .* SP=24\.00')
    ) ([string]($ton -join " | "))

    $null = Send-Cmd "CTRL ONOFF"      -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "SP 35.0"         -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "HYST 1.0 1.0"    -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "DEADBAND 2.0"    -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "TOPOLOGY 2HC"    -WaitMs 250 -StopRegex '^STATE '

    $null = Send-Cmd "SIM TEMP 30.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $h1 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2HC ONOFF при 30.0°C: OUT1=100, OUT2=0, ACT=1" (($h1 -join " ") -match 'OUT1=100\.0 OUT2=0\.0 P1=1000 P2=0 ACT=1') ([string]($h1 -join " | "))

    $null = Send-Cmd "SIM TEMP 35.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $db = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2HC мёртвая зона 35.0°C: OUT1=0, OUT2=0, ACT=0" (($db -join " ") -match 'OUT1=0\.0 OUT2=0\.0 P1=0 P2=0 ACT=0') ([string]($db -join " | "))

    $null = Send-Cmd "SIM TEMP 40.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $c1 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2HC ONOFF при 40.0°C: OUT1=0, OUT2=100, ACT=1" (($c1 -join " ") -match 'OUT1=0\.0 OUT2=100\.0 P1=0 P2=1000 ACT=1') ([string]($c1 -join " | "))

    $null = Send-Cmd "TOPOLOGY 2ST" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "BOOST 5.0"    -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "SIM TEMP 28.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $st2 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2ST (2-ступ. нагрев) при 28.0°C: OUT1=100 и OUT2=100" (($st2 -join " ") -match 'OUT1=100\.0 OUT2=100\.0 P1=1000 P2=1000 ACT=1') ([string]($st2 -join " | "))

    Write-Section "Шаг 3. Задержка пуска START_DELAY=2 с"
    $null = Send-Cmd "TOPOLOGY 2HC"  -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "RUN 0"         -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "DELAY 2 0 0 0" -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SIM TEMP 25.0" -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "RUN 1"         -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 400
    $blk1 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "START_DELAY=2 с удерживает выход (P1=0, BLK=1)" (($blk1 -join " ") -match 'P1=0 .* BLK=1') ([string]($blk1 -join " | "))
    Start-Sleep -Milliseconds 2100
    $blk2 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "После START_DELAY=2 с выход включается (P1=1000, BLK=0)" (($blk2 -join " ") -match 'P1=1000 .* ACT=1 BLK=0') ([string]($blk2 -join " | "))
    $null = Send-Cmd "DELAY 0 0 0 0" -WaitMs 200 -StopRegex '^OK '

    Write-Section "Шаг 4. PID + PLANT + AUTOTUNE (Острём–Хегглунд)"
    $null = Send-Cmd "TOPOLOGY 1H"         -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "OUTTYPE PWM"         -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "CTRL PID"            -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "PLANT 24 6 0.9 0.45" -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SENSOR PLANT"        -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "PID 15 0.8 2.0"      -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SP 40.0"             -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 1800
    $pidSt = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    $pidLine = $pidSt | Where-Object { $_ -match '^STATE RUN PID ' } | Select-Object -First 1
    $tempRose = ($pidLine -match 'TEMP=(\d+\.\d+)') -and ([double]$matches[1] -gt 26.0)
    Record-Check "PID на PLANT прогревает объект (> 26°C)" $tempRose ([string]$pidLine)

    $null = Send-Cmd "PLANT 24 2.5 1.2 0.5" -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SENSOR PLANT"         -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SP 35.0"              -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "AUTOTUNE START 80 0.5" -WaitMs 400 -StopRegex '^EV ATUNE_START'
    $atEv = Drain-Serial -DurationMs 20000 -StopRegex '^EV ATUNE_DONE '
    $atDone = ($atEv -join " ") -match 'EV ATUNE_DONE Ku='
    Record-Check "AUTOTUNE завершил 3 цикла (Ku, Tu, ZN, TL)" $atDone ([string]($atEv | Where-Object { $_ -match 'ATUNE_DONE' } | Select-Object -First 1))
    if ($atDone) {
        $ap = Send-Cmd "AUTOTUNE APPLY TL" -WaitMs 300 -StopRegex '^OK ATUNE_APPLY'
        Record-Check "AUTOTUNE APPLY TL" (($ap -join " ") -match 'OK ATUNE_APPLY') ([string]($ap -join " | "))
    }

    Write-Section "Шаг 5. SOAK, FAULT/ACK, EEPROM CRC8 и негативный парсер"
    $null = Send-Cmd "SENSOR SIM"           -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SIM TEMP 45.0"        -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "PROG SOAK 45.0 2 1.0" -WaitMs 300 -StopRegex '^STATE '
    $skEv = Drain-Serial -DurationMs 3500 -StopRegex '^EV SOAK_DONE '
    Record-Check "SOAK 2 с -> EV SOAK_DONE" (($skEv -join " ") -match 'EV SOAK_DONE') ([string]($skEv -join " | "))

    $null = Send-Cmd "RUN 1"          -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SIM FAULT OPEN" -WaitMs 200 -StopRegex '^OK '
    $fl1  = Drain-Serial -DurationMs 600 -StopRegex '^EV FAULT OPEN'
    $flSt = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "Авария OPEN и сброс выходов" ((($fl1 -join " ") -match 'EV FAULT OPEN') -and (($flSt -join " ") -match 'FLT=OPEN .* P1=0 P2=0 ACT=0')) ([string]($flSt -join " | "))
    $ack = Send-Cmd "ACK" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "ACK сбрасывает FLT=NONE" (($ack -join " ") -match 'FLT=NONE') ([string]($ack -join " | "))

    $null = Send-Cmd "EEPROM DEFAULTS" -WaitMs 250 -StopRegex '^OK '
    $sv = Send-Cmd "EEPROM SAVE" -WaitMs 1500 -StopRegex '^OK '
    $ld = Send-Cmd "EEPROM LOAD" -WaitMs 300 -StopRegex '^OK '
    Record-Check "EEPROM SAVE / LOAD (CRC8 OK)" ((($sv -join " ") -match 'OK EEPROM_SAVE') -and (($ld -join " ") -match 'OK EEPROM_LOAD')) ([string](($sv + $ld) -join " | "))

    foreach ($t in @(
        @{ Cmd = "TOPOLOGY BAD"; Exp = "ERR TOPOLOGY" },
        @{ Cmd = "OUTTYPE BAD";  Exp = "ERR OUTTYPE" },
        @{ Cmd = "SP 999";       Exp = "ERR RANGE" },
        @{ Cmd = "BADCMD";       Exp = "ERR COMMAND" }
    )) {
        $resp = Send-Cmd $t.Cmd -WaitMs 250 -StopRegex '^ERR '
        Record-Check ("Парсер: " + $t.Cmd) (($resp -join " ") -match [regex]::Escape($t.Exp)) ([string]($resp -join " | "))
    }

    Write-Section "Шаг 6. Реальный NTC (A1) и живая кнопка SW1"
    $null = Send-Cmd "SENSOR NTC" -WaitMs 250 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $ntcSt = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "Реальный NTC (A1)" (($ntcSt -join " ") -match 'SRC=NTC ') ([string]($ntcSt -join " | "))

    if ($SkipButton) {
        Record-Skip "Живая кнопка SW1" "-SkipButton"
    } else {
        Write-Host ""
        Write-Host ">>> Нажмите физическую кнопку SW1 на стенде (10 с, Enter — пропустить)..." -ForegroundColor Yellow
        $btnEv = Drain-Serial -DurationMs 10000 -InteractiveKeys -StopRegex '^EV BTN_'
        if (($btnEv -join " ") -match 'EV BTN_') {
            Record-Check "SW1: живое переключение RUN/STOP" $true ([string]($btnEv -join " | "))
        } else {
            Record-Skip "SW1: живое переключение" "нажатия не зафиксированы за 10 с"
        }
    }
    $null = Send-Cmd "RUN 1" -WaitMs 250 -StopRegex '^STATE '

} finally {
    if ($sp.IsOpen) { $sp.Close() }
    $sp.Dispose()
}

Write-Section "Итоговая сводка"
$summary = "PASS=" + $script:PassCount + " | FAIL=" + $script:FailCount + " | SKIP=" + $script:SkipCount
Write-Log ("# " + $summary) $(if ($script:FailCount -eq 0) { "Green" } else { "Red" })
Write-Host ("Лог сохранён: " + $LogFile) -ForegroundColor Cyan
Save-Log
[Console]::OutputEncoding = $prevConsoleOut
$OutputEncoding           = $prevOutEnc
if ($script:FailCount -gt 0) { exit 1 }
