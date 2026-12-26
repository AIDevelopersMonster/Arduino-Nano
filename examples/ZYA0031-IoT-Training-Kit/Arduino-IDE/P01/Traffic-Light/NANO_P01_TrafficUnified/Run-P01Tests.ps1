#Requires -Version 5.1
<#
.SYNOPSIS
    Автоматический прогон проверок скетча NANO_P01_TrafficUnified (протокол TRAFFIC/2)
    с сохранением подробного .log-файла и русских комментариев рядом со скриптом.

.DESCRIPTION
    По умолчанию: собирает и прошивает скетч через arduino-cli (фиксирует Flash/SRAM),
    открывает COM-порт (115200 8N1), проверяет регистры Timer1/Timer2/INT0,
    соотношения ENGINE TICK и ENGINE DIRECT, предел 4194 мс, автономность STALL 3000,
    режимы NIGHT/FAULT/MANUAL, граничные ошибки UART-парсера и (опционально) кнопку SW1.
    Аппаратные фронты Saleae Logic 2 (D2/D4/D7/D8) скриптом НЕ измеряются (NOT RUN).

    КАК ЗАПУСКАТЬ (скрипт можно положить прямо в папку с .ino или на уровень выше):
    1. Перед запуском закройте Serial Monitor, arduino-cli monitor и любой GUI,
       занимающий COM-порт Nano.
    2. Проще всего: двойной клик по Run-P01Tests.cmd (сам выберет pwsh 7 или
       Windows PowerShell 5.1, спросит COM-порт и не закроет окно после завершения).
       Флаги также можно передавать прямо в .cmd:
         Run-P01Tests.cmd -Port COM4
         Run-P01Tests.cmd -Port COM4 -SkipFlash -SkipButton
    3. Из PowerShell 7 (pwsh) в папке со скриптом:
         pwsh -NoProfile -ExecutionPolicy Bypass -File .\Run-P01Tests.ps1 -Port COM4
    4. Из Windows PowerShell 5.1:
         powershell -NoProfile -ExecutionPolicy Bypass -File .\Run-P01Tests.ps1 -Port COM4
    5. Если файл заблокирован Windows после скачивания/распаковки:
         Unblock-File .\Run-P01Tests.ps1, .\Run-P01Tests.cmd

    РЕЗУЛЬТАТ:
      Рядом со скриптом создаётся p01_traffic2_YYYYMMDD_HHmmss.log (UTF-8 без BOM)
      со всеми командами, ответами MCU и сводкой PASS / FAIL / SKIP.
      Наличие .ps1, .cmd и .log в папке скетча на сборку Arduino CLI/IDE не влияет.

    БЫСТРАЯ ДИАГНОСТИКА:
      - "arduino-cli не найден в PATH" — добавьте папку arduino-cli в PATH или
        запустите с ключом -SkipFlash для проверки уже прошитой платы.
      - "Не удалось открыть COMx" — закройте монитор порта или проверьте номер порта.
      - "File cannot be loaded / execution policy" — запускайте с -ExecutionPolicy Bypass
        или через Run-P01Tests.cmd.

.PARAMETER Port
    COM-порт Arduino Nano (например, COM4 или просто 4 — приведётся к COM4).
    Если не указан, скрипт покажет список и запросит ввод (при одном порте — Enter).

.PARAMETER Baud
    Скорость UART (по умолчанию 115200).

.PARAMETER Fqbn
    Профиль сборки MiniCore для ATmega328PB (16 МГц, Urboot UART0, 115200).

.PARAMETER SketchDir
    Путь к папке скетча с NANO_P01_TrafficUnified.ino. По умолчанию ищется
    рядом со скриптом или в подпапке NANO_P01_TrafficUnified\.

.PARAMETER SkipFlash
    Пропустить компиляцию и загрузку через arduino-cli (проверить уже прошитую плату).

.PARAMETER SkipButton
    Пропустить интерактивное 12-секундное ожидание нажатий кнопки SW1.

.EXAMPLE
    .\Run-P01Tests.cmd
    Двойной клик или запуск без параметров: сборка, прошивка, тесты и проверка SW1.

.EXAMPLE
    pwsh -NoProfile -ExecutionPolicy Bypass -File .\Run-P01Tests.ps1 -Port COM4
    Полный прогон на порту COM4 из PowerShell 7.

.EXAMPLE
    .\Run-P01Tests.cmd -Port COM4 -SkipFlash -SkipButton
    Только автоматические UART-тесты уже прошитой платы без ожидания кнопки.

