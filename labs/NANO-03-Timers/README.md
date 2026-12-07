# NANO-03 — Hardware timers / Аппаратные таймеры ATmega328PB

KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196

[Видео NANO-03.1–03.2](https://youtu.be/20PJWRaTMWM) · [Схема подключения](img/wiring.svg) · [Иллюстрации](img/) · [NANO-02](https://doi.org/10.5281/zenodo.24885549)

## Части цикла
- [03.1 — Пять таймеров](01-Five-Timers/README.md): HARDWARE PASS для v1.1.
- [03.2 — Автономность CPU](02-CPU-Autonomy/README.md): HARDWARE PASS.
- [03.3 Timer0](03-Timer0/README.md) — HTML-модель опубликована; **HARDWARE PASS** для 15 фаз v1.0 ([результаты](03-Timer0/hardware/RESULTS.md)). 
- [03.4 — Timer1](04-Timer1/README.md) — имитатор и методички RU/EN опубликованы; 13/13 проверок ядра PASS; предыдущая аппаратная сессия PARTIAL ([архив](04-Timer1/hardware/PREVIOUS-SESSION.md)); единая прошивка v1.0 CANDIDATE, 13 фаз ([методика](04-Timer1/hardware/README.md)), ещё не испытана. 03.5 Timer2; 03.6 Timer3/4 — план. Каждая часть не более часа. IRQ и PWM отдельно в NANO-04/05.
- [Анализ CSV](analyze.py), [протокол измерений](measurements.md).

## Стенд
Nano ATmega328PB 16 MHz, USBasp, AVRDUDE 8.3, AVR GNU Toolchain 4.0.0 (GCC 15.1.0), VS Code, PowerShell 7, Logic 2 (2 MS/s).
Базовая разводка для 03.1–03.2 (для Timer0/Timer1 использовать индивидуальную методику): CH0 D6 OC0A; CH1 D9 OC1A; CH2 D11 OC2A; CH3 D2 OC3B; CH4 D1 OC4A; CH5 D8 CPU; CH6 D7 marker; CH7 D4 mode; common GND.

## Сборка и проведение
В терминале VS Code, в каталоге выбранной части:
```powershell
$bin = "$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin"
$env:Path = "$bin;$env:Path"
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
avr-gcc -mmcu=atmega328pb -DF_CPU=16000000UL -Os -g -Wall -Wextra -o lab.elf v1.0.c
avr-objcopy -O ihex -R .eeprom lab.elf lab.hex
avr-size lab.elf
avr-objdump -d -S lab.elf | Set-Content lab.lst
```
Для 03.1 выбрать v1.1.c (v1.0 только для воспроизведения ошибки). Сначала уточнить необходимость резервного копирования; если штатный образ уже сохранён и проверен, не дублировать. Проверить fuse и сигнатуру 1E 95 16. Отключить USB питания Nano и щупы, подключить USBasp с подходящим питанием цели.
```powershell
avrdude -c usbasp-clone -p m328pb -U flash:w:lab.hex:i
avrdude -c usbasp-clone -p m328pb -U flash:v:lab.hex:i
```
Fuse не менять (в опыте FF D7 F5, lock FF). Запись стирает штатную Flash, включая загрузчик. После отключения USBasp подключить щупы и GND, затем анализатор к ПК и Nano к USB. Logic 2: 8 каналов, 2 MS/s, glitch filter OFF. Экспорт CSV. После завершения всего цикла восстановить сохранённую штатную Flash или проверенный Urboot+InfoBlink из AVR-11, с проверкой конфигурации.

VS Code + Codex / Codex CLI: открыть каталог, поручить проверить регистры, сборку и анализ CSV; не разрешать запись устройства или изменение fuse без явной команды. Скрипт анализа использует только стандартную библиотеку Python.
Исходники здесь реконструированы по опубликованным в ходе занятия фрагментам; бинарная идентичность локальным ELF/HEX не установлена. 
