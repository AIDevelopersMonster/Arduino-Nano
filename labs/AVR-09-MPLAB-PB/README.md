# AVR-09 — ATmega328PB: MPLAB, Codex и Urboot

**Дата испытания: 2 декабря 2026. BOARD PASS.** Практический курс KONTAKTS / Arduino Nano. Продолжение [AVR-08](../AVR-08-MPLAB/README.md). Цель — полный цикл разработки на чистом C: GPIO PB5, Timer1 CTC, UART0, сборка MPLAB for VS Code, программирование через USB–UART с Urboot и проверка независимым ISP.

Видео лабораторной работы: [AVR-09 — ATmega328PB, MPLAB, Codex и Urboot](https://youtu.be/9TX7789VWbs).

## Комплект и требования

- `main.c` — код из журнала испытания (удалён локальный идентификатор автора в комментарии; алгоритм сохранён).
- `.vscode/AVR09-Blink-PB.mplab.json` — конфигурация из журнала, форматирование упрощено.
- `.vscode/tasks.json`, `.vscode/upload-urboot.ps1` — итоговый рабочий вариант: PowerShell 7, подтверждение `1`, SHA-256 и автоматическая верификация.
- `scripts/Backup-ISP.ps1`, `Compare-Flash.ps1`, `Read-UART.ps1` — новые удобные обёртки команд лаборатории. Не проходили отдельный запуск на плате в таком оформлении.
- `Codex-Prompt_RU.md`, `RESULTS.md` — задания агента и протокол результатов.

Нужны Nano ATmega328PB, внешние 16 МГц, USB-кабель с данными, USBasp, Windows, PowerShell 7, AVRDUDE 8.3 в PATH, VS Code + MPLAB Extension Pack, AVR-GCC 15.1.0 (AVR GNU Toolchain 4.0.0), ATmega_DFP 3.6.299, Arduino IDE с MiniCore 3.1.3 для первоначальной установки загрузчика. Arduino IDE не используется для сборки и загрузки приложения. USBasp и USB-UART переключать при снятом питании; не соединять два источника питания без проверки схемы. COM3 — порт испытанного экземпляра, уточнить на своей машине.

## 1. Резервирование и идентификация (до любых операций записи)

Скопируйте каталог лаборатории в отдельную рабочую папку. Все дампы храните вне каталога проекта. Подключите USBasp. Проверьте `avrdude -c usbasp-clone -p m328pb -n -v` (сигнатура 1E 95 16). При несовпадении остановитесь, не применяйте -F. В PowerShell 7 из проекта:

```powershell
pwsh -NoProfile -File .\scripts\Backup-ISP.ps1
```

Сохраните путь к каталогу и SHA256SUMS.txt; флеш 32768 Б, EEPROM 1024 Б, четыре конфигурационных байта. ISP с -n и операциями r — использованный эталонный способ. Смена загрузчика уничтожает старое приложение и может уничтожить EEPROM: первая операция erase выполняется до смены fuse EESAVE. Не продолжайте, пока резервная копия не сохранена. Не прошивайте неизвестный MCU.

Для проверки исходного Optiboot из резервной папки (опционально, только для соответствующего старого загрузчика): переключите плату на USB, определите порт через `Get-PnpDevice -Class Ports -PresentOnly`. Сначала `avrdude -c arduino -p m328pb -P COM3 -b 115200 -n -v`. Если он сообщает 1E 95 0F, подтверждённая ISP сигнатура остаётся приоритетной. Только при таком ответе выполните `avrdude -c arduino -p m328p -P COM3 -b 115200 -n -A -U flash:r:flash-uart.bin:r` и сравните SHA-256. Не записывайте с профилем m328p в PB. Для идентификации старого образа (если код расположен в последних 512 Б):

```powershell
$f = [IO.File]::ReadAllBytes("$PWD\flash.bin")
[IO.File]::WriteAllBytes("$PWD\bootloader.bin", [byte[]]$f[0x7E00..0x7FFF])
$bin = "$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin"
$ref = "$env:LOCALAPPDATA\Arduino15\packages\arduino\hardware\avr\1.8.8\bootloaders\optiboot\optiboot_atmega328.hex"
& "$bin\avr-objcopy.exe" -I ihex -O binary --gap-fill=0xFF $ref optiboot-reference.bin
Get-FileHash .\bootloader.bin, .\optiboot-reference.bin
```

Сначала проверьте реальные границы кода; этот способ извлечения не универсален. Исторический HFUSE DA задаёт BOOTSZ 2048 Б, хотя сам Optiboot занимает последние 512 Б. Совпадение хешей на испытанной плате — см. RESULTS.md.

## 2. Установка Urboot (разрушающая операция, только с согласия владельца)

Через USBasp и Arduino IDE: Tools → Board → MiniCore → ATmega328. Variant 328PB, External 16 MHz, Yes (UART0), EEPROM retained, BOD 2.7V, Baud rate 115200, LTO disabled; Programmer USBasp. Burn Bootloader. Проверить запись и верификацию. Получено LFUSE FF, HFUSE D7, EFUSE F5, LOCK FF, 384 Б по 0x7E80–0x7FFF. Файл из MiniCore: `bootloaders/urboot/atmega328pb/watchdog_1_s/autobaud/uart0_rxd0_txd1/led+b5/urboot_atmega328pb_pr_ee_ce.hex`. Значения зависят от выбранного профиля; не переносить вслепую на другие платы. Urboot использует перенаправление reset vector, а не аппаратный BOOTRST.

До первого UART-чтения сделайте новый ISP-дамп. Переключите на USB, проверьте `avrdude -c urclock -p m328pb -P COM3 -b 115200 -n -v`. Не используйте urclock для криминалистически неизменного чтения. См. предупреждение ниже.

## 3. Сборка MPLAB

Откройте **сам каталог AVR-09-MPLAB-PB**, не корень репозитория. Убедитесь, что AVR-GCC 15.1.0 зарегистрирован в MPLAB (MPLAB: List Toolchains / Add Toolchain). Открытая `.vscode/AVR09-Blink-PB.mplab.json` воспроизводит проект. Если автоматическая генерация не сработала, создайте отдельный пустой проект `MPLAB: Create New Project`, AVR09-Blink-PB, ATmega328PB, GCC 15.1.0, существующая папка; перенесите main.c и задачу загрузки, не перезаписывая несвязанные задачи. Дождитесь генерации `_build`, `cmake`, `out`. Если Ctrl+Shift+B вызывает Microsoft CMake Tools, отключите `ms-vscode.cmake-tools` только для этого workspace, выполните Developer: Reload Window. Запустите `MPLAB CMake: Build` или `MPLAB CMake: Full Build`. Не используйте обычный CMake: Build.

```powershell
$bin = "$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin"
$elf = '.\out\AVR09-Blink-PB\default.elf'
$hex = '.\out\AVR09-Blink-PB\default.hex'
& "$bin\avr-size.exe" $elf
& "$bin\avr-objdump.exe" -h -b ihex $hex
Get-FileHash $hex
Select-String -Path .\_build\AVR09-Blink-PB\default\build.ninja -Pattern 'mmcu='
```

Ожидается `-mmcu=atmega328pb`, 696 Б `.text`, 0 `.data`/`.bss` при испытанной сборке -O1; стек используется. HEX 0x0000–0x02B7, не пересекается с загрузчиком. Для других сборок проверяйте все загружаемые секции и резервирование верхней области для Urboot; нельзя просто полагаться на размер ELF. Исходный HEX не приложен: сравнение с историческим SHA-256 полезно, но совпадение не обещано при другой версии инструментов/формате HEX.

## 4. Загрузка приложения

Отключите USBasp, подключите USB-UART. Закройте Serial Monitor. При отличающемся порте исправьте COM3 в `.vscode/upload-urboot.ps1` (включая запрос). Проверенный путь: VS Code **Terminal → Run Task… → AVR09: Upload via Urboot**. Не Restart Running Task и не Run Build Task. Либо `pwsh -NoProfile -File .\.vscode\upload-urboot.ps1`. Не нужно устанавливать PowerShell extension. Сначала введите любое значение, отличное от 1 — отмена; затем `1` для разрешённой записи. Скрипт проверяет файл, версию AVRDUDE, показывает SHA-256, повторно сверяет открытый файл и запускает запись и верификацию. Это барьер против случайного запуска, не механизм изоляции недоверенного агента. Он не анализирует адреса HEX — оператор должен выполнить шаг 3 перед загрузкой. Не добавлять -F/-V и не использовать автоматический запуск при сборке.

Ручной эквивалент (только после проверки HEX и разрешения оператора):

```powershell
avrdude -p m328pb -c urclock -P COM3 -b 115200 -D -x nometadata -v -U "flash:w:${hex}:i"
```

`-D` отключает автоматическое стирание всей Flash; `-x nometadata` не запрещает необходимые преобразования для vector bootloader. В опыте 696 Б исходного HEX → 896 Б подготовленного образа, 7 страниц; 896 bytes of flash verified. Если COM не найден, проверьте подключение и номер порта; ошибка должна завершать задачу. Если Get-FileHash не найден, используйте `pwsh.exe`, а не `powershell.exe`.

## 5. Испытание и контроль

```powershell
pwsh -NoProfile -File .\scripts\Read-UART.ps1 -Port COM3 -Lines 15
```

Наблюдайте `Cycle N` с последовательным счётчиком и короткие вспышки PB5. Стартовое сообщение может быть пропущено при позднем открытии порта. При 16 МГц Timer1 CTC: prescaler 64, OCR1A=24999, 100 мс на тик; U2X0=1, UBRR0=16, фактическая номинальная скорость 117647 бод (+2,12%). Время не измерялось прибором. После загрузки выполните новый ISP-дамп и сравните с Urboot ISP-дампом, сделанным до приложения:

```powershell
pwsh -NoProfile -File .\scripts\Compare-Flash.ps1 -Before <path-to-before> -After <path-to-after> -UrbootOnly
```

Замените угловые скобки и их содержимое реальными путями в кавычках. Ожидается DIFFERENT BYTES = 0 для 384 Б. Не сравнивайте весь HEX с полным дампом без учёта vector bootloader.

## 6. Важное ограничение: urclock и -n

**Не использовать UART-чтение urclock 8.3 как гарантированно неизменяющее Flash.** После установки Urboot и до загрузки приложения чтение `avrdude -c urclock -p m328pb -P COM3 -b 115200 -n -A -U flash:r:flash-uart.bin:r` на испытанном устройстве физически изменило четыре байта reset vector. Драйвер напечатал `En passant forcing reset vector to point to vector bootloader`. Повторный ISP-дамп совпал с UART-дампом, а не с исходным ISP. Исходный код [AVRDUDE v8.3 urclock.c](https://github.com/avrdudes/avrdude/blob/v8.3/src/urclock.c) содержит запись страницы в ветви чтения. Для повторения эксперимента требуется отдельная согласованная операция с уже сохранённым ISP-дампом; не выполнять на ценной или неизвестной прошивке. Это условное поведение данной версии/конфигурации, не утверждение о всех Urboot или всех версиях AVRDUDE. EEPROM сравнивалась только для конкретного считанного содержимого.

Ссылки: [MiniCore](https://github.com/MCUdude/MiniCore), [Urboot](https://github.com/stefanrueger/urboot), [AVRDUDE](https://github.com/avrdudes/avrdude), [Arduino AVR Core](https://github.com/arduino/ArduinoCore-avr), [MPLAB for VS Code](https://www.microchip.com/en-us/tools-resources/develop/mplab-extensions-for-vs-code).

## Теоретическое сопровождение

ATmega328PB — архитектура, память и периферия; включая разбор аномалии сигнатуры и чтения Flash в AVR-09: [DOI](https://doi.org/10.5281/zenodo.24746544) · [Видео / Video](https://youtu.be/02j07lSs8nQ).