.NOTES
    Для встроенной справки: Get-Help .\Run-P01Tests.ps1 -Full
    Переносимый скрипт: личные абсолютные пути не используются; пути вида
    C:\Users\<name>\ в выводе arduino-cli заменяются в логе на %USERPROFILE%\.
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

# --- Настройка путей (без абсолютных личных путей) ---
$ScriptDir = if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $PSScriptRoot } else { $PWD.Path }

if ([string]::IsNullOrWhiteSpace($SketchDir)) {
    if (Test-Path -LiteralPath (Join-Path $ScriptDir "NANO_P01_TrafficUnified.ino")) {
        $SketchDir = $ScriptDir
    } elseif (Test-Path -LiteralPath (Join-Path $ScriptDir "NANO_P01_TrafficUnified\NANO_P01_TrafficUnified.ino")) {
        $SketchDir = Join-Path $ScriptDir "NANO_P01_TrafficUnified"
    } else {
        throw "Не найден файл NANO_P01_TrafficUnified.ino рядом со скриптом. Передайте -SketchDir <путь>."
    }
}
$SketchDir = (Resolve-Path -LiteralPath $SketchDir).Path
$SketchName = Split-Path -Path $SketchDir -Leaf

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$LogFile = Join-Path $ScriptDir ("p01_traffic2_" + $stamp + ".log")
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
    $text = ($script:LogLines -join "`n") + "`n"
    [System.IO.File]::WriteAllText($LogFile, $text, $Utf8NoBom)
}

function Write-Log {
    param(
        [string]$Message,
        [string]$Color = "Gray",
        [switch]$NoConsole
    )
    $script:LogLines.Add($Message)
    if (-not $NoConsole) {
        Write-Host $Message -ForegroundColor $Color
    }
}

function Write-Section {
    param([string]$Title, [string]$Comment = "")
    Write-Log ""
    Write-Log ("=" * 76) "Cyan"
    Write-Log ("## " + $Title) "Cyan"
    if (-not [string]::IsNullOrWhiteSpace($Comment)) {
        Write-Log ("#  " + $Comment) "DarkGray"
    }
    Write-Log ("=" * 76) "Cyan"
}

function Record-Check {
    param(
        [string]$Name,
        [bool]$Ok,
        [string]$Detail
    )
    if ($Ok) {
        $script:PassCount++
        Write-Log ("[PASS] " + $Name + " — " + $Detail) "Green"
    } else {
        $script:FailCount++
        Write-Log ("[FAIL] " + $Name + " — " + $Detail) "Red"
    }
}

function Record-Skip {
    param([string]$Name, [string]$Reason)
    $script:SkipCount++
    Write-Log ("[SKIP] " + $Name + " — " + $Reason) "Yellow"
}

# --- Выбор COM-порта ---
if ([string]::IsNullOrWhiteSpace($Port)) {
    $ports = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique)
    if ($ports.Count -eq 1) {
        $ans = Read-Host ("COM port [Enter = " + $ports[0] + "]")
        $Port = if ([string]::IsNullOrWhiteSpace($ans)) { $ports[0] } else { $ans.Trim() }
    } elseif ($ports.Count -gt 1) {
        Write-Host ("Доступные порты: " + ($ports -join ", ")) -ForegroundColor Cyan
        $Port = (Read-Host "Введите номер или имя COM-порта Nano (например 4 или COM4)").Trim()
    } else {
        [Console]::OutputEncoding = $prevConsoleOut
        $OutputEncoding = $prevOutEnc
        throw "COM-порты не обнаружены. Подключите Arduino Nano по USB."
    }
}
$Port = $Port.Trim()
if ([string]::IsNullOrWhiteSpace($Port)) {
    [Console]::OutputEncoding = $prevConsoleOut
    $OutputEncoding = $prevOutEnc
    throw "Не указан COM-порт."
}
$rawPortInput = $Port
if ($Port -match '^\d+$') {
    $Port = "COM" + $Port
} elseif ($Port -match '^(?i)com(\d+)$') {
    $Port = "COM" + $matches[1]
}
$detectedPorts = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique)

