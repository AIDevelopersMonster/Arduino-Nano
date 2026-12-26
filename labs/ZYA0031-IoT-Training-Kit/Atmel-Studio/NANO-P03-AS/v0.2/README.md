# NANO-P03-AS — универсальный терморегулятор и PID на ATmega328PB

**Редакция 0.2, 26.12.2026 · THERM/1 · bare metal · исходники для аппаратного прогона.**

Автор исходной работы: А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196.
Основа — [NANO-P03 v0.4](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/dae6738bfa701035766179b8ccfe4252915f0b81/labs/ZYA0031-IoT-Training-Kit/Arduino-IDE/P03). Хэш исходного Git blob скетча: `7bc4d12d140bbf9a0033c4d95a3a5233de0594a9`. Arduino-реализация не изменена.

**Статус v0.2:** HOST PASS 69, UBSan PASS 69, TWI register mock PASS. AVR-GCC 15.1.0: CLI и IDE BUILD PASS, одинаковый SHA256 HEX, Urboot FLASH/VERIFY PASS. Бинарный PowerShell тест шести кадров PASS; визуализация Data Visualizer не подтверждена, факультатив отложен. [Processing GUI](../Processing/README.md) работает на реальном LED-стенде с NTC и ON/OFF; полная регрессия v0.2 отдельно не зафиксирована. [Результаты](docs/TEST-STATUS.md).
 
**Новое в v0.2:** [настройка Data Visualizer](Data-Visualizer/README.md), файл конфигурации THERM-P03-DV.txt, переключаемая двоичная телеметрия DVSTREAM, HELP. По умолчанию текстовый THERM/1 и STOP. Алгоритмы, EEPROM v1, таймеры, периферийные драйверы и Arduino-версия неизменны.

## 1. Назначение

Тот же учебный стенд ZYA0031 IoT Training Kit, та же задача и протокол THERM/1, но без Arduino Core. Реализация на GNU C++11/AVR-GCC: непосредственные регистры, avr-libc, собственный main(), инициализация до CRT, ISR; без Arduino.h, Serial, Wire, millis, pinMode и Arduino EEPROM.

| Функция | Реализация |
|---|---|
| ON/OFF, PID, MANUAL | Исходные алгоритмы v0.4 |
| 1H, 1C, 2HC, 2ST | Нагрев, охлаждение, двунаправленный контур, ступенчатый нагрев |
| PWM / RELAY / SLOW | Timer1, GPIO, Timer4 |
| START_DELAY/MIN_ON/MIN_OFF/INTERLOCK | Исходная логика v0.4, включая break-before-make |
| AUTOTUNE | Релейный метод, ZN/TL |
| PLANT, SIM, NTC | Модель второго порядка, имитация, реальный термистор |
| SOAK/RAMP/SCHED | Выдержка, профиль, расписание DS1307Z |
| Диагностика | STATE/DIAG/REGS, ADC8, Bandgap, MCUSR, WDT |
| EEPROM | Формат v1, 167 байт (CRC8), вызовы avr-libc |
| UART | USART0 RX interrupt, кольцо 128 байт, TX polling, Flash-строки |
| RTC | TWI0 master 100 кГц, ограниченное ожидание, repeated START |

Сохранены ключи и формат строк THERM/1. Новый необязательный запрос `ID` возвращает `ID NANO-P03-AS 0.2 THERM/1 ATmega328PB 16000000`. **После сброса RUN=STOP** (в v0.4 Arduino — RUN): запуск явной командой RUN 1, кнопкой или стартом соответствующей программы. GUI должен отображать фактическое состояние. Это осознанное отличие для безопасного старта/после WDT. Проект не является промышленным устройством безопасности.

## 2. Подключение (только учебный стенд, светодиоды)

| ZYA0031 | Nano | Сигнал |
|---|---|---|
| JP21-1 | A1 / PC1 / ADC1 | RN1 NTC 10K, R17 10K |
| JP12-3 | D9 / PB1 / OC1A | Красный — OUT1 |
| JP12-1 | D10 / PB2 / OC1B | Зелёный — OUT2 |
| JP12-2 | D8 / PB0 | Жёлтый — ACT/BLK/FAULT |
| JP1-1 | D2 / PD2 / INT0 | SW1 |
| JP23-3 / JP23-2 | A4 / A5 | DS1307Z (необязательно), SDA/SCL |
| JP7-1 | D3 / PD3 | Зуммер (необязательно) |

Подключать обесточенный стенд. Не подключать нагреватель/компрессор/силовые нагрузки непосредственно к выводам. Проверенный ранее профиль Urboot: LF/HF/EF/LOCK FF D7 F5 FF, 16 МГц, UART0 115200. Настройки fuse/lock и загрузчик **не изменяем**. Один источник питания; PE0/PE1 не используются как выходы.

## 3. Открытие в Atmel Studio / Microchip Studio 7

