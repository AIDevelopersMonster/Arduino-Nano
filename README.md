# Arduino Nano — практическое руководство KONTAKTS

Редакция 0.1. Классические платы Nano с ATmega328P и ATmega328PB. Windows, Arduino IDE, Microchip Studio, USBasp и AVRDUDE.

## Видеокурс: с какого ролика начать

**[Открыть видеокурс KONTAKTS в порядке просмотра](https://aidevelopersmonster.github.io/Arduino-Nano/videos/)** — 34 видео NANO (включая введение) и 17 видео AVR. Два самостоятельных маршрута, ссылки на методики рядом с роликами. [Текстовый каталог с источниками](docs/VIDEO-INDEX-RU.md).

## Веб-программаторы KONTAKTS — запуск онлайн

Откройте один из программаторов в Chrome или Edge. Подключение USBasp выполняется непосредственно из браузера через WebUSB; устанавливать Python и запускать локальный сервер не нужно.

### [▶ Запустить полную прошивку Urboot + InfoBlink](https://aidevelopersmonster.github.io/Arduino-Nano/labs/AVR-11-Factory/avr11b.html)

**AVR-11B Full** — основной режим: загрузчик и приложение за одну операцию.

### [▶ Запустить раздельный программатор Urboot / InfoBlink](https://aidevelopersmonster.github.io/Arduino-Nano/labs/AVR-11-Factory/avr11b-separate.html)

**AVR-11B Separate** — две отдельные операции для лабораторных испытаний.

Требования: USBasp с WinUSB, ATmega328PB. AVR-11B v0.5 поддерживает предусмотренные начальные профили и приводит их к FF D7 F5 FF при полной записи; подробности в инструкции. Полная запись стирает старое приложение и EEPROM. Не подключайте два источника питания. Используйте один программатор за раз.

**При сбое USB-обмена между последовательными прошивками:** дождитесь окончания операции, отключите USBasp от USB-порта ПК и подключите его заново. [Наблюдение и проверенный обходной путь](labs/AVR-11-Factory/USBASP-RECONNECT.md).

[Инструкция и исходники AVR-11B](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/main/labs/AVR-11-Factory) · [Видео демонстрации](https://youtu.be/F8H0DrCYYZw)

## С чего начать

1. [Определить плату и подключение](hardware/README.md).
2. [Установить и проверить Arduino IDE, Arduino AVR Boards или MiniCore](docs/Arduino-IDE.md).
3. [Подключить USBasp](docs/USBasp.md), если требуется ISP.
4. [Работать с памятью через AVRDUDE или AVRDUDESS](docs/AVRDUDE.md).
5. [Разобраться с загрузчиками](docs/Bootloaders.md), если обычная загрузка не работает или требуется восстановление.
6. [Настроить Microchip Studio](docs/Microchip-Studio.md) для C/C++.
7. [Использовать toolchain и Arduino CLI](docs/Toolchain.md).

Начинающим достаточно платы, USB-кабеля с линиями данных и Arduino IDE. Остальные инструменты устанавливаются по необходимости. Не нужно повторять эксперименты предыдущего курса USBasp. Руководства содержат применимые инструкции, без журналов испытаний.

- [Программа дальнейшего изучения](ROADMAP.md)
- [Blink для Arduino IDE](examples/Blink/Blink.ino)
- [Blink на C](examples/Blink_C/main.c)
- [Дополнительные утилиты](tools/README.md)

## NANO-P — факультативные прикладные примеры

[Прикладной курс на ZYA0031 IoT Training Kit](examples/ZYA0031-IoT-Training-Kit/README.md) — факультатив, активное развитие приостановлено с 27.12.2026; не является обязательной частью NANO; одна задача в Arduino IDE/MiniCore и Atmel Studio/AVR-GCC, независимая аппаратная проверка. [Программа P00–P12](examples/ZYA0031-IoT-Training-Kit/COURSE.md) · [производитель и исходный курс](examples/ZYA0031-IoT-Training-Kit/SOURCES.md). [NANO-P00.5 — Processing: UART и временная диаграмма](examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P00/Blink-Control/Processing/README.md) · [видео](https://youtu.be/vwhD4zshabo). Публикации Arduino IDE: [P01 — светофор](examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P01/README.md) (v0.2: 41/41 PASS), [P02 — энергосбережение](examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P02/README.md) (v0.6: повторный аппаратный прогон не опубликован), [P03 — термостат/PID](examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P03/README.md) (v0.3: 24/24 PASS; v0.4: host PASS, аппаратная проверка NOT RUN). P03 также опубликована в Atmel Studio: [C++ / Processing](examples/ZYA0031-IoT-Training-Kit/Atmel-Studio/NANO-P03-AS/README.md) и [C99](examples/ZYA0031-IoT-Training-Kit/Atmel-Studio/NANO-P03-AS-G/README.md). P04–P12 и остальные работы Atmel Studio отложены. [Каталог примеров](examples/README.md).

## Видеокурс NANO — экспериментальная микроархитектура ATmega328PB

Самостоятельный образовательный и исследовательский цикл KONTAKTS. [Программа курса NANO](docs/NANO-COURSE.md).

- NANO-01.0 — [Saleae Logic 2, PulseView, sigrok-cli и Codex MCP — подготовка измерительного стенда](https://youtu.be/EuHW4KbSn9E) · [стенд и подготовка](labs/NANO-01-GPIO/RESULTS.md).
- NANO-01 — [GPIO и машинные команды AVR](labs/NANO-01-GPIO/README.md) · [результаты](labs/NANO-01-GPIO/RESULTS.md) · [видео: digitalWrite, PORTB, PINB, ассемблер и Timer1](https://youtu.be/3xCSLFWAyJU).
- NANO-02 — [CLKPR и системное тактирование ATmega328PB — от Arduino IDE до CLI, API и MCP](https://youtu.be/275291BBSDU) · [пошаговые методические указания](labs/NANO-02-Clock/PRACTICAL-GUIDE.md) · [лабораторная работа и результаты](labs/NANO-02-Clock/README.md).
  - Публикационные материалы: [DOI / Zenodo](https://doi.org/10.5281/zenodo.24885549) · [NotebookLM (презентационные материалы / presentation materials)](https://notebook.google.com/notebook/a5a4c17c-6777-4afd-9923-076e85ec39f4).


## Видеокурс AVR

[Плейлист AVR на YouTube](https://www.youtube.com/playlist?list=PLVoFIRfTAAI7YuGq114TGkFuOenAWNWje) · [вводный обзор Arduino Nano на ATmega328PB](https://www.youtube.com/watch?v=5P_xeyfU9lI) (2:16).

### Лабораторные работы AVR-01–AVR-11

1. [AVR-01: USBasp, переход с libusbK на WinUSB через Zadig](https://www.youtube.com/watch?v=MNa_KX2bzEg) · 21:55.
2. [AVR-02: AVRDUDESS 2.20, чтение Flash, EEPROM, fuse- и lock-битов](https://www.youtube.com/watch?v=i0PSwz7ZnX0) · 47:03.
3. [AVR-03: AVRDUDE 8.3 и PowerShell, резервное копирование, клонирование и восстановление](https://www.youtube.com/watch?v=yFdz_7flXsU) · 48:26.
4. [AVR-04, часть 1: USBasp, Arduino IDE и MiniCore, прошивка ATmega328PB без загрузчика](https://www.youtube.com/watch?v=Z-waO6E8NfI) · 43:01.
5. [AVR-04, часть 2: Urboot на ATmega328PB, прошивка через UART и дизассемблирование](https://www.youtube.com/watch?v=WS_L8BGiF-M) · 39:44.
6. [AVR-05: Microchip Studio и Urboot, ATmega328PB на чистом C без Arduino IDE](https://www.youtube.com/watch?v=YSSrnBgUr5w) · 21:40.
7. [AVR-06: Microchip Studio и USBasp, автоматическое объединение приложения с Urboot](https://www.youtube.com/watch?v=koptu6LSJqk) · 12:10.
8. [AVR-07: AVR GNU Toolchain 4.0.0, установка GCC 15.1.0 и первая компиляция](https://www.youtube.com/watch?v=aU1K_TE_uRo) · 12:39.
9. [AVR-08: MPLAB for VS Code, OpenAI Codex и AVR GNU Toolchain](https://www.youtube.com/watch?v=GC1nk4ypmdc) · 44:07.

10. [AVR-09: ATmega328PB, MPLAB, Codex и Urboot — аппаратные испытания](https://youtu.be/9TX7789VWbs) · BOARD PASS. [Лабораторная работа](labs/AVR-09-MPLAB-PB/README.md).
11. [AVR-10: чтение сигнатуры, fuse и Flash через USBasp и WebUSB](https://youtube.com/shorts/Rq0T9VrpL5s) · Shorts. [Лабораторная работа](labs/AVR-10-WebUSB/README.md).
12. [AVR-11A: запись чистого Urboot через WebUSB](labs/AVR-11-Factory/AVR-11A-RESULTS.md) · HARDWARE ISP PASS; [видео: прошивка Urboot прямо из браузера](https://youtu.be/aUjaJHv8rcU).
13. [AVR-11A | Urboot + InfoBlink — электронный паспорт Arduino Nano ATmega328PB и WebUSB-программатор](https://youtu.be/GYJGBoo96Qk) · [InfoBlink и документация AVR-11](labs/AVR-11-Factory/AVR-11B-README.md).
14. [AVR-11B: собственный локальный WebUSB-программатор Arduino Nano ATmega328PB — Urboot и InfoBlink через USBasp](https://www.youtube.com/watch?v=F8H0DrCYYZw) · Три режима записи: чистый Urboot, отдельно InfoBlink, полный образ. [Лабораторная работа](labs/AVR-11-Factory/AVR-11B-README.md).
15. [AVR-11B-2 — Прошиваем Urboot + InfoBlink через USBasp — полный образ Flash Arduino Nano ATmega328PB](https://youtu.be/1d9NZfH8Ivs) · [документация](labs/AVR-11-Factory/AVR-11B-README.md).

### Лекции по AVR

- [ISP: как на самом деле программируется микроконтроллер](https://www.youtube.com/watch?v=kAfE_9nGTjk) · 25:05. Вводная лекция перед AVR-01.
- [AVR GNU Toolchain 4.0.0: разработка без привязки к IDE](https://www.youtube.com/watch?v=ku94obj75CE) · 27:16. Теория перед лабораторной AVR-07.

- [ATmega328PB: архитектура, память и аппаратная периферия](https://youtu.be/02j07lSs8nQ) — теоретическая лекция, [статья и материалы](articles/README.md).

## Инженерно-учебные статьи и лаборатории

- ISP — [RU](articles/ISP_RU.md) | [EN](articles/ISP_EN.md) | [DOI](https://doi.org/10.5281/zenodo.24698554).
- AVR-07 — AVR GNU Toolchain 4.0.0: [RU](articles/AVR_Toolchain_4_RU.md) | [EN](articles/AVR_Toolchain_4_EN.md) | [DOI](https://doi.org/10.5281/zenodo.24703519).
- AVR-08 — MPLAB for VS Code, OpenAI Codex и AVR GNU Toolchain 4.0.0: [RU](articles/AVR_MPLAB_Codex_RU.md) | [EN](articles/AVR_MPLAB_Codex_EN.md) | [DOI](https://doi.org/10.5281/zenodo.24710114) | [Видео](https://youtu.be/GC1nk4ypmdc) | [Практическое приложение](labs/AVR-08-MPLAB/README.md).

- ATmega328PB — архитектура, память и периферия: [DOI](https://doi.org/10.5281/zenodo.24746544) · [Видео / Video](https://youtu.be/02j07lSs8nQ).

[Оглавление статей](articles/README.md).

## AVR-10 — WebUSB / USBasp

[Стенд чтения и инструкция](labs/AVR-10-WebUSB/README.md) — аппаратная идентификация (v0.3) и полное чтение Flash с независимой проверкой AVRDUDE (v0.1) подтверждены.

## AVR-11 — Urboot + InfoBlink / WebUSB

- [AVR-11A: протокол записи чистого Urboot](labs/AVR-11-Factory/AVR-11A-RESULTS.md) · [Видео: прошивка Urboot прямо из браузера](https://youtu.be/aUjaJHv8rcU).
- [AVR-11A: Urboot + InfoBlink — электронный паспорт](https://youtu.be/GYJGBoo96Qk).
- [AVR-11B: локальные веб-программаторы и запуск Windows](labs/AVR-11-Factory/AVR-11B-README.md) · [Видео](https://www.youtube.com/watch?v=F8H0DrCYYZw).
- [AVR-11B-2 — полный образ Flash через USBasp](https://youtu.be/1d9NZfH8Ivs).
- [Протокол испытаний AVR-11B](labs/AVR-11-Factory/AVR-11B-RESULTS.md).


### NANO-03 — аппаратные таймеры ATmega328PB

- [Лабораторный цикл](labs/NANO-03-Timers/README.md)
- [Видео NANO-03.1–03.2](https://youtu.be/20PJWRaTMWM)
- [Видео R6 — аппаратная синхронизация таймеров (TSM, PSRSYNC, PSRASY)](https://youtu.be/cKCTvFAetlI) · [Методика R6](labs/NANO-03-Timers/R6-Synchronization/README.md)
- [Видео R7 — OCM, Timer3/Timer4, аппаратная логика AND/OR](https://youtu.be/kWpJsNH0zxw) · [Методика R7](labs/NANO-03-Timers/R7-OCM/README.md)
- 03.1 и 03.2: HARDWARE PASS; 03.3–03.6: план (Timer0, Timer1, Timer2, Timer3/4). Каждая часть до 60 минут.


### NANO-04 — аппаратные прерывания ATmega328PB

- [Программа NANO-04](labs/NANO-04-Interrupts/README.md) · [Общая программа NANO](docs/NANO-COURSE.md).
- [NANO-04 — все 16 видео в учебной последовательности](https://aidevelopersmonster.github.io/Arduino-Nano/videos/#interrupts).
- [NANO-04.1 — архитектура прерываний](labs/NANO-04-Interrupts/01-Architecture/README.md) · [Видео](https://youtu.be/3eVZEEbrg7k).
- [NANO-04.2 — INT0 и INT1](labs/NANO-04-Interrupts/02-INT0-INT1/README.md) · **[Скачать PDF NANO-04.2 напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/02-INT0-INT1/NANO-04.2_INT0_INT1_Architecture_and_Laboratory_RU.pdf)** · [Протокол P1–P14](labs/NANO-04-Interrupts/02-INT0-INT1/RESULTS.md) · [Видео P9–P14](https://youtu.be/teEJPiBjg4Y). 14/14 выбранных аппаратных сценариев PASS.
- [NANO-04.3 — PCINT](labs/NANO-04-Interrupts/03-PCINT/README.md): [имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/03-PCINT/index.html?v=03) · [протокол M1–M10](labs/NANO-04-Interrupts/03-PCINT/RESULTS.md) · [видео M1–M10](https://youtu.be/Mop8dy2Ndls) · [PDF напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3_PCINT_Architecture_and_Laboratory_RU.pdf). MODEL FUNCTIONAL PASS; [04.3H: аппаратный практикум](labs/NANO-04-Interrupts/03-PCINT/hardware/README.md); H1–H6, H10 HARDWARE PASS; H7–H9 — расчётные сценарии, аппаратная проверка отложена; этап курса завершён. [Видео](https://youtu.be/6uzG8dATvhY) · [PDF аппаратного практикума](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3H_PCINT_Hardware_Laboratory_RU.pdf).

**NANO-04.6:** [04.6 — Латентность, джиттер, загрузка CPU](labs/NANO-04-Interrupts/06-Latency-Jitter/README.md) · [Видео BROWSER MODEL](https://youtu.be/SbWM5UDDtEc) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/06-Latency-Jitter/index.html).

- NANO-04.5 — [ISR, ABI, машинный код и контекст](labs/NANO-04-Interrupts/05-ISR-Context/README.md) · [Видео](https://youtu.be/Jss7v-m3k1Y) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/05-ISR-Context/index.html).

- NANO-04.4 / 04.4H — [Видео](https://youtu.be/NXcQAPUFYIY) · [Методическое пособие PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/04-Timer-IRQ/NANO-04.4_Timer_IRQ_Architecture_and_Laboratory_RU_series.pdf) · [Браузерный имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/04-Timer-IRQ/index.html?v=1.0) · [Аппаратный стенд](tools/AVR-TimerIRQ-Lab/README.md).

- [NANO-04.7 — Приоритеты и вложенность](labs/NANO-04-Interrupts/07-Priority-Nesting/README.md) · [Видео](https://youtu.be/tj95JuLAj4E).
- [NANO-04.8 — Атомарность, потеря событий и обмен ISR ↔ main](labs/NANO-04-Interrupts/08-Atomicity/README.md) · [Видео](https://youtu.be/QNRGH9GniFI) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/08-Atomicity/NANO-04.8_RU.pdf).
- [NANO-04.9 — IRQ и сон](labs/NANO-04-Interrupts/09-Sleep-IRQ/README.md) · [Видео](https://youtu.be/pCENz9G88L0).
- [NANO-04.10 — Автономная периферия, polling и IRQ](labs/NANO-04-Interrupts/10-Autonomous-Polling-IRQ/README.md) · [Видео](https://youtu.be/t14N87vylHs) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/10-Autonomous-Polling-IRQ/NANO-04.10_RU%20%281%29.pdf).
- **Финал NANO-04:** [Аннотация выхода книги](https://youtu.be/QbjPXEMsYf8) · [Книга «Аппаратные прерывания изнутри» (RU) — DOI / Zenodo](https://doi.org/10.5281/zenodo.25228833).

### NANO-05 — аппаратный PWM ATmega328PB

- **[Открыть имитатор NANO-05.3 — выбор TOP, частоты и разрешения PWM](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-05-PWM/03-PWM-TOP/index.html)** · [Теория и карта регистров](labs/NANO-05-PWM/03-PWM-TOP/01-THEORY.md) · [Практикум P1–P10](labs/NANO-05-PWM/03-PWM-TOP/02-PRACTICE.md). Сравнение пяти таймеров ATmega328PB и подбор TOP по заданной частоте.

- **[Предварительная программа NANO-05](labs/NANO-05-PWM/README.md)** — восемь планируемых работ, начиная с одного периода Fast PWM. [Имитатор 05.1](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-05-PWM/01-Fast-PWM/index.html) · [Практикум P1–P10](labs/NANO-05-PWM/01-Fast-PWM/02-PRACTICE.md) · [Аппаратный план](labs/NANO-05-PWM/01-Fast-PWM/03-HARDWARE-PLAN.md). **P1–P10 MODEL PASS; 5120 экспортированных точек проверено.** [Аппаратная установка и пошаговое повторение WEB/CLI](labs/NANO-05-PWM/01-Fast-PWM/04-HARDWARE-GUIDE.md) · [AVR-PWM-Lab — исходный кандидат](tools/AVR-PWM-Lab/README.md). Сборка и аппаратная приёмка NOT RUN; предыдущие Monitor не изменены.
