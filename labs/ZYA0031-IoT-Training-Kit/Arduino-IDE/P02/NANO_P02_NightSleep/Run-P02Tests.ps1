#Requires -Version 5.1
<#
.SYNOPSIS
    Автоматический прогон проверок скетча NANO_P02_NightSleep (протокол NIGHT/1, v0.6)
    с сохранением подробного .log-файла.
#>
[CmdletBinding()]
param(
    [string]$Port = "",
    [int]$Baud = 115200,
    [string]$Fqbn = "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200",
    [string]$SketchDir = "",
    [switch]$SkipFlash,
    [switch]$SkipButton
)

$ErrorActionPreference = "Stop"
$ScriptDir = if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $PSScriptRoot } else { $PWD.Path }

if ([string]::IsNullOrWhiteSpace($SketchDir)) {
    if (Test-Path -LiteralPath (Join-Path $ScriptDir "NANO_P02_NightSleep.ino")) {
        $SketchDir = $ScriptDir
    } elseif (Test-Path -LiteralPath (Join-Path $ScriptDir "NANO_P02_NightSleep\NANO_P02_NightSleep.ino")) {
        $SketchDir = Join-Path $ScriptDir "NANO_P02_NightSleep"
    } else {
        throw "Не найден NANO_P02_NightSleep.ino рядом со скриптом."
    }
}
$SketchDir = (Resolve-Path -LiteralPath $SketchDir).Path

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$LogFile = Join-Path $ScriptDir ("p02_night1_" + $stamp + ".log")
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$prevConsoleOut = [Console]::OutputEncoding
$prevOutEnc = $OutputEncoding
[Console]::OutputEncoding = $Utf8NoBom
$OutputEncoding = $Utf8NoBom
$script:LogLines = New-Object System.Collections.Generic.List[string]
$script:PassCount = 0
$script:FailCount = 0
$script:SkipCount = 0

