#Requires -Version 5.1
<#
.SYNOPSIS
    Автоматический прогон проверок NANO_P03_ThermostatPID (протокол THERM/1, v0.4)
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
    if (Test-Path -LiteralPath (Join-Path $ScriptDir "NANO_P03_ThermostatPID.ino")) {
        $SketchDir = $ScriptDir
    } elseif (Test-Path -LiteralPath (Join-Path $ScriptDir "NANO_P03_ThermostatPID\NANO_P03_ThermostatPID.ino")) {
        $SketchDir = Join-Path $ScriptDir "NANO_P03_ThermostatPID"
    } else {
        throw "Не найден NANO_P03_ThermostatPID.ino рядом со скриптом."
    }
}
$SketchDir = (Resolve-Path -LiteralPath $SketchDir).Path

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$LogFile = Join-Path $ScriptDir ("p03_therm1_" + $stamp + ".log")
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$prevConsoleOut = [Console]::OutputEncoding
$prevOutEnc = $OutputEncoding
[Console]::OutputEncoding = $Utf8NoBom
$OutputEncoding = $Utf8NoBom
$script:LogLines = New-Object System.Collections.Generic.List[string]
$script:PassCount = 0
$script:FailCount = 0
$script:SkipCount = 0

function Save-Log { [System.IO.File]::WriteAllText($LogFile, ($script:LogLines -join "`n") + "`n", $Utf8NoBom) }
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

