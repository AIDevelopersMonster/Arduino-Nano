# NANO-03.5H — аппаратная проверка Timer2

KONTAKTS · ATmega328PB · v1.0 CANDIDATE · 07.12.2026

[Исходник](NANO-03.5H_Timer2_v1.0.c) · [Модель](../index.html) · [Практикум A–F](../02-PRACTICE.md).

Одна прошивка, один захват, семь фаз. Только синхронное тактирование; D/E — MODEL ONLY. PWM и IRQ отдельно. Сборка и аппаратное испытание ещё не проведены. Цель: изучение, а не диагностика каждого отклонения.

## 1. ISP

Остановить Logic 2; отключить USB Nano и анализатора; снять все щупы и прежние перемычки. Подключить USBasp к ICSP, затем к ПК. Не подавать два источника питания одновременно. Сохранённый штатный образ не дублировать; ISP может стереть Flash, загрузчик и EEPROM (в зависимости от EESAVE). Fuse/lock не изменять.

Выполнить PowerShell 7:

~~~powershell
& {
    $ErrorActionPreference = 'Stop'
    $PSNativeCommandUseErrorActionPreference = $true
    $lab = "$env:USERPROFILE\Desktop\NANO\NANO-03\05-Timer2\unified-v1.0"
    $bin = "$env:USERPROFILE\Tools\AVR-GCC\4.0.0\avr8-gnu-toolchain-win32_x86_64\bin"
    New-Item -ItemType Directory -Force $lab | Out-Null
    Set-Location $lab
    $src = 'NANO-03.5H_Timer2_v1.0.c'
    $url = 'https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/e07e119d4b7cca5e583ef6e95e0500c3c3fcc6b1/labs/NANO-03-Timers/05-Timer2/hardware/NANO-03.5H_Timer2_v1.0.c'
    Invoke-WebRequest -Uri $url -OutFile $src
    Get-FileHash $src -Algorithm SHA256
    & "$bin\avr-gcc.exe" -mmcu=atmega328pb -DF_CPU=16000000UL -Os -g -Wall -Wextra -o Timer2_unified.elf $src
    & "$bin\avr-objcopy.exe" -O ihex -R .eeprom Timer2_unified.elf Timer2_unified.hex
    & "$bin\avr-objdump.exe" -d -S Timer2_unified.elf | Set-Content Timer2_unified.lst
    & "$bin\avr-size.exe" Timer2_unified.elf
    Get-FileHash Timer2_unified.elf,Timer2_unified.hex
    avrdude -c usbasp-clone -p m328pb -n -v
    avrdude -c usbasp-clone -p m328pb -n -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h -U lock:r:-:h
}
~~~

Сигнатура 1E 95 16; сопоставить fuse/lock с ранее зарегистрированными FF D7 F5 FF. При отличии не писать до проверки, не применять -F. Если всё соответствует, выполнить:

~~~powershell
& {
    $ErrorActionPreference = 'Stop'
    $PSNativeCommandUseErrorActionPreference = $true
    avrdude -c usbasp-clone -p m328pb -U flash:w:Timer2_unified.hex:i
    avrdude -c usbasp-clone -p m328pb -U flash:v:Timer2_unified.hex:i
}
~~~

## 2. Подключение

Отключить USBasp от ПК и Nano. При обесточенной плате подключить GND и щупы, проверить уровни анализатора.

| Logic | Nano | Сигнал |
|---|---|---|
| CH0 | D6 | окно повторных PSRASY |
| CH1 | D9 | OC1A, непрерывная опора |
| CH2 | D11 | OC2A |
| CH3 | D3 | OC2B |
| CH4 | D1 | UART TX |
| CH5 | D8 | phase1 |
| CH6 | D7 | phase0 |
| CH7 | D4 | phase2 |
| GND | GND | земля |

Перемычки не нужны. Для определённого LOW при отключении DDR в P06 рекомендуется 10 кОм D11–GND; без него уровень не определён. Подключить анализатор к ПК, затем Nano по USB.

## 3. Один захват

Все 8 каналов, 2 MS/s, Timer 10 s, glitch filter OFF, trim OFF, без trigger. Start, затем один RESET Nano в первую секунду. Не открывать COM-терминал. Async Serial на CH4: 9600, 8N1, LSB first, non-inverted. Дождаться END failures=N. Фаза = CH6 + 2*CH5 + 4*CH7. Игнорировать краткие переходные коды. Опорный OC1A остаётся активным после окончания.

## 4. Критерии

| P | Опыт | CH2 OC2A | CH3 OC2B | UART a,b,c |
|---|---|---|---|---|
| 01 | A Normal /64, W1C | LOW | LOW | TCNT2=3..6; флаги 7→6 |
| 02 | B /32 | 1000 Гц | 1000 Гц | 249,124,6 |
| 03 | B /128 | 250 Гц | 250 Гц | 249,124,6 |
| 04 | C /64 | 500 Гц | 500 Гц | 249,124,6 |
| 05 | C COM2A=0 | GPIO HIGH | 500 Гц | 249,124,6 |
| 06 | C DDRB3=0 | LOW при 10 кОм; иначе неопределён | 500 Гц | 249,124,6 |
| 07 | F /1024, TOP=7 | 976.5625 Гц → без фронтов при CH0 HIGH → возобновление | то же | a=b, c=0 |

P02–04: B опережает A на четверть периода. P07: CH1 (Timer1 /1024, TOP=7) должен оставаться непрерывным, 976.5625 Гц. Повторные записи PSRASY примерно каждые 20 мкс подавляют такты Timer2 /1024 (64 мкс); CH0 HIGH маркирует окно. Проверить отсутствие фронтов CH2/3 внутри окна и непрерывность CH1, а не только равенство TCNT2. Это не проверка асинхронного сброса. Отношение частот P02/P03=4; учебные допуски: номинал ±1%, отношение ±0,2%, фаза ±0,005 периода. Исключить 5 мс по краям устойчивых окон. Общий генератор не является независимым эталоном.

Сохранить SAL, CSV всех каналов, UART и обзорный скриншот. Для каждой фазы отметить PASS / FAIL / NOT VERIFIED. END failures=0 недостаточно для HARDWARE PASS. При FAIL зафиксировать и продолжить, без повторных прошивок; при опасной разводке или ошибке ISP прекратить. D/E не включать на Nano с текущим системным кварцем. Снять резистор перед изменением прошивки.

Статус: NOT RUN. Исходник опубликован, сборка целевым AVR-GCC и стенд ещё не проверены.