function Save-Log {
    [System.IO.File]::WriteAllText($LogFile, ($script:LogLines -join "`n") + "`n", $Utf8NoBom)
}
function Write-Log {
    param([string]$Message, [string]$Color = "Gray", [switch]$NoConsole)
    $script:LogLines.Add($Message)
    if (-not $NoConsole) { Write-Host $Message -ForegroundColor $Color }
}
function Write-Section {
    param([string]$Title, [string]$Comment = "")
    Write-Log ""
    Write-Log ("=" * 76) "Cyan"
    Write-Log ("## " + $Title) "Cyan"
    if ($Comment) { Write-Log ("#  " + $Comment) "DarkGray" }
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

Write-Log "# Лог автоматической проверки NANO-P02 (NIGHT/1 v0.6)" "White"
Write-Log ("# Дата/время : " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss zzz"))
Write-Log ("# Порт / Baud: " + $Port + " / " + $Baud + " 8N1")
Write-Log ("# FQBN       : " + $Fqbn)
Write-Log "# Примечание : физические токи и фронты Saleae Logic 2 этим скриптом не измеряются (NOT RUN)."

Write-Section "Шаг 0. Сборка и прошивка (arduino-cli)" "Фиксируем Flash/SRAM и версию CLI."
if ($SkipFlash) {
    Record-Skip "arduino-cli compile/upload" "-SkipFlash"
} else {
    $cliVer = (& arduino-cli version 2>&1 | Out-String).Trim()
    Write-Log ("# " + ($cliVer -replace "`r?`n", " | ")) "DarkGray"
    $compLines = & arduino-cli compile --fqbn $Fqbn $SketchDir 2>&1
    $compCode = $LASTEXITCODE
    foreach ($ln in $compLines) { Write-Log ("  " + ([string]$ln -replace '[A-Za-z]:\\Users\\[^\\]+\\', '%USERPROFILE%\')) }
    Record-Check "Компиляция arduino-cli" ($compCode -eq 0) ("exit code = " + $compCode)
    if ($compCode -ne 0) { Save-Log; throw "Ошибка компиляции." }

    $upLines = & arduino-cli upload -p $Port --fqbn $Fqbn $SketchDir 2>&1
    $upCode = $LASTEXITCODE
    foreach ($ln in $upLines) { Write-Log ("  " + ([string]$ln -replace '[A-Za-z]:\\Users\\[^\\]+\\', '%USERPROFILE%\')) }
    Record-Check "Загрузка на $Port" ($upCode -eq 0) ("exit code = " + $upCode)
    if ($upCode -ne 0) { Save-Log; throw "Ошибка загрузки." }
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

function Send-UartBreakWake {
    param([int]$BreakMs = 25, [int]$WaitMs = 600)
    Write-Log ("  > <UART_BREAK " + $BreakMs + "ms>") "White"
    $sp.BreakState = $true
    Start-Sleep -Milliseconds $BreakMs
    $sp.BreakState = $false
    return (Drain-Serial -DurationMs $WaitMs -StopRegex '^EV WAKE UART')
}

function Send-Cmd {
    param([string]$Cmd, [int]$WaitMs = 400, [string]$StopRegex = "")
    Write-Log ("  > " + $Cmd) "White"
    $sp.WriteLine($Cmd)
    return (Drain-Serial -DurationMs $WaitMs -StopRegex $StopRegex)
}

try {
    $sp.Open()

    Write-Section "Шаг 1. Старт NIGHT/1, PRR0/PRR1 (ATmega328PB) и реальные датчики"
    $boot = Drain-Serial -DurationMs 2800 -StopRegex '^REGS '
    $hasBanner = ($boot | Where-Object { $_ -eq "NIGHT/1" }).Count -gt 0
    Record-Check "Баннер NIGHT/1" $hasBanner ($(if ($hasBanner) { "получен" } else { "не найден" }))
    $stBoot = $boot | Where-Object { $_ -match '^STATE ' } | Select-Object -First 1
    Record-Check "Стартовый STATE (SMART, POL=AND)" ($stBoot -match '^STATE SMART .* POL=AND ') ([string]$stBoot)
    $rgBoot = $boot | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    Record-Check "Регистры 328PB (PRR1!=0, PCMSK2=0x04, ACSR=0x80, DIDR0=0x01)" (($rgBoot -match 'PRR1=0x[0-9A-Fa-f]{2}') -and ($rgBoot -notmatch 'PRR1=0x00') -and ($rgBoot -match 'PCMSK2=0x04') -and ($rgBoot -match 'ACSR=0x80') -and ($rgBoot -match 'DIDR0=0x01')) ([string]$rgBoot)

    $rtcResp = Send-Cmd "RTC GET" -WaitMs 400 -StopRegex '^RTC '
    $rtcLine = $rtcResp | Where-Object { $_ -match '^RTC ' } | Select-Object -First 1
    Record-Check "Опрос шины I2C (DS1307Z без зависания)" ($null -ne $rtcLine) ([string]$rtcLine)
    $senResp = Send-Cmd "SENSOR" -WaitMs 400 -StopRegex '^SENSOR '
    $senLine = $senResp | Where-Object { $_ -match '^SENSOR RAW=' } | Select-Object -First 1
    Record-Check "Команда SENSOR (калибровка LDR + RTC)" ($null -ne $senLine) ([string]$senLine)

    Write-Section "Шаг 2. Гистерезис датчика света (LDR) и политики AND/OR/LDR/RTC"
    $null = Send-Cmd "HOLD 25000" -WaitMs 300 -StopRegex '^STATE '
    $null = Send-Cmd "POLICY LDR" -WaitMs 300 -StopRegex '^STATE '
    $null = Send-Cmd "THRESH 300 450" -WaitMs 300 -StopRegex '^STATE '
    $r1 = Send-Cmd "SIM LDR 200" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "LDR 200 -> DARK=1" (($r1 -join " ") -match 'DARK=1 ') ([string]($r1 -join " | "))
    $r2 = Send-Cmd "SIM LDR 380" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "Гистерезис вверх: LDR 380 удерживает DARK=1" (($r2 -join " ") -match 'DARK=1 ') ([string]($r2 -join " | "))
    $r3 = Send-Cmd "SIM LDR 500" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "LDR 500 -> DARK=0" (($r3 -join " ") -match 'DARK=0 ') ([string]($r3 -join " | "))
    $r4 = Send-Cmd "SIM LDR 380" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "Гистерезис вниз: LDR 380 удерживает DARK=0" (($r4 -join " ") -match 'DARK=0 ') ([string]($r4 -join " | "))

    $null = Send-Cmd "WINDOW 22 6" -WaitMs 300 -StopRegex '^STATE '
    $null = Send-Cmd "SIM HOUR 23" -WaitMs 300 -StopRegex '^STATE '
    $null = Send-Cmd "SIM LDR 700" -WaitMs 300 -StopRegex '^STATE '
    $pOr  = Send-Cmd "POLICY OR"  -WaitMs 300 -StopRegex '^STATE '
    Record-Check "POLICY OR (23:00 + светло -> NIGHT=1)" (($pOr -join " ") -match 'NIGHT=1 ') ([string]($pOr -join " | "))
    $pAnd = Send-Cmd "POLICY AND" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "POLICY AND (23:00 + светло -> NIGHT=0)" (($pAnd -join " ") -match 'NIGHT=0 ') ([string]($pAnd -join " | "))
    $pAnd2 = Send-Cmd "SIM LDR 150" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "POLICY AND (23:00 + темно -> NIGHT=1)" (($pAnd2 -join " ") -match 'NIGHT=1 ') ([string]($pAnd2 -join " | "))

    Write-Section "Шаг 3. Сценарий «Ночь -> Пробуждение -> 2 цикла AUTO -> Возврат в ночь (без лишнего GREEN)»"
    $null = Send-Cmd "BASE 120" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "BLINK 0"  -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "CYCLES 2" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "MODE SMART" -WaitMs 300 -StopRegex '^STATE '
    $w1 = Send-Cmd "BTN" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "BTN переводит в WAKE_AUTO" (($w1 -join " ") -match 'WAKE_AUTO') ([string]($w1 -join " | "))
    $c1 = Drain-Serial -DurationMs 3500 -StopRegex '^EV CYCLES_DONE '
    $c1Text = $c1 -join "`n"
    $noExtraGreen = ($c1Text -notmatch 'EV CYCLE 2/2[^\n]*\nEV GREEN')
    Record-Check "После 2 циклов в ночи -> EV CYCLES_DONE NIGHT без лишней вспышки GREEN" (($c1Text -match 'EV CYCLES_DONE NIGHT') -and $noExtraGreen) ([string](($c1 | Where-Object { $_ -match 'CYCLES_DONE|CYCLE |GREEN' } | Select-Object -Last 4) -join " | "))

    Write-Section "Шаг 4. Сценарий «Ночь -> Пробуждение -> Наступил день -> Остаётся в DAY_AUTO»"
    $null = Drain-Serial -DurationMs 150
    $null = Send-Cmd "BTN" -WaitMs 300 -StopRegex '^STATE '
    $null = Send-Cmd "SIM LDR 800" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "SIM HOUR 12" -WaitMs 250 -StopRegex '^STATE '
    $c2 = Drain-Serial -DurationMs 3500 -StopRegex '^EV CYCLES_DONE '
    Record-Check "После 2 циклов днём -> EV CYCLES_DONE DAY (без ухода в сон)" (($c2 -join " ") -match 'EV CYCLES_DONE DAY') ([string](($c2 | Where-Object { $_ -match 'CYCLES_DONE|STATE ' } | Select-Object -Last 2) -join " | "))

    Write-Section "Шаг 5. Реальный сон SLEEP IDLE (аппаратный OC1A на D9, TIMSK1=0, без сброса WDT)"
    $null = Drain-Serial -DurationMs 150
    $null = Send-Cmd "SIM LDR 100" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "SIM HOUR 23" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "MODE SMART"  -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "SLEEP IDLE"  -WaitMs 250 -StopRegex '^STATE '
    $slIdle = Send-Cmd "SLEEP NOW" -WaitMs 1000 -StopRegex '^REGS '
    $idleRegs = $slIdle | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    Record-Check "IDLE: аппаратный OC1A (TCCR1A=0x40, TCCR1B=0x0C, OCR1A=0x7A11, TIMSK1=0x00, PCMSK2=0x04)" (
        ($idleRegs -match 'TCCR1A=0x40') -and ($idleRegs -match 'TCCR1B=0x0C') -and ($idleRegs -match 'OCR1A=0x7A11') -and ($idleRegs -match 'TIMSK1=0x00') -and ($idleRegs -match 'PCMSK2=0x04')
    ) ([string]$idleRegs)
    Start-Sleep -Milliseconds 1200
    $wkIdle = Send-Cmd "GET" -WaitMs 900 -StopRegex '^STATE '
    $idleOk = (($wkIdle -join " ") -match 'EV WAKE UART') -and (($wkIdle -join " ") -notmatch 'NIGHT/1') -and (($wkIdle -join " ") -match 'STATE SMART ')
    Record-Check "IDLE: пробуждение по UART без сброса МК + ответ STATE" $idleOk ([string]($wkIdle -join " | "))

    Write-Section "Шаг 6. Реальный сон SLEEP PWRDOWN (WDT 500 мс без сброса) + пробуждение по RX"
    $null = Send-Cmd "RESETCNT" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "SLEEP PWRDOWN" -WaitMs 250 -StopRegex '^STATE '
    $slPd = Send-Cmd "SLEEP NOW" -WaitMs 600 -StopRegex '^EV SLEEP_ENTER '
    Record-Check "PWRDOWN: вход в глубокий сон" (($slPd -join " ") -match 'EV SLEEP_ENTER PWRDOWN') ([string]($slPd -join " | "))
    Start-Sleep -Milliseconds 2200
    $wkPd1 = Send-UartBreakWake -BreakMs 25 -WaitMs 700
    Start-Sleep -Milliseconds 60
    $wkPd2 = Send-Cmd "GET" -WaitMs 500 -StopRegex '^STATE '
    $pdAll = ($wkPd1 + $wkPd2) -join " | "
    $wdtOk = ($pdAll -match 'WDT=([2-9]|[1-9]\d+)') -and ($pdAll -match 'EV WAKE UART') -and ($pdAll -notmatch 'NIGHT/1')
    Record-Check "PWRDOWN: WDT отработал без сброса (WDT >= 2) и МК проснулся по RX" $wdtOk ([string]$pdAll)

    Write-Section "Шаг 7. Негативные проверки парсера"
    foreach ($t in @(
        @{ Cmd = "CYCLES 0";    Exp = "ERR RANGE_1_10" },
        @{ Cmd = "THRESH 500 300"; Exp = "ERR THRESH" },
        @{ Cmd = "POLICY BAD";  Exp = "ERR POLICY" },
        @{ Cmd = "BADCMD";      Exp = "ERR COMMAND" }
    )) {
        $resp = Send-Cmd $t.Cmd -WaitMs 250 -StopRegex '^ERR '
        Record-Check ("Парсер: " + $t.Cmd) (($resp -join " ") -match [regex]::Escape($t.Exp)) ([string]($resp -join " | "))
    }

    Write-Section "Шаг 8. Живая проверка кнопки SW1 (пробуждение из реального сна + возврат в сон)"
    $null = Send-Cmd "SIM LDR OFF"  -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SIM HOUR OFF" -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "BASE 250"     -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "BLINK 0"      -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "CYCLES 2"     -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "MODE NIGHT"   -WaitMs 200 -StopRegex '^STATE '
    if ($SkipButton) {
        Record-Skip "Живое пробуждение SW1" "-SkipButton"
    } else {
        $null = Send-Cmd "SLEEP NOW" -WaitMs 400 -StopRegex '^EV SLEEP_ENTER '
        Write-Host ""
        Write-Host ">>> Плата спит (ровный меандр жёлтого 500/500 мс на D9). Нажмите SW1 — пойдут 2 цикла AUTO и чистый возврат в сон (15 с, Enter — выход)..." -ForegroundColor Yellow
        $btnEv = Drain-Serial -DurationMs 15000 -InteractiveKeys -StopRegex '^EV SLEEP_ENTER '
        $btnText = $btnEv -join " | "
        if ($btnText -match 'EV WAKE BTN') {
            $okBtn = ($btnText -match 'EV CYCLES_DONE NIGHT') -and ($btnText -match 'EV SLEEP_ENTER') -and ($btnText -notmatch 'NIGHT/1')
            Record-Check "SW1: пробуждение из сна -> 2 цикла -> возврат в сон (без сброса)" $okBtn ([string](($btnEv | Where-Object { $_ -match 'WAKE|CYCLE|SLEEP' } | Select-Object -First 8) -join " | "))
        } else {
            Record-Skip "SW1: пробуждение из сна" "нажатия не зафиксированы за 15 с"
        }
    }

    # Возвращаем в штатный режим SMART / POLICY AND (на светлом столе DAY_AUTO; закрыл RG1 -> NIGHT_SLEEP)
    $null = Send-UartBreakWake -BreakMs 25 -WaitMs 600
    Start-Sleep -Milliseconds 60
    $null = Send-Cmd "HOLD 5000"  -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "BASE 1000"  -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "BLINK 1"    -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "POLICY AND" -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "MODE SMART" -WaitMs 250 -StopRegex '^STATE '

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
$OutputEncoding = $prevOutEnc
if ($script:FailCount -gt 0) { exit 1 }