# --- Заголовок лога ---
Write-Log "# Лог автоматической проверки NANO-P01 (TRAFFIC/2)" "White"
Write-Log ("# Дата/время   : " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss zzz"))
Write-Log ("# PowerShell   : " + $PSVersionTable.PSVersion)
Write-Log ("# Скетч        : " + $SketchName)
Write-Log ("# Порт / Baud  : " + $Port + " / " + $Baud + " 8N1")
if ($rawPortInput -ne $Port) {
    Write-Log ("# Нормализация порта: '" + $rawPortInput + "' -> '" + $Port + "'") "DarkGray"
}
if ($detectedPorts.Count -gt 0 -and ($detectedPorts -notcontains $Port)) {
    Write-Log ("[WARN] Порт " + $Port + " отсутствует в списке SerialPort: " + ($detectedPorts -join ", ")) "Yellow"
}
Write-Log ("# FQBN         : " + $Fqbn)
Write-Log ("# Флаг -SkipFlash  : " + [bool]$SkipFlash)
Write-Log ("# Флаг -SkipButton : " + [bool]$SkipButton)
Write-Log "# Примечание   : физические фронты Saleae Logic 2 (D2/D4/D7/D8) этим скриптом не измеряются (NOT RUN)."
Write-Log ("# Файл лога    : " + (Split-Path -Path $LogFile -Leaf))

# --- Шаг 0: Сборка и прошивка ---
Write-Section "Шаг 0. Инструменты, сборка и прошивка (arduino-cli)" "Фиксируем версию CLI и точные значения Flash/SRAM в журнале."

if ($SkipFlash) {
    Record-Skip "arduino-cli compile/upload" "указан флаг -SkipFlash"
} else {
    if (-not (Get-Command arduino-cli -ErrorAction SilentlyContinue)) {
        Save-Log
        [Console]::OutputEncoding = $prevConsoleOut
        $OutputEncoding = $prevOutEnc
        throw "arduino-cli не найден в PATH. Укажите -SkipFlash для теста уже прошитой платы или добавьте arduino-cli в PATH."
    }
    $cliVer = (& arduino-cli version 2>&1 | Out-String).Trim()
    Write-Log ("# " + ($cliVer -replace "`r?`n", " | ")) "DarkGray"

    Write-Log ">> arduino-cli compile --fqbn <FQBN> ." "White"
    $compLines = & arduino-cli compile --fqbn $Fqbn $SketchDir 2>&1
    $compCode = $LASTEXITCODE
    foreach ($ln in $compLines) {
        $s = [string]$ln
        # Не тащим личный путь пользователя из сообщений об .eep в итоговый лог.
        $s = $s -replace '[A-Za-z]:\\Users\\[^\\]+\\', '%USERPROFILE%\'
        Write-Log ("  " + $s)
    }
    Record-Check "Компиляция arduino-cli" ($compCode -eq 0) ("exit code = " + $compCode)
    if ($compCode -ne 0) {
        Save-Log
        [Console]::OutputEncoding = $prevConsoleOut
        $OutputEncoding = $prevOutEnc
        throw "Сборка завершилась с ошибкой. Лог сохранён: $LogFile"
    }

    Write-Log (">> arduino-cli upload -p " + $Port + " --fqbn <FQBN> .") "White"
    $upLines = & arduino-cli upload -p $Port --fqbn $Fqbn $SketchDir 2>&1
    $upCode = $LASTEXITCODE
    foreach ($ln in $upLines) {
        $s = [string]$ln
        $s = $s -replace '[A-Za-z]:\\Users\\[^\\]+\\', '%USERPROFILE%\'
        Write-Log ("  " + $s)
    }
    Record-Check "Загрузка на $Port" ($upCode -eq 0) ("exit code = " + $upCode)
    if ($upCode -ne 0) {
        Save-Log
        [Console]::OutputEncoding = $prevConsoleOut
        $OutputEncoding = $prevOutEnc
        throw "Загрузка завершилась с ошибкой (закройте Serial Monitor/GUI, держащие $Port). Лог сохранён: $LogFile"
    }

    Start-Sleep -Milliseconds 500
}

# --- Функции работы с последовательным портом ---
$sp = New-Object System.IO.Ports.SerialPort
$sp.PortName     = $Port
$sp.BaudRate     = $Baud
$sp.Parity       = [System.IO.Ports.Parity]::None
$sp.DataBits     = 8
$sp.StopBits     = [System.IO.Ports.StopBits]::One
$sp.Handshake    = [System.IO.Ports.Handshake]::None
$sp.NewLine      = "`n"
$sp.Encoding     = [System.Text.Encoding]::ASCII
$sp.ReadTimeout  = 200
$sp.WriteTimeout = 1000
$sp.DtrEnable    = $true
$sp.RtsEnable    = $true

function Drain-Serial {
    param(
        [int]$DurationMs = 500,
        [string]$StopRegex = "",
        [switch]$InteractiveKeys,
        [switch]$Quiet
    )
    $list = New-Object System.Collections.Generic.List[string]
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $DurationMs) {
        if ($InteractiveKeys) {
            try {
                if ([Console]::KeyAvailable) {
                    $k = [Console]::ReadKey($true)
                    if ($k.Key -eq [ConsoleKey]::Enter) { break }
                }
            } catch { }
        }
        try {
            $raw = $sp.ReadLine()
            $line = $raw.TrimEnd("`r", "`n")
            if ($line.Length -gt 0) {
                $list.Add($line)
                if (-not $Quiet) {
                    Write-Log ("  < " + $line)
                }
                if (-not [string]::IsNullOrEmpty($StopRegex) -and ($line -match $StopRegex)) {
                    break
                }
            }
        } catch [System.TimeoutException] {
            continue
        }
    }
    return $list
}