1. Распаковать архив; открыть **NANO-P03-AS.atsln**.
2. Проверить устройство **ATmega328PB**, не ATmega328P. Нужен установленный ATmega DFP с поддержкой 328PB и AVR-GCC.
3. Выбрать Release. Toolchain: GNU C++11, F_CPU=16000000UL, -Os, -flto, -ffunction-sections, -fdata-sections, linker --gc-sections и libm. В проект включены main.cpp, uart0.cpp, twi0.cpp и **reset.S**. reset.S обязателен для ранней записи MCUSR/WDT.
4. Build Solution (F7). Ожидаемые файлы Release/NANO-P03-AS.elf и .hex. Проектный XML проверен на корректность и пути, но сама IDE здесь не запускалась. Если Studio не принимает проект или её GCC не поддерживает PB, создать пустой GCC C++ Executable Project для ATmega328PB, добавить 4 исходника + заголовки и установить указанные параметры. Альтернативная независимая сборка ниже.
5. Перед прошивкой проверить память: Flash приложения <= 32384 байт (0x0000..0x7E7F), статическая SRAM < 2048 байт с запасом на стек. Не использовать прошивку, если сборка или проверка HEX не прошла.

## 4. Вариант CLI (PowerShell 5.1/7, без установки Arduino)

Открыть PowerShell в распакованном каталоге:
```powershell
Get-Command avr-gcc, avr-g++ -ErrorAction SilentlyContinue
.\Build.ps1
```
Если AVR GCC не в PATH, передать каталог его bin:
```powershell
.\Build.ps1 -ToolchainBin "C:\path\to\avr-gcc\bin"
```
Для старого toolchain, которому нужен отдельный пакет ATmega DFP:
```powershell
.\Build.ps1 -ToolchainBin "C:\path\to\avr-gcc\bin" -DevicePack "C:\path\to\ATmega_DFP\version"
```
Указанный DFP должен содержать gcc/dev/atmega328pb и include. Скрипт ничего не устанавливает. Он генерирует ELF, HEX, MAP, выводит размер Flash/SRAM, проверяет контрольные суммы записей Intel HEX и границу Urboot (0x7E80). Сборка не прошивает плату.

В Linux с AVR-GCC, make и Python 3: `make`. Если нужны параметры DFP, указать DEVICE_FLAGS с -B/-I.

## 5. Прошивка через существующий Urboot (отдельная операция)

Закрыть терминал/GUI, открыть только один COM-порт. Проверить выбранную плату:
```powershell
avrdude -c urclock -p m328pb -P COM4 -b 115200 -v -n
```
При сигнатуре 1E9516 и успешной связи:
```powershell
.\Flash.ps1 -Port COM4
```
Если собрали в Studio:
```powershell
.\Flash.ps1 -Port COM4 -Hex .\Release\NANO-P03-AS.hex
```
COM4 — пример для текущего рабочего стенда; заменять на фактический порт. Запись приложения через urclock с -D -xnometadata и стандартной верификацией avrdude; не выполнять chip erase/ISP/fuse write. EEPROM настройки прежней прошивки могут сохраниться, так что для воспроизводимого теста используют EEPROM DEFAULTS, затем явно задают параметры. Автотест включает EEPROM SAVE (перезапишет конфигурацию) — запускать только на тестовой плате.

## 6. Первый тест на плате

Терминал 115200 8N1, LF или CRLF. При сбросе ожидается THERM/1, STATE STOP, REGS. Команды:
```text
ID
REGS
DIAG
RUN 0
EEPROM DEFAULTS
SENSOR SIM
TOPOLOGY 2HC
OUTTYPE PWM
CTRL ONOFF
DELAY 0 0 0 2
SP 35
SIM TEMP 30
RUN 1
GET
SIM TEMP 40
GET
RUN 0
GET
```
При 30 °C OUT1 (красный), при 40 °C OUT2 (зелёный) после паузы; STOP выключает оба. GET показывает запрошенную мощность OUT1/OUT2 и фактическую P1/P2. Сравнить с LED и, позднее, Saleae. Для штатного UART-прогона закройте терминал:
```powershell
.\Run-P03ASTests.ps1 -Port COM4
```
Результат — свежий текстовый лог рядом со скриптом; к нему приложить вывод AVR BUILD и FLASH/VERIFY. Скрипт не прошивает и проверяет ID новой версии. При недоступности .NET SerialPort использовать рабочий терминал и ручные команды. Физические проверки после host PASS обязательны.

## 7. Структура

- firmware/main.cpp — исходное ядро алгоритмов v0.4, GPIO, ADC, таймеры, WDT, парсер, main().
- firmware/platform.hpp — AVR/host граница.
- firmware/uart0.* — драйвер USART0 и компактное форматирование.
- firmware/twi0.* — драйвер TWI0.
- firmware/reset.S — ранние .init0/.init3.
- NANO-P03-AS.atsln / .cppproj — проект Studio.
- Build.ps1, Flash.ps1, Makefile, tools/ — сборка и контроль HEX.
- tests/ — тесты полного приложения и логики TWI с подставными регистрами.
- docs/PROTOCOL.md — протокол и дополнения.
- docs/TEST-STATUS.md, docs/HOST-TEST.log — результаты и границы проверки.

GUI Processing — отдельный следующий этап, без изменения действующих GUI.
