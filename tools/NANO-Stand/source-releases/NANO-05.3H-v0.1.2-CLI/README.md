# NANO-05.3H v0.1.2 — модульная исходная поставка (CLI)

**Кандидат для проверки, не утверждённый аппаратный релиз.** Отдельные исходные файлы, без ZIP, HTML, JavaScript и HTTP-сервера. Исходная прошивка AVR и экспериментальные расчёты не изменены. 16 программных тестов PASS в Linux; Windows AVR BUILD, Defender и аппаратная приёмка NOT RUN.

Обычный [расчётный имитатор NANO-05.3](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-05-PWM/03-PWM-TOP/index.html) остаётся самостоятельным учебным компонентом. Локальная аппаратная HTML-панель не входит в эту поставку: её антивирусный вердикт не подтверждён. Не скачивайте её взамен исключённого компонента, не отключайте защиту и не восстанавливайте карантин. В этой версии доступны Check, Setup, List, Build, Upload, Probe и Batch; Web временно отключён.

## 1. Получение исходников — вручную

Откройте каждый файл таблицы на GitHub, выберите Download raw file, сохраните его в Downloads; проверьте имя и контрольную сумму. Если содержимое заблокировано средствами защиты, прекратите установку данного компонента. Никакого автоматического скачивания и исполнения. Файл SHA256SUMS.txt — отдельная [опись контрольных сумм](SHA256SUMS.txt), она охватывает исходники локального комплекта; контрольные суммы подтверждают идентичность файлов, но не гарантируют отсутствие вредоносного кода.

| Относительный путь в корне NANO | Байт | SHA256 |
|---|---:|---|
| [Start-Nano.ps1](Start-Nano.ps1) | 11291 | `b2c10088d224de17d5cf2fe589796e9f8ad5c7a9865596cf76105510cd14e03e` |
| [labs/NANO-05.3H/QA-STATUS.md](labs/NANO-05.3H/QA-STATUS.md) | 813 | `dda1b2bfca35fead326d56a826b8af1a10bb1dcc23d72cf03c7518b5f63da7c8` |
| [labs/NANO-05.3H/README.md](labs/NANO-05.3H/README.md) | 11068 | `a4df11c4ccd37659e57a9ae7310345d0dfb039e70c0ba8ec77ca8b7b1ce272c5` |
| [labs/NANO-05.3H/SOURCE_FILES.txt](labs/NANO-05.3H/SOURCE_FILES.txt) | 209 | `ef5d162ce43f6e643639519e26f6d477b2b030de4d47ef7060096a0f314bf3c6` |
| [labs/NANO-05.3H/UI-STATUS.md](labs/NANO-05.3H/UI-STATUS.md) | 1204 | `4c05bbf6998899552f169bb3be2fd4d08241ff566d6f784be628a94b4c17ac9a` |
| [labs/NANO-05.3H/firmware/build_manifest.py](labs/NANO-05.3H/firmware/build_manifest.py) | 2226 | `e2e85cb955178bc4b6c389b6e2d09e00617111eb4a2058ea31950e67700cc75b` |
| [labs/NANO-05.3H/firmware/monitor.c](labs/NANO-05.3H/firmware/monitor.c) | 8640 | `c90a6542f2a38c0c0170e4cb6c6099f916c6815b874863da1a443364b462f34d` |
| [labs/NANO-05.3H/firmware/verify_image.py](labs/NANO-05.3H/firmware/verify_image.py) | 1271 | `085107cdf3ec2da3b98521e798eb75fbcd9c3a91ccd3c672046717dec07e6626` |
| [labs/NANO-05.3H/service/requirements.txt](labs/NANO-05.3H/service/requirements.txt) | 40 | `36ef53acbf6007d71dedc0ac88e413e01669e00b599d28fe02f95b33f18b544a` |
| [labs/NANO-05.3H/service/server.py](labs/NANO-05.3H/service/server.py) | 22129 | `27dc71420afd7a605faad6421e8695dd96bc790c038349455a5853d9ba7b2127` |
| [labs/NANO-05.3H/tests/test_core.py](labs/NANO-05.3H/tests/test_core.py) | 4073 | `b8d197160b30383f9b903411852b3ca5f98917b2a995397e5403d452ddfc12e7` |
| [labs/NANO-05.3H/tests/test_manifest.py](labs/NANO-05.3H/tests/test_manifest.py) | 2610 | `8861bb6db87cb9a2d97ebd727af06c6dc3ce1808b3499ef61db25f0dd3f80347` |

## 2. Размещение и контроль

Корень уже существующего курса: `$env:USERPROFILE\Desktop\NANO`. Сохраните прежний общий Start-Nano.ps1 перед его заменой; структуру других лабораторий и каталоги results не меняйте. Скопируйте каждый проверенный файл в корень NANO по пути из таблицы, создав недостающие каталоги. Для уже установленной среды Python ничего повторно устанавливать не требуется. Не используйте HTML из старого пакета. Сохраните SHA256SUMS.txt в Downloads, отдельно от исходников.

Проверьте итоговые файлы, не запуская их. В PowerShell:

```powershell
$root = "$env:USERPROFILE\Desktop\NANO"
$receipt = "$env:USERPROFILE\Downloads\SHA256SUMS.txt"
$receiptHash = (Get-FileHash -LiteralPath $receipt -Algorithm SHA256).Hash
if ($receiptHash -ine "2f85528394b9580337cb448e6207ce9700461d5283a2bc2f42421289ba79f88f") { throw "SHA256SUMS_MISMATCH" }
$lines = Get-Content -LiteralPath $receipt
$bad = @()
$seen = @{}
foreach ($line in $lines) {
    if ($line -notmatch '^([0-9a-f]{64})  ([A-Za-z0-9._/-]+)$') {
        throw "Некорректная запись: $line"
    }
    $expected = $Matches[1]
    $relative = $Matches[2]
    if ($relative.StartsWith('/') -or ($relative.Split('/') -contains '..')) {
        throw "Некорректный путь: $relative"
    }
    if ($seen.ContainsKey($relative)) { throw "Повторяющийся путь: $relative" }
    $seen[$relative] = $true
    $file = Join-Path $root $relative
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) {
        $bad += "MISSING $relative"
        continue
    }
    $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    if ($actual -ine $expected) { $bad += "MISMATCH $relative" }
}
if ($lines.Count -ne 12) { throw 'Ожидалось 12 файлов' }
if ($bad.Count) { $bad; throw 'SOURCE_INTEGRITY_FAIL' }
'SOURCE_INTEGRITY_PASS'
```

Контрольная сумма SHA256 самой описи: `2f85528394b9580337cb448e6207ce9700461d5283a2bc2f42421289ba79f88f` (сверьте перед запуском проверки). Проведите отдельную проверку Defender установленных файлов. При любом предупреждении остановите работу.

## 3. Проверка и сборка

В корне курса после проверки исходников:

```powershell
cd $root
.\Start-Nano.ps1 -Lab NANO-05.3H -Action Check
.\Start-Nano.ps1 -Lab NANO-05.3H -Action Build
```

Ожидается 16 тестов PASS, `BUILD PASS. No MCU programming.`. Build не программирует плату. Перед прошивкой проверьте журнал и подтвердите BUILD PASS. Если Check не обнаружил совместимого окружения Python, используйте Setup; это отдельный этап.

## 4. Аппаратные эксперименты

[Полная методика, схема подключения, Upload, Probe, Batch и критерии приёмки](labs/NANO-05.3H/README.md).

Результаты сохраняются в существующем results/NANO-05.3H. Сборка не зависит от HTML. На данный момент локальный браузерный режим не поддерживается.

