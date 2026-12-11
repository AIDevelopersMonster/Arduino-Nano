# NANO-03 — Hardware timers / Аппаратные таймеры ATmega328PB

**[Открыть видео таймеров в порядке просмотра](https://aidevelopersmonster.github.io/Arduino-Nano/videos/#timers)** · [Каталог с источниками](../../docs/VIDEO-INDEX-RU.md).

KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196

[Видео NANO-03.1–03.2](https://youtu.be/20PJWRaTMWM) · [Схема подключения](img/wiring.svg) · [Иллюстрации](img/) · [NANO-02](https://doi.org/10.5281/zenodo.24885549)

[Полный указатель видео и методик NANO-03](NANO-03-REMAINING-PROGRAMME.md#видеоматериалы-курса) · [Реестр общего пособия](BOOK-PLAN.md)

## Части цикла
- [03.1 — Пять таймеров](01-Five-Timers/README.md): HARDWARE PASS для v1.1 (по историческому протоколу) · [PDF RU](01-Five-Timers/NANO-03.1_Five_Hardware_Timers_RU.pdf).
- [03.2 — Автономность CPU](02-CPU-Autonomy/README.md): HARDWARE PASS по историческому протоколу · [PDF RU v1.1](02-CPU-Autonomy/NANO-03.2_CPU_Autonomy_RU.pdf).
- [03.3 Timer0](03-Timer0/README.md) · [Сводное пособие RU](03-Timer0/pdf/NANO-03.3_Timer0_Architecture_and_Laboratory_RU.pdf) — HTML-модель опубликована; **HARDWARE PASS** для 15 фаз v1.0 ([результаты](03-Timer0/hardware/RESULTS.md)) · [Видео NANO-03.3H](https://youtu.be/aW0lj1X_FeA). 
- [03.4 — Timer1](04-Timer1/README.md) · [Сводное пособие RU](04-Timer1/pdf/NANO-03.4H_Timer1_Architecture_and_Laboratory_RU.pdf) — имитатор и методички RU/EN опубликованы; 13/13 проверок ядра PASS; предыдущая аппаратная сессия PARTIAL ([архив](04-Timer1/hardware/PREVIOUS-SESSION.md)); единая прошивка v1.0 CANDIDATE, 13 фаз ([методика](04-Timer1/hardware/README.md)), ещё не испытана.
- 03.5 — Timer2: [HTML-имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-03-Timers/05-Timer2/index.html), [практика RU](05-Timer2/02-PRACTICE.md), [EN](05-Timer2/02-PRACTICE-EN.md), [сводное пособие RU](05-Timer2/NANO-03.5H_Timer2_Architecture_and_Laboratory_RU.pdf), [прежнее пособие PDF](05-Timer2/NANO-03.5H_Timer2_C_ASM_RU.pdf), [прежняя аппаратная методика](05-Timer2/hardware/README.md). Normal/CTC подтверждены в выбранных конфигурациях; 7/7 предделителей по R5.1/R5.6. ASSR busy и RTC hardware NOT RUN.
- [03.6 — Timer3](06-Timer3/README.md) · [Сводное пособие RU](06-Timer3/NANO-03.6H_Timer3_Architecture_and_Laboratory_RU.pdf): самостоятельное пособие RU; CTC4/12, TCNT3, выбранные синхронизация и OCM подтверждены по протоколам. T3/ICP3 NOT RUN.
- [03.7 — Timer4](07-Timer4/README.md) · [Сводное пособие RU](07-Timer4/NANO-03.7H_Timer4_Architecture_and_Laboratory_RU.pdf): [Прежнее пособие RU](07-Timer4/NANO-03.7H_Timer4_C_ASM_RU.pdf); CTC4/12, TCNT4, выбранные синхронизация и OCM подтверждены по протоколам. T4/ICP4 NOT RUN.

Каждая часть не более часа. Совместные режимы — отдельный этап. IRQ и PWM отдельно в NANO-04/05.
- [Анализ CSV](analyze.py), [протокол измерений](measurements.md).

## Универсальный аппаратный стенд — с 07.12.2026

[Видео KONTAKTS: автоматизация пяти таймеров ATmega328PB через Logic 2 API](https://youtu.be/XSVQhPi6m-U).

[Короткая демонстрация автоматизированного стенда (YouTube Shorts)](https://youtube.com/shorts/KyKOEJJHXkQ).

[Структурная схема автоматизированного стенда](../../tools/AVR-Peripheral-Lab/docs/AVR-Peripheral-Lab-Architecture-v1.1.svg) · [Методические указания R5.1 (PDF)](R5.1-Counter-Flags-TEMP/NANO-03_R5.1_Normal_TEMP_W1C_RU.pdf).

**[KONTAKTS AVR Peripheral Lab](../../tools/AVR-Peripheral-Lab/README.md)**: одна резидентная прошивка Monitor v0.1.1 + Urboot, локальный GUI и управление всеми пятью таймерами через UART0. Первичная визуальная и последующая автоматическая количественная проверка CTC 1000 Гц выполнены для каждого из пяти таймеров. Повторная прошивка для изменения регистров не требуется.

- [Статус, новая разводка, результаты и задачи на продолжение](AVR-PERIPHERAL-LAB-STATUS.md).
- [Дорожная карта развития комплекса](../../tools/AVR-Peripheral-Lab/ROADMAP.md).
- [Проверенная версия программного комплекса и порядок запуска](../../tools/AVR-Peripheral-Lab/releases/0.1.1/README.md).
- [Протокол сборки и UART deployment](../../tools/AVR-Peripheral-Lab/docs/BUILD-2026-12-07.md).
- [Протокол команд AVRPL/1](../../tools/AVR-Peripheral-Lab/docs/PROTOCOL.md).

**Не смешивать разводки.** Следующие два раздела относятся к прежним автономным прошивкам и сохранены для воспроизведения исторических опытов; для нового стенда применять разводку и инструкции из AVR-PERIPHERAL-LAB-STATUS.md. Не стирать Urboot и не подключать USBasp ради настройки таймеров через Monitor.

## Продолжение NANO-03 — этап R5

[**Оставшийся круг темы «Аппаратные таймеры» — восемь учебных блоков R5.1–R5.6, R6, R7**](NANO-03-REMAINING-PROGRAMME.md): архитектура MCU, недостающие аппаратные опыты, связь с дальнейшим оборудованием, критерии и ограничения. PROPOSED PLAN.

Расширенные индивидуальные аппаратные эксперименты с Timer0…4 относятся к теме таймеров. Исследуем поведение аппаратных регистров, Normal/CTC, предделители, флаги, FOC, управление выводами и Input Capture по применимости. Стенд и софт при необходимости совершенствуются как средства постановки опытов, измерения и воспроизводимости. Учебные методики и результаты сохраняются в каталогах отдельных таймеров; изменения общей программы — в [AVR Peripheral Lab](../../tools/AVR-Peripheral-Lab/). Границы этапа и критерии — в [дорожной карте R5](../../tools/AVR-Peripheral-Lab/ROADMAP.md#предмет-r5-и-границы-работы). Статус: IN PROGRESS, [R5.1 — счётчик, флаги и TEMP: DONE](R5.1-Counter-Flags-TEMP/RESULTS.md), [R5.2 — Compare/CTC/COM/FOC: DONE](R5.2-Compare-CTC-COM-FOC/RESULTS.md); [R5.3 — динамическая перенастройка: DONE](R5.3-Dynamic-TOP/RESULTS.md); [Видео R5.3 — динамическая перенастройка TOP](https://youtu.be/7wJLqL2b4JQ); [R5.4 — внешний счёт: DONE](R5.4-External-Clock/RESULTS.md); [R5.5 — Input Capture: DONE](R5.5-Input-Capture/RESULTS.md); [Видео R5.5](https://youtu.be/WdDfmNKllZM); [R5.6 — тактовые домены: DONE (selected scope)](R5.6-Clock-Domains/RESULTS.md); [Видео R5.6](https://youtu.be/JeZg380al6k); [PDF R5.6](R5.6-Clock-Domains/NANO-03_R5.6_Clock_Domains_ASSR_RTC_RU.pdf); async/RTC hardware NOT RUN; [R6 — синхронизация](R6-Synchronization/README.md): SELECTED HARDWARE PASS (по PDF); [Видео R6 — TSM, PSRSYNC, PSRASY](https://youtu.be/cKCTvFAetlI); [PDF R6](R6-Synchronization/NANO-03_R6_Timer_Synchronization_RU.pdf); R4 остаётся открытой задачей. Совместные режимы, OCM, PWM и IRQ не включаются в R5.

## R7 — Output Compare Modulator (OCM)

**PASS (selected hardware tests)** · [Протокол R7](R7-OCM/RESULTS.md) · [PDF RU](R7-OCM/NANO-03_R7_Output_Compare_Modulator_RU.pdf) · [Лабораторная работа R7](R7-OCM/README.md) · [Видео R7 — OCM, Timer3/Timer4, аппаратная логика AND/OR](https://youtu.be/kWpJsNH0zxw)

## Прежний стенд (архив отдельных прошивок)
Nano ATmega328PB 16 MHz, USBasp, AVRDUDE 8.3, AVR GNU Toolchain 4.0.0 (GCC 15.1.0), VS Code, PowerShell 7, Logic 2 (2 MS/s).
Базовая разводка для 03.1–03.2 (для Timer0/Timer1 использовать индивидуальную методику): CH0 D6 OC0A; CH1 D9 OC1A; CH2 D11 OC2A; CH3 D2 OC3B; CH4 D1 OC4A; CH5 D8 CPU; CH6 D7 marker; CH7 D4 mode; common GND.

## Сборка и проведение прежних опытов (не для Monitor)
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

[Глава 16 — сравнительная архитектура пяти таймеров (PDF RU)](16-Comparative-Architecture/NANO-03_Chapter16_Comparative_Timer_Architecture_RU.pdf) · [Реестр книги](BOOK-PLAN.md).

[Приложение A — устройство AVR Peripheral Lab (PDF RU)](Appendix-A-AVR-Peripheral-Lab/NANO-03_Appendix_A_AVR_Peripheral_Lab_Architecture_RU.pdf) · [Приложение B — PowerShell/Python (PDF RU)](Appendix-B-Automation/NANO-03_Appendix_B_PowerShell_Python_Automation_RU.pdf).

[Приложение C — анализ измерений, CSV и воспроизводимость](Appendix-C-Measurements/README.md).

[Русская книга — 294 страницы, Zenodo DOI 10.5281/zenodo.25016108](https://doi.org/10.5281/zenodo.25016108) · [Паспорт русской редакции](Book-RU/README.md). Публикация сообщена автором 09.12.2026; независимая проверка записи Zenodo ещё не завершена. [Английское издание — рабочий каталог](Book-EN/README.md): вводные материалы, главы 01–16 и приложения A–C опубликованы в шести проверенных PDF (290 страниц). Все 16 основных глав и три приложения переведены. Финальная английская редакция EN 1.0 (294 страницы) собрана и проверена локально; PDF, отдельная обложка, манифест, метаданные и заключительный исходный блок ожидают загрузки в Book-EN. Отдельный DOI EN ещё не присвоен. Все четыре ранее недостающих файла RU опубликованы и проверены.

[Русская книга в Google Books](https://books.google.com/books?id=82o7EgAAQBAJ) · [Zenodo DOI](https://doi.org/10.5281/zenodo.25016108). Ссылка предоставлена автором 10.12.2026; независимая проверка карточки пока недоступна.