Write-Log "# Лог автоматической проверки NANO-P03 (THERM/1 v0.4)" "White"
Write-Log ("# Дата/время : " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss zzz"))
Write-Log ("# Порт / Baud: " + $Port + " / " + $Baud + " 8N1")
Write-Log ("# FQBN       : " + $Fqbn)

Write-Section "Шаг 0. Сборка и прошивка (arduino-cli)"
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

function Send-Cmd {
    param([string]$Cmd, [int]$WaitMs = 400, [string]$StopRegex = "")
    Write-Log ("  > " + $Cmd) "White"
    $sp.WriteLine($Cmd)
    return (Drain-Serial -DurationMs $WaitMs -StopRegex $StopRegex)
}

try {
    $sp.Open()

    Write-Section "Шаг 1. Старт THERM/1, 4 таймера ATmega328PB (T1/T2/T3/T4) и диагностика VCC/ADC8"
    $boot = Drain-Serial -DurationMs 2800 -StopRegex '^REGS '
    $hasBanner = ($boot | Where-Object { $_ -eq "THERM/1" }).Count -gt 0
    Record-Check "Баннер THERM/1" $hasBanner ($(if ($hasBanner) { "получен" } else { "не найден" }))
    $rgBoot = $boot | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    Record-Check "Регистры 328PB (T1 ICR=999, T3/T4 активны, DIDR0=0x02, ACSR=0x80)" (
        ($rgBoot -match 'ICR=999') -and ($rgBoot -match 'T3:0x0D/') -and ($rgBoot -match 'T4:0x0B/') -and ($rgBoot -match 'DIDR0=0x02') -and ($rgBoot -match 'ACSR=0x80')
    ) ([string]$rgBoot)

    $diag = Send-Cmd "DIAG" -WaitMs 500 -StopRegex '^DIAG '
    $diagLn = $diag | Where-Object { $_ -match '^DIAG VCC=' } | Select-Object -First 1
    $mcutOk = ($diagLn -match 'MCUT=(-?\d+\.\d+)C') -and ([double]$matches[1] -gt -10.0) -and ([double]$matches[1] -lt 85.0)
    Record-Check "Самодиагностика 328PB (VCC Bandgap + адекватный ADC8 -10..85°C + NTC)" (($null -ne $diagLn) -and $mcutOk) ([string]$diagLn)

    Write-Section "Шаг 2. Режим ONOFF (термостат) и все 4 топологии выходов (1H / 1C / 2HC / 2ST)"
    $null = Send-Cmd "EEPROM DEFAULTS" -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "DELAY 0 0 0 0"   -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "SENSOR SIM"      -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "OUTTYPE PWM"     -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "CTRL ONOFF"      -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "SP 35.0"         -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "HYST 1.0 1.0"    -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "DEADBAND 2.0"    -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "TOPOLOGY 2HC"    -WaitMs 250 -StopRegex '^STATE '

    $null = Send-Cmd "SIM TEMP 30.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $h1 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2HC ONOFF при 30.0°C (SP=35): OUT1=100, OUT2=0, ACT=1" (($h1 -join " ") -match 'OUT1=100\.0 OUT2=0\.0 P1=1000 P2=0 ACT=1') ([string]($h1 -join " | "))

    $null = Send-Cmd "SIM TEMP 35.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $db = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2HC мёртвая зона 35.0°C: OUT1=0, OUT2=0, ACT=0" (($db -join " ") -match 'OUT1=0\.0 OUT2=0\.0 P1=0 P2=0 ACT=0') ([string]($db -join " | "))

    $null = Send-Cmd "SIM TEMP 40.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $c1 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2HC ONOFF при 40.0°C: OUT1=0, OUT2=100 (охлаждение), ACT=1" (($c1 -join " ") -match 'OUT1=0\.0 OUT2=100\.0 P1=0 P2=1000 ACT=1') ([string]($c1 -join " | "))

    $null = Send-Cmd "TOPOLOGY 2ST" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "BOOST 5.0"    -WaitMs 250 -StopRegex '^OK '
    $null = Send-Cmd "SIM TEMP 28.0" -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $st2 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "2ST (2-ступ. нагрев) при 28.0°C: OUT1=100 и OUT2=100 (форсаж)" (($st2 -join " ") -match 'OUT1=100\.0 OUT2=100\.0 P1=1000 P2=1000 ACT=1') ([string]($st2 -join " | "))

    Write-Section "Шаг 3. Задержки защиты (START_DELAY / MIN_OFF / INTERLOCK)"
    $null = Send-Cmd "TOPOLOGY 2HC" -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "RUN 0"        -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "DELAY 2 0 0 0" -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SIM TEMP 25.0" -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "RUN 1"        -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 400
    $blk1 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "START_DELAY=2 с удерживает выход (P1=0, BLK=1)" (($blk1 -join " ") -match 'P1=0 .* BLK=1') ([string]($blk1 -join " | "))
    Start-Sleep -Milliseconds 2100
    $blk2 = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "После истечения START_DELAY=2 с выход включается (P1=1000, BLK=0)" (($blk2 -join " ") -match 'P1=1000 .* ACT=1 BLK=0') ([string]($blk2 -join " | "))
    $null = Send-Cmd "DELAY 0 0 0 0" -WaitMs 200 -StopRegex '^OK '

    Write-Section "Шаг 4. PID-регулятор + встроенная модель PLANT + аппаратный ШИМ Timer1"
    $null = Send-Cmd "TOPOLOGY 1H"     -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "OUTTYPE PWM"     -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "CTRL PID"        -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "PLANT 24 6 0.9 0.45" -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SENSOR PLANT"    -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "PID 15 0.8 2.0"  -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SP 40.0"         -WaitMs 200 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 1800
    $pidSt = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    $pidLine = $pidSt | Where-Object { $_ -match '^STATE RUN PID ' } | Select-Object -First 1
    $tempRose = ($pidLine -match 'TEMP=(\d+\.\d+)') -and ([double]$matches[1] -gt 26.0)
    Record-Check "PID на модели PLANT прогревает объект (> 26°C) и управляет PWM" $tempRose ([string]$pidLine)

    Write-Section "Шаг 5. Релейный AUTOTUNE (Острём–Хегглунд) на быстрой модели PLANT"
    $null = Send-Cmd "PLANT 24 2.5 1.2 0.5" -WaitMs 200 -StopRegex '^OK '
    $null = Send-Cmd "SENSOR PLANT"         -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SP 35.0"              -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "AUTOTUNE START 80 0.5" -WaitMs 400 -StopRegex '^EV ATUNE_START'
    $atEv = Drain-Serial -DurationMs 20000 -StopRegex '^EV ATUNE_DONE '
    $atDone = ($atEv -join " ") -match 'EV ATUNE_DONE Ku='
    Record-Check "AUTOTUNE завершил 3 цикла и рассчитал Ku, Tu, ZN и TL" $atDone ([string]($atEv | Where-Object { $_ -match 'ATUNE_DONE' } | Select-Object -First 1))
    if ($atDone) {
        $ap = Send-Cmd "AUTOTUNE APPLY TL" -WaitMs 300 -StopRegex '^OK ATUNE_APPLY'
        Record-Check "AUTOTUNE APPLY TL применил коэффициенты" (($ap -join " ") -match 'OK ATUNE_APPLY') ([string]($ap -join " | "))
    }

    Write-Section "Шаг 6. Таймер выдержки SOAK (Guaranteed Soak)"
    $null = Send-Cmd "SENSOR SIM"          -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SIM TEMP 45.0"       -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "PROG SOAK 45.0 2 1.0" -WaitMs 300 -StopRegex '^STATE '
    $skEv = Drain-Serial -DurationMs 3500 -StopRegex '^EV SOAK_DONE '
    Record-Check "SOAK: вход в коридор -> выдержка 2 с -> EV SOAK_DONE + STOP" (($skEv -join " ") -match 'EV SOAK_DONE') ([string]($skEv -join " | "))

    Write-Section "Шаг 7. Аварии (обрыв датчика, перегрев) и квитирование ACK"
    $null = Send-Cmd "RUN 1" -WaitMs 200 -StopRegex '^STATE '
    $null = Send-Cmd "SIM FAULT OPEN" -WaitMs 200 -StopRegex '^OK '
    $fl1 = Drain-Serial -DurationMs 600 -StopRegex '^EV FAULT OPEN'
    $flSt = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "Авария OPEN: EV FAULT OPEN и сброс выходов в 0" ((($fl1 -join " ") -match 'EV FAULT OPEN') -and (($flSt -join " ") -match 'FLT=OPEN .* P1=0 P2=0 ACT=0')) ([string]($flSt -join " | "))
    $ack = Send-Cmd "ACK" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "ACK сбрасывает FLT=NONE" (($ack -join " ") -match 'FLT=NONE') ([string]($ack -join " | "))

    Write-Section "Шаг 8. Сохранение и проверка CRC8 в EEPROM + негативный парсер"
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

    Write-Section "Шаг 9. Живая проверка кнопки SW1 (RUN/STOP) и реального NTC (A1)"
    $null = Send-Cmd "SENSOR NTC" -WaitMs 250 -StopRegex '^STATE '
    Start-Sleep -Milliseconds 350
    $ntcSt = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    Record-Check "Реальный датчик NTC (A1): чтение без зависания" (($ntcSt -join " ") -match 'SRC=NTC ') ([string]($ntcSt -join " | "))

    if ($SkipButton) {
        Record-Skip "Живая кнопка SW1" "-SkipButton"
    } else {
        Write-Host ""
        Write-Host ">>> Нажмите физическую кнопку SW1 на стенде (10 с, Enter — пропустить)..." -ForegroundColor Yellow
        $btnEv = Drain-Serial -DurationMs 10000 -InteractiveKeys -StopRegex '^EV BTN_'
        if (($btnEv -join " ") -match 'EV BTN_') {
            Record-Check "SW1: живое переключение RUN/STOP (или ACK)" $true ([string]($btnEv -join " | "))
        } else {
            Record-Skip "SW1: живое переключение" "нажатия не зафиксированы за 10 с"
        }
    }

    $null = Send-Cmd "RUN 0" -WaitMs 250 -StopRegex '^STATE '

} finally {
    if ($sp.IsOpen) {
        try { $null = Send-Cmd "RUN 0" -WaitMs 250 -StopRegex '^STATE ' } catch { Write-Warning "STOP not confirmed; check outputs" }
        $sp.Close()
    }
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
