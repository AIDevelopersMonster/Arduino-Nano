# AVRDUDE и AVRDUDESS

## Установка

AVRDUDE — консольный инструмент программирования AVR. AVRDUDESS — графическая оболочка. Arduino IDE может иметь собственную встроенную версию AVRDUDE; для работы из PowerShell удобно установить автономную версию отдельно.

```powershell
Get-Command avrdude -ErrorAction SilentlyContinue
avrdude --version
```

Если нет: скачать Windows-сборку с [AVRDUDE Releases](https://github.com/avrdudes/avrdude/releases), распаковать вместе с конфигурацией в отдельную папку, например `%USERPROFILE%\Tools\AVRDUDE\8.3`, добавить папку в пользовательский PATH и открыть новый PowerShell. Версия 8.3 — известная рабочая конфигурация, не обязательная последняя версия. Для GUI скачать [AVRDUDESS Releases](https://github.com/zkemble/AVRDUDESS/releases), установить/распаковать и проверить версию встроенного AVRDUDE. AVRDUDESS 2.20 использует AVRDUDE 8.1.

## Графическая оболочка

Выбрать программатор USBasp (или usbasp-clone), порт usb и точный MCU. Для первого действия выбрать Read, путь нового файла и формат Intel HEX или Raw binary. Снять Chip Erase и исключить операции Write. Сначала проверить сигнатуру, затем прочитать Flash, EEPROM, fuse и lock. Режим Verify сравнивает содержимое памяти с выбранным файлом. Не путать размер HEX-файла на диске с числом байтов прошивки.

## Консоль: безопасное резервирование

В PowerShell, после подключения одной платы. Выбрать MCU по маркировке и сигнатуре. Создаётся новый каталог, устройство не изменяется.

```powershell
$mcu = 'm328p' # для 328PB заменить на m328pb
$isp = @('-c','usbasp-clone','-p',$mcu,'-P','usb')
$dir = Join-Path $env:USERPROFILE ('Desktop\DUMP\Nano-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dir -ErrorAction Stop | Out-Null
avrdude @isp -n -v
if ($LASTEXITCODE -ne 0) { throw 'Device identification failed' }
$mem = @('flash','eeprom','lfuse','hfuse','efuse','lock','signature')
foreach ($m in $mem) {
    avrdude @isp -A -n -U "${m}:r:${dir}\${m}.bin:r"
    if ($LASTEXITCODE -ne 0) { throw "Read failed: $m" }
}
$size = @{flash=32768;eeprom=1024;lfuse=1;hfuse=1;efuse=1;lock=1;signature=3}
foreach ($m in $mem) {
    if ((Get-Item "$dir\$m.bin").Length -ne $size[$m]) { throw "Size mismatch: $m" }
    avrdude @isp -A -n -U "${m}:v:${dir}\${m}.bin:r"
    if ($LASTEXITCODE -ne 0) { throw "Verify failed: $m" }
}
Get-ChildItem $dir -File | Get-FileHash -Algorithm SHA256 |
    Export-Csv "$dir\SHA256.csv" -NoTypeInformation
$dir
```

Сохранить архив отдельно. `-A` сохраняет завершающие FF; `:r` — raw binary; `:i` — Intel HEX; `r/v/w` — чтение/сравнение/запись. Fuse Bits — аппаратная конфигурация; Lock Bits — защита. Значения от другой платы переносить нельзя. `-n` не следует считать защитой от терминальных команд: использовать только `dump`, `disasm`, `quit` и не включать `-e`.

## Запись программы

Для обычной Arduino Nano предпочтительна загрузка через USB-UART. Если целенаправленно выбрана ISP-запись приложения без сохранения загрузчика, сначала проверить резервирование, адреса HEX, выбранный MCU, питание, настройки EEPROM и разрешение на стирание. Пример команды, изменяющей память (не запускать для простого чтения):

```powershell
avrdude @isp -U 'flash:w:C:\path\application.hex:i'
```

AVRDUDE обычно выполняет автоматическое Chip Erase перед ISP-записью Flash. Стирается и загрузчик, Lock Bits сбрасываются; сохранность EEPROM зависит от EESAVE. Не использовать `-D` как универсальный способ сохранения загрузчика. Если требуется сохранить оба пути программирования, см. [загрузчики](Bootloaders.md). Верифицировать Flash после записи, при восстановлении EEPROM и Lock Bits — проверять отдельно; fuse не изменять без обоснованного плана.

Документация: [AVRDUDE](https://github.com/avrdudes/avrdude), [AVRDUDESS](https://github.com/zkemble/AVRDUDESS).