function Send-Cmd {
    param(
        [string]$Cmd,
        [int]$WaitMs = 350,
        [string]$StopRegex = "",
        [string]$DisplayLabel = ""
    )
    $label = if ([string]::IsNullOrEmpty($DisplayLabel)) { $Cmd } else { $DisplayLabel }
    Write-Log ("  > " + $label) "White"
    $sp.WriteLine($Cmd)
    return (Drain-Serial -DurationMs $WaitMs -StopRegex $StopRegex)
}

function Parse-EvLines {
    param([string[]]$Lines)
    $items = New-Object System.Collections.Generic.List[object]
    foreach ($ln in $Lines) {
        if ($ln -match '^EV\s+(\S+)\s+([01]{3})\s+STEP=(\d+)/(\d+)\s+OCR1A=(\d+)\s+T=(\d+)$') {
            $items.Add([PSCustomObject]@{
                Phase  = $matches[1]
                Bits   = $matches[2]
                Step   = [int]$matches[3]
                Target = [int]$matches[4]
                Ocr    = [int]$matches[5]
                T      = [int64]$matches[6]
            })
        }
    }
    return $items
}

function Check-EvDuration {
    param(
        [object[]]$Events,
        [string]$FromPhase,
        [int]$ExpectedMs,
        [int]$TolMs = 3,
        [int]$ExpectedOcr = -1,
        [string]$Label = ""
    )
    $found = $null
    for ($i = 0; $i -lt ($Events.Count - 1); $i++) {
        if ($Events[$i].Phase -eq $FromPhase) {
            $dt = $Events[$i + 1].T - $Events[$i].T
            $ocrOk = ($ExpectedOcr -lt 0) -or ($Events[$i].Ocr -eq $ExpectedOcr)
            $found = [PSCustomObject]@{ Dt = $dt; Ocr = $Events[$i].Ocr; Next = $Events[$i + 1].Phase; OcrOk = $ocrOk }
            if ([Math]::Abs($dt - $ExpectedMs) -le $TolMs -and $ocrOk) { break }
        }
    }
    $checkName = if ($Label) { $Label } else { "Длительность $FromPhase" }
    if ($null -eq $found) {
        Record-Check $checkName $false ("фаза " + $FromPhase + " с последующим переходом не зафиксирована")
        return
    }
    $ok = ([Math]::Abs($found.Dt - $ExpectedMs) -le $TolMs) -and $found.OcrOk
    $det = "dt=" + $found.Dt + " мс (ожид. " + $ExpectedMs + " +/-" + $TolMs + "), OCR1A=" + $found.Ocr
    if ($ExpectedOcr -ge 0) { $det += " (ожид. " + $ExpectedOcr + ")" }
    $det += " -> " + $found.Next
    Record-Check $checkName $ok $det
}

try {
    try {
        $sp.Open()
    } catch {
        Save-Log
        [Console]::OutputEncoding = $prevConsoleOut
        $OutputEncoding = $prevOutEnc
        throw ("Не удалось открыть " + $Port + ". Закройте Serial Monitor/GUI, использующие этот порт. Детали: " + $_.Exception.Message)
    }

    # --- Шаг 1: Сброс и проверка стартового баннера + REGS ---
    Write-Section "Шаг 1. Старт TRAFFIC/2 и проверка регистров после сброса" "Проверяем баннер, конфигурацию Timer1 (/256 CTC), Timer2 (/64 OCR2A=249 = 1.000 мс) и INT0 (FALLING)."
    $bootLines = Drain-Serial -DurationMs 2800 -StopRegex '^REGS '
    if (-not ($bootLines | Where-Object { $_ -eq "TRAFFIC/2" })) {
        Write-Log "# Баннер не получен при открытии — выполняем явный импульс DTR." "Yellow"
        $sp.DtrEnable = $false
        Start-Sleep -Milliseconds 120
        $sp.DtrEnable = $true
        $bootLines = Drain-Serial -DurationMs 2500 -StopRegex '^REGS '
    }
    # Дочитываем возможный стартовый EV GREEN
    $extraBoot = Drain-Serial -DurationMs 250
    $allBoot = @($bootLines) + @($extraBoot)

    $hasBanner = ($allBoot | Where-Object { $_ -eq "TRAFFIC/2" }).Count -gt 0
    Record-Check "Баннер TRAFFIC/2" $hasBanner ($(if ($hasBanner) { "получен" } else { "не найден" }))

    $stateBoot = $allBoot | Where-Object { $_ -match '^STATE ' } | Select-Object -First 1
    Record-Check "Стартовый STATE (TICK AUTO GREEN)" ($stateBoot -match '^STATE TICK AUTO GREEN 001 .* R=4:2:2:1 BLINK=3x400 IRQ ') ([string]$stateBoot)

    $regsBoot = $allBoot | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    $regsOk = ($regsBoot -match 'TCCR1A=0x00 TCCR1B=0x0C .* OCR1A=0xF423 TIMSK1=0x02') -and
              ($regsBoot -match 'TCCR2A=0x02 TCCR2B=0x04 OCR2A=249 TIMSK2=0x02') -and
              ($regsBoot -match 'EICRA=0x02 EIMSK=0x01')
    Record-Check "Регистры старта (Timer1/Timer2/INT0)" $regsOk ([string]$regsBoot)
    if ($regsBoot -match 'TIFR2=0x04') {
        Write-Log "# Примечание: TIFR2=0x04 = флаг OCF2B (OCR2B=0 после сброса совпал с TCNT2=0 при старте). Безвредно (OCIE2B=0)." "DarkGray"
    }

    # --- Шаг 2: ENGINE TICK + BASE 250 + RATIO 4:2:2:1 + BLINK 1 3 400 + TRACE 1 ---
    Write-Section "Шаг 2. ENGINE TICK — пропорция 4:2:2:1, GREEN_BLINK и трассировка счётчика" "Timer1 CTC /256 (OCR1A=15624 для 250 мс и 24999 для мигания 400 мс). Полный цикл = 4650 мс."
    $null = Send-Cmd "BASE 250" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "BLINK 1 3 400" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "TRACE 1" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $s2a = Send-Cmd "RATIO 4 2 2 1" -WaitMs 250 -StopRegex '^EV GREEN '
    $s2b = Drain-Serial -DurationMs 5200
    $s2All = @($s2a) + @($s2b)
    $ev2 = Parse-EvLines $s2All
    $tickLines = @($s2All | Where-Object { $_ -match '^TICK ' })
    Record-Check "Трассировка TICK cur/tgt" ($tickLines.Count -ge 4) ("получено строк TICK: " + $tickLines.Count)
    Check-EvDuration -Events $ev2 -FromPhase "GREEN" -ExpectedMs 1000 -ExpectedOcr 15624 -Label "TICK 4:2:2:1 — GREEN"
    Check-EvDuration -Events $ev2 -FromPhase "YELLOW" -ExpectedMs 500 -ExpectedOcr 15624 -Label "TICK 4:2:2:1 — YELLOW"
    Check-EvDuration -Events $ev2 -FromPhase "RED" -ExpectedMs 500 -ExpectedOcr 15624 -Label "TICK 4:2:2:1 — RED"
    Check-EvDuration -Events $ev2 -FromPhase "RED_YELLOW" -ExpectedMs 250 -ExpectedOcr 15624 -Label "TICK 4:2:2:1 — RED_YELLOW"
    $blinkEvs = @($ev2 | Where-Object { $_.Phase -eq "GREEN_BLINK" })
    $blinkOk = ($blinkEvs.Count -ge 6) -and ($blinkEvs[0].Ocr -eq 24999)
    Record-Check "TICK GREEN_BLINK (6 шагов, OCR1A=24999)" $blinkOk ("событий GREEN_BLINK=" + $blinkEvs.Count)
    $null = Send-Cmd "TRACE 0" -WaitMs 200 -StopRegex '^(STATE|ERR) '

    # --- Шаг 3: ENGINE TICK — обратное соотношение 2:1:4:1 (BLINK 0) ---
    Write-Section "Шаг 3. ENGINE TICK — обратное соотношение 2:1:4:1 (BLINK 0)" "Красный в 2 раза длиннее зелёного: G=500, Y=250, R=1000, RY=250 мс (цикл 2000 мс)."
    $null = Send-Cmd "BLINK 0" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $s3a = Send-Cmd "RATIO 2 1 4 1" -WaitMs 250 -StopRegex '^EV GREEN '
    $s3b = Drain-Serial -DurationMs 2500
    $ev3 = Parse-EvLines (@($s3a) + @($s3b))
    Check-EvDuration -Events $ev3 -FromPhase "GREEN" -ExpectedMs 500 -ExpectedOcr 15624 -Label "TICK 2:1:4:1 — GREEN"
    Check-EvDuration -Events $ev3 -FromPhase "YELLOW" -ExpectedMs 250 -ExpectedOcr 15624 -Label "TICK 2:1:4:1 — YELLOW"
    Check-EvDuration -Events $ev3 -FromPhase "RED" -ExpectedMs 1000 -ExpectedOcr 15624 -Label "TICK 2:1:4:1 — RED"
    Check-EvDuration -Events $ev3 -FromPhase "RED_YELLOW" -ExpectedMs 250 -ExpectedOcr 15624 -Label "TICK 2:1:4:1 — RED_YELLOW"

    # --- Шаг 4: ENGINE DIRECT — динамический OCR1A без счётчика ---
    Write-Section "Шаг 4. ENGINE DIRECT — динамический OCR1A без счётчика (/1024, TCCR1B=0x0D)" "Ожидаем STEP=0/1 и смену OCR1A по фазам: G=7812 (500.032 мс), Y=3905 (249.984 мс), R=15624 (1000 мс), RY=3905."
    $s4a = Send-Cmd "ENGINE DIRECT" -WaitMs 250 -StopRegex '^EV GREEN '
    $s4r = Send-Cmd "REGS" -WaitMs 250 -StopRegex '^REGS '
    $s4b = Drain-Serial -DurationMs 2500
    $regs4 = $s4r | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    Record-Check "ENGINE DIRECT: TCCR1B=0x0D (/1024 CTC)" ($regs4 -match 'TCCR1B=0x0D') ([string]$regs4)

    $ev4 = Parse-EvLines (@($s4a) + @($s4r) + @($s4b))
    $allStep1 = ($ev4.Count -ge 4) -and (@($ev4 | Where-Object { $_.Target -ne 1 }).Count -eq 0)
    Record-Check "ENGINE DIRECT: отсутствие субсчётчика (TGT=1)" $allStep1 ("проверено событий EV: " + $ev4.Count)
    Check-EvDuration -Events $ev4 -FromPhase "GREEN" -ExpectedMs 500 -ExpectedOcr 7812 -Label "DIRECT 2:1:4:1 — GREEN"
    Check-EvDuration -Events $ev4 -FromPhase "YELLOW" -ExpectedMs 250 -ExpectedOcr 3905 -Label "DIRECT 2:1:4:1 — YELLOW"
    Check-EvDuration -Events $ev4 -FromPhase "RED" -ExpectedMs 1000 -ExpectedOcr 15624 -Label "DIRECT 2:1:4:1 — RED"
    Check-EvDuration -Events $ev4 -FromPhase "RED_YELLOW" -ExpectedMs 250 -ExpectedOcr 3905 -Label "DIRECT 2:1:4:1 — RED_YELLOW"

    # --- Шаг 5: Защита предела ENGINE DIRECT (<= 4194 мс) ---
    Write-Section "Шаг 5. Защита 16-битного предела ENGINE DIRECT (<= 4194 мс)" "При BASE=1000 (валидный максимум 4000 мс) попытка задать RATIO 8 4 4 2 (8000 мс) должна быть отклонена."
    $b1000 = Send-Cmd "BASE 1000" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $b1000Ok = ($b1000 | Where-Object { $_ -match '^STATE DIRECT .* BASE=1000 ' }).Count -gt 0
    Record-Check "DIRECT BASE 1000 при R=2:1:4:1 (макс. 4000 мс)" $b1000Ok "принято без ошибки"

    $rOver = Send-Cmd "RATIO 8 4 4 2" -WaitMs 250 -StopRegex '^(ERR|STATE) '
    $overOk = ($rOver | Where-Object { $_ -eq "ERR RANGE_OR_DIRECT_MAX_4194MS" }).Count -gt 0
    Record-Check "DIRECT защита от переполнения (8000 мс)" $overOk ([string]($rOver -join " | "))

    # --- Шаг 6: Автономность Timer1/Timer2 при STALL 3000 ---
    Write-Section "Шаг 6. Автономность при блокировке CPU (STALL 3000)" "BASE=250, RATIO=4:2:2:1, BLINK=0 (цикл 2250 мс). Замирает только loop(); прерывания Timer1/Timer2 продолжают работать."
    $null = Send-Cmd "BASE 250" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "RATIO 4 2 2 1" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $null = Drain-Serial -DurationMs 150
    $stLines = Send-Cmd "STALL 3000" -WaitMs 5000 -StopRegex '^STALL END$'
    $stAfter = Drain-Serial -DurationMs 600
    $stGet = Send-Cmd "GET" -WaitMs 300 -StopRegex '^STATE '
    $evStall = Parse-EvLines $stAfter
    $hasBegin = ($stLines | Where-Object { $_ -eq "STALL BEGIN 3000" }).Count -gt 0
    $hasEnd   = ($stLines | Where-Object { $_ -eq "STALL END" }).Count -gt 0
    Record-Check "STALL 3000 выполнен (BEGIN/END)" ($hasBegin -and $hasEnd) ("BEGIN=" + $hasBegin + ", END=" + $hasEnd)
    $stState = $stGet | Where-Object { $_ -match '^STATE ' } | Select-Object -First 1
    $dropZero = ($stState -match 'DROP=0 ')
    Record-Check "Буфер событий после STALL (EV >= 4 и DROP=0)" (($evStall.Count -ge 4) -and $dropZero) ("EV=" + $evStall.Count + ", STATE=" + $stState)

    # --- Шаг 7: Режимы NIGHT, FAULT, MANUAL + NEXT + BTN ---
    Write-Section "Шаг 7. Режимы NIGHT, FAULT, MANUAL, команды NEXT и BTN" "Возврат в ENGINE TICK для проверки точных OCR1A NIGHT (31249 = 500 мс), FAULT (15624 = 250 мс) и останова Timer1 в MANUAL (TCCR1B=0x00)."
    $null = Send-Cmd "ENGINE TICK" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $n1 = Send-Cmd "MODE NIGHT" -WaitMs 250 -StopRegex '^EV NIGHT_ON '
    $n2 = Drain-Serial -DurationMs 1200
    $evN = Parse-EvLines (@($n1) + @($n2))
    Check-EvDuration -Events $evN -FromPhase "NIGHT_ON" -ExpectedMs 500 -ExpectedOcr 31249 -Label "NIGHT полупериод (ON -> OFF)"

    $f1 = Send-Cmd "MODE FAULT" -WaitMs 250 -StopRegex '^EV FAULT_ON '
    $f2 = Drain-Serial -DurationMs 750
    $evF = Parse-EvLines (@($f1) + @($f2))
    Check-EvDuration -Events $evF -FromPhase "FAULT_ON" -ExpectedMs 250 -ExpectedOcr 15624 -Label "FAULT полупериод (ON -> OFF)"

    $m1 = Send-Cmd "MODE MANUAL" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $mr = Send-Cmd "REGS" -WaitMs 250 -StopRegex '^REGS '
    $regsM = $mr | Where-Object { $_ -match '^REGS ' } | Select-Object -First 1
    Record-Check "MANUAL: Timer1 остановлен (TCCR1B=0x00)" ($regsM -match 'TCCR1B=0x00') ([string]$regsM)
    $nx1 = Send-Cmd "NEXT" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $nxOk = ($nx1 | Where-Object { $_ -match '^STATE .* MANUAL RED_YELLOW ' }).Count -gt 0
    Record-Check "MANUAL: NEXT переводит RED -> RED_YELLOW" $nxOk ([string]($nx1 | Where-Object { $_ -match '^STATE ' } | Select-Object -First 1))
    $btnCmd = Send-Cmd "BTN" -WaitMs 250 -StopRegex '^(STATE|ERR) '
    $btnOk = (($btnCmd | Where-Object { $_ -match '^BTN ACC ' }).Count -gt 0) -and
             (($btnCmd | Where-Object { $_ -match '^STATE .* MANUAL GREEN ' }).Count -gt 0)
    Record-Check "MANUAL: программный BTN переводит RED_YELLOW -> GREEN" $btnOk ([string]($btnCmd | Where-Object { $_ -match '^STATE ' } | Select-Object -First 1))

    # --- Шаг 8: Граничные и ошибочные команды UART ---
    Write-Section "Шаг 8. Граничные условия и защита UART-парсера" "Проверяем, что некорректный ввод возвращает ожидаемый ERR и не ломает автомат."
    $errTests = @(
        @{ Cmd = "BASE 5";          Exp = "ERR RANGE_10_1000"; Label = "BASE ниже минимума" },
        @{ Cmd = "RATIO 0 1 1 1";   Exp = "ERR RANGE_1_255";   Label = "RATIO с нулём" },
        @{ Cmd = "MODE XYZ";        Exp = "ERR MODE";          Label = "Неизвестный MODE" },
        @{ Cmd = "INPUT XYZ";       Exp = "ERR INPUT";         Label = "Неизвестный INPUT" },
        @{ Cmd = "ENGINE XYZ";      Exp = "ERR ENGINE";        Label = "Неизвестный ENGINE" },
        @{ Cmd = "BLINK 2";         Exp = "ERR BLINK_FMT";     Label = "Неверный BLINK" },
        @{ Cmd = "BLINK 1 3 50";    Exp = "ERR BLINK_RANGE";   Label = "BLINK ms < 100" },
        @{ Cmd = "STALL 5000";      Exp = "ERR RANGE_0_3000";  Label = "STALL > 3000" },
        @{ Cmd = "BADCMD";          Exp = "ERR COMMAND";       Label = "Неизвестная команда" },
        @{ Cmd = ("A" * 70);        Exp = "ERR LONG_LINE";     Label = "Строка 70 байт (>63)"; Display = "<70 символов 'A'>" }
    )
    foreach ($t in $errTests) {
        $disp = if ($t.ContainsKey("Display")) { $t.Display } else { $t.Cmd }
        $resp = Send-Cmd $t.Cmd -WaitMs 250 -StopRegex '^ERR ' -DisplayLabel $disp
        $ok = ($resp | Where-Object { $_ -eq $t.Exp }).Count -gt 0
        Record-Check ("Парсер: " + $t.Label) $ok ("ожид. " + $t.Exp + ", получено: " + ($resp -join " | "))
    }

    # --- Шаг 9: Опциональный тест живой кнопки SW1 ---
    Write-Section "Шаг 9. Проверка физической кнопки SW1 (дребезг и BTN REL)" "Включаем штатный профиль и ловим BTN ACC, BTN REL и BOUNCE RAW/IGN/DT."
    $null = Send-Cmd "RESETCNT" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "INPUT IRQ" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "BASE 1000" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "RATIO 4 2 2 1" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "BLINK 1 3 400" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "MODE AUTO" -WaitMs 200 -StopRegex '^(STATE|ERR) '

    if ($SkipButton) {
        Record-Skip "Живая проверка SW1" "указан флаг -SkipButton"
    } else {
        Write-Host ""
        Write-Host ">>> Нажмите и отпустите кнопку SW1 на плате 2-3 раза (ожидание 12 с, Enter — закончить раньше)..." -ForegroundColor Yellow
        Write-Log "# Начато интерактивное ожидание SW1 (до 12 с)." "DarkGray"
        $btnLines = Drain-Serial -DurationMs 12000 -InteractiveKeys
        $accCnt = @($btnLines | Where-Object { $_ -match '^BTN ACC ' }).Count
        $relCnt = @($btnLines | Where-Object { $_ -match '^BTN REL ' }).Count
        $bncLines = @($btnLines | Where-Object { $_ -match '^BOUNCE ' })
        Write-Log ("# Итого по SW1: BTN ACC=" + $accCnt + ", BTN REL=" + $relCnt + ", строк BOUNCE=" + $bncLines.Count) "DarkGray"
        if ($accCnt -eq 0) {
            Record-Skip "Живая проверка SW1" "нажатий не зафиксировано за время ожидания"
        } else {
            Record-Check "SW1: зафиксированы нажатия и отпускания" ($relCnt -ge 1) ("ACC=" + $accCnt + ", REL=" + $relCnt + ", BOUNCE=" + $bncLines.Count)
        }
    }

    # --- Шаг 10: Финальное состояние стенда ---
    Write-Section "Шаг 10. Финальный снимок (штатное состояние AUTO TICK 4:2:2:1)" "Оставляем плату в предсказуемом режиме для дальнейших опытов."
    $null = Send-Cmd "MODE AUTO" -WaitMs 200 -StopRegex '^(STATE|ERR) '
    $null = Send-Cmd "GET" -WaitMs 250 -StopRegex '^STATE '
    $null = Send-Cmd "REGS" -WaitMs 250 -StopRegex '^REGS '

} finally {
    if ($sp.IsOpen) {
        $sp.Close()
    }
    $sp.Dispose()
}

# --- Итог ---
Write-Section "Итоговая сводка" "Физическая проверка Saleae Logic 2 (D2/D4/D7/D8) этим скриптом не выполнялась (NOT RUN)."
$summary = "PASS=" + $script:PassCount + " | FAIL=" + $script:FailCount + " | SKIP=" + $script:SkipCount
Write-Log ("# " + $summary) $(if ($script:FailCount -eq 0) { "Green" } else { "Red" })
Write-Log ("# Файл лога завершён: " + (Split-Path -Path $LogFile -Leaf)) "Cyan" -NoConsole
Write-Host ("Лог сохранён: " + $LogFile) -ForegroundColor Cyan
Save-Log

[Console]::OutputEncoding = $prevConsoleOut
$OutputEncoding = $prevOutEnc
if ($script:FailCount -gt 0) {
    exit 1
}
