# KONTAKTS — видеокурс ATmega328PB в порядке просмотра

**[Открыть видеокаталог для зрителей](https://aidevelopersmonster.github.io/Arduino-Nano/videos/)** · [Канал KONTAKTS](https://www.youtube.com/@KONTAKTS) · [существующий плейлист AVR](https://www.youtube.com/playlist?list=PLVoFIRfTAAI7YuGq114TGkFuOenAWNWje)

Дата ревизии: 16.12.2026. **51 уникальное видео (34 NANO вместе с введением и 17 AVR).** Источники: список YouTube Studio и ссылки, предоставленные автором 11–16.12.2026; [снимок GitHub](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/c95b5a76a4e12f9bddc4d0565c46ae27536b30b7). Порядок — рекомендуемая последовательность изучения по документам GitHub, не дата публикации и не новые номера лабораторных работ. Названия в каталоге описывают темы по источникам, а не гарантируют буквальное совпадение с заголовками YouTube. Пропущенные ссылки явно обозначены. Доступность каждого видео и полный состав канала отдельно не проверены.

Основной маршрут NANO: введение → подготовка измерительного стенда → GPIO → тактирование → таймеры → прерывания. AVR — отдельный маршрут подготовки инструментов. Короткие демонстрации помечены Shorts.

## Введение

| Порядок | Тема | Смотреть | Материалы | Источник URL |
|---:|---|---|---|---|
| 01 | Знакомство с Arduino Nano на ATmega328PB · Обзор | [YouTube](https://youtu.be/5P_xeyfU9lI) | [Документация](../hardware/README.md) | [GitHub](../README.md) |
| 02 | Архитектура, память и аппаратная периферия ATmega328PB · Теория | [YouTube](https://youtu.be/02j07lSs8nQ) | [Документация](../articles/README.md) | [GitHub](../articles/README.md) |


## NANO-01 и NANO-02. Вводы, выводы и тактирование

| Порядок | Тема | Смотреть | Материалы | Источник URL |
|---:|---|---|---|---|
| 03 | Saleae Logic 2, PulseView, sigrok-cli и Codex MCP — подготовка измерительного стенда · NANO-01.0 | [YouTube](https://youtu.be/EuHW4KbSn9E) | [Документация](../labs/NANO-01-GPIO/RESULTS.md) | [GitHub](../labs/NANO-01-GPIO/README.md) |
| 04 | GPIO ATmega328PB — digitalWrite, PORTB, PINB, ассемблер и аппаратный Timer1 · NANO-01 | [YouTube](https://youtu.be/3xCSLFWAyJU) | [Документация](../labs/NANO-01-GPIO/README.md) | [GitHub](../labs/NANO-01-GPIO/README.md) |
| 05 | CLKPR и системное тактирование: от Arduino IDE до CLI, API и MCP · NANO-02 | [YouTube](https://youtu.be/275291BBSDU) | [Документация](../labs/NANO-02-Clock/PRACTICAL-GUIDE.md) | [GitHub](../labs/NANO-02-Clock/README.md) |


## NANO-03. Таймеры

| Порядок | Тема | Смотреть | Материалы | Источник URL |
|---:|---|---|---|---|
| 06 | Пять таймеров и автономность периферии относительно CPU · NANO-03.1–03.2 | [YouTube](https://youtu.be/20PJWRaTMWM) | [Документация](../labs/NANO-03-Timers/README.md) | [GitHub](../labs/NANO-03-Timers/NANO-03-REMAINING-PROGRAMME.md) |
| 07 | Timer0: от аппаратной архитектуры к C и ассемблеру AVR · NANO-03.3H | [YouTube](https://youtu.be/aW0lj1X_FeA) | [Документация](../labs/NANO-03-Timers/03-Timer0/README.md) | [GitHub](../labs/NANO-03-Timers/03-Timer0/README.md) |
| 08 | Timer1 — работа с имитатором · NANO-03.4 | [YouTube](https://youtu.be/Y-E239nb364) | [Документация](../labs/NANO-03-Timers/04-Timer1/README.md) | [GitHub](../labs/NANO-03-Timers/NANO-03-REMAINING-PROGRAMME.md) |
| 09 | Автоматизированное исследование пяти таймеров через Logic 2 API · AVR Peripheral Lab | [YouTube](https://youtu.be/XSVQhPi6m-U) | [Документация](../tools/AVR-Peripheral-Lab/README.md) | [GitHub](../labs/NANO-03-Timers/README.md) |
| 10 | Короткая демонстрация автоматизированного стенда · Shorts | [YouTube](https://youtu.be/KyKOEJJHXkQ) | [Документация](../tools/AVR-Peripheral-Lab/README.md) | [GitHub](../labs/NANO-03-Timers/NANO-03-REMAINING-PROGRAMME.md) |
| 11 | Normal, TEMP и W1C: счётчики и флаги · R5.1 | [YouTube](https://youtu.be/RZnht5VM11U) | [Документация](../labs/NANO-03-Timers/R5.1-Counter-Flags-TEMP/README.md) | [GitHub](../labs/NANO-03-Timers/R5.1-Counter-Flags-TEMP/README.md) |
| 12 | Компараторы A/B, CTC4/12, COM и FOC · R5.2 | [YouTube](https://youtu.be/Cb7n8UJddww) | [Документация](../labs/NANO-03-Timers/R5.2-Compare-CTC-COM-FOC/README.md) | [GitHub](../labs/NANO-03-Timers/R5.2-Compare-CTC-COM-FOC/README.md) |
| 13 | Динамическая перенастройка TOP · R5.3 | [YouTube](https://youtu.be/7wJLqL2b4JQ) | [Документация](../labs/NANO-03-Timers/R5.3-Dynamic-TOP/README.md) | [GitHub](../labs/NANO-03-Timers/R5.3-Dynamic-TOP/README.md) |
| 14 | Внешний счёт · R5.4 | [YouTube](https://youtu.be/LpJuFTtJevc) | [Документация](../labs/NANO-03-Timers/R5.4-External-Clock/README.md) | [GitHub](../labs/NANO-03-Timers/R5.4-External-Clock/README.md) |
| 15 | Input Capture: аппаратное измерение времени и захват событий · R5.5 | [YouTube](https://youtu.be/WdDfmNKllZM) | [Документация](../labs/NANO-03-Timers/R5.5-Input-Capture/README.md) | [GitHub](../labs/NANO-03-Timers/R5.5-Input-Capture/README.md) |
| 16 | Тактовые домены: асинхронный Timer2, ASSR и RTC · R5.6 | [YouTube](https://youtu.be/JeZg380al6k) | [Документация](../labs/NANO-03-Timers/R5.6-Clock-Domains/README.md) | [GitHub](../labs/NANO-03-Timers/R5.6-Clock-Domains/README.md) |
| 17 | TSM, PSRSYNC, PSRASY: аппаратная координация пяти таймеров · R6 | [YouTube](https://youtu.be/cKCTvFAetlI) | [Документация](../labs/NANO-03-Timers/R6-Synchronization/README.md) | [GitHub](../labs/NANO-03-Timers/R6-Synchronization/README.md) |
| 18 | OCM, Timer3 и Timer4: аппаратная логика AND/OR · R7 | [YouTube](https://youtu.be/kWpJsNH0zxw) | [Документация](../labs/NANO-03-Timers/R7-OCM/README.md) | [GitHub](../labs/NANO-03-Timers/R7-OCM/README.md) |

> **Пробел:** [Timer2, Timer3, Timer4 — индивидуальные занятия](../labs/NANO-03-Timers/NANO-03-REMAINING-PROGRAMME.md) — Документация есть; отдельные URL в проверенной карте работ не зафиксированы. Переход к общему стенду не означает, что эти занятия отсутствуют.


## NANO-04. Аппаратные прерывания

В разделе зарегистрировано 16 роликов: введение, лабораторные работы NANO-04.1–04.10 и финальная аннотация опубликованной книги. Номера слева — порядок просмотра в маршруте NANO.

| Порядок | Тема | Длительность | Смотреть | Материалы | Источник URL |
|---:|---|---:|---|---|---|
| 19 | Введение в аппаратные прерывания ATmega328PB · NANO-04 · Введение | 3:42 | [YouTube](https://youtu.be/osfXXHdG5JI) | [Документация](../labs/NANO-04-Interrupts/README.md) | [GitHub](../labs/NANO-04-Interrupts/README.md) |
| 20 | Архитектура системы прерываний · NANO-04.1 | 13:23 | [YouTube](https://youtu.be/3eVZEEbrg7k) | [Документация](../labs/NANO-04-Interrupts/01-Architecture/README.md) | [GitHub](../README.md) |
| 21 | Создаём аппаратный Monitor прерываний AVR Interrupt Lab · NANO-04.2 · Подготовка стенда | 5:25 | [YouTube](https://youtu.be/DY6_YPodPP0) | [Документация](../tools/AVR-Interrupt-Lab/README.md) | [GitHub](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) |
| 22 | INT0/INT1: первое аппаратное испытание · NANO-04.2 · P1 | 6:49 | [YouTube](https://youtu.be/141bcIJpQTA) | [Документация](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) | [GitHub](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) |
| 23 | INT0 и INT1: LOW, CHANGE, FALLING, RISING — аппаратные испытания · NANO-04.2 · P1–P8 | 27:41 | [YouTube](https://youtu.be/gb5IpG6H-gU) | [Документация](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) | [GitHub](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) |
| 24 | INT0/INT1: флаги, маски, CLI/SEI и аппаратные приоритеты · NANO-04.2 · P9–P14 | 4:53 | [YouTube](https://youtu.be/teEJPiBjg4Y) | [Документация](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) | [GitHub](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) |
| 25 | PCINT: четыре группы прерываний, функциональные опыты M1–M10 · NANO-04.3 | 29:12 | [YouTube](https://youtu.be/Mop8dy2Ndls) | [Документация](../labs/NANO-04-Interrupts/03-PCINT/README.md) | [GitHub](../labs/NANO-04-Interrupts/03-PCINT/README.md) |
| 26 | PCINT: аппаратные опыты H1–H10, Monitor и временные диаграммы · NANO-04.3H | — | [YouTube](https://youtu.be/6uzG8dATvhY) | [Документация](../labs/NANO-04-Interrupts/03-PCINT/hardware/README.md) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3H_PCINT_Hardware_Laboratory_RU.pdf) | [GitHub](../labs/NANO-04-Interrupts/03-PCINT/hardware/README.md) |
| 27 | Прерывания пяти таймеров ATmega328PB — теория, имитаторы и аппаратные эксперименты · NANO-04.4 / NANO-04.4H | — | [YouTube](https://youtu.be/NXcQAPUFYIY) | [Документация](../labs/NANO-04-Interrupts/04-Timer-IRQ/README.md) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/04-Timer-IRQ/NANO-04.4_Timer_IRQ_Architecture_and_Laboratory_RU_series.pdf) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/04-Timer-IRQ/index.html?v=1.0) | [GitHub](../labs/NANO-04-Interrupts/04-Timer-IRQ/README.md) |
| 28 | NANO-04.5 — Arduino Nano ATmega328PB ISR, ABI, машинный код и контекст | — | [YouTube](https://youtu.be/Jss7v-m3k1Y) | [Документация](../labs/NANO-04-Interrupts/05-ISR-Context/README.md) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/05-ISR-Context/index.html) · [Аппаратный стенд](../tools/AVR-Context-Lab/README.md) | [GitHub](../labs/NANO-04-Interrupts/05-ISR-Context/README.md) |
| 29 | NANO-04.6 — Латентность, джиттер, загрузка CPU — Программный имитатор ATmega328PB | — | [YouTube](https://youtu.be/SbWM5UDDtEc) | [Документация](../labs/NANO-04-Interrupts/06-Latency-Jitter/README.md) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/06-Latency-Jitter/index.html) · [Сценарий демонстрации](../labs/NANO-04-Interrupts/06-Latency-Jitter/04-VIDEO-DEMO-RU.md) | [GitHub](../labs/NANO-04-Interrupts/06-Latency-Jitter/README.md) |
| 30 | NANO-04.7 — ATmega328PB изнутри: приоритеты и вложенность прерываний | — | [YouTube](https://youtu.be/tj95JuLAj4E) | [Документация](../labs/NANO-04-Interrupts/07-Priority-Nesting/README.md) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/07-Priority-Nesting/index.html) | URL от автора 13.12.2026 |
| 31 | NANO-04.8 — Атомарность, потеря событий и обмен ISR ↔ main | — | [YouTube](https://youtu.be/QNRGH9GniFI) | [Документация](../labs/NANO-04-Interrupts/08-Atomicity/README.md) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/08-Atomicity/index.html) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/08-Atomicity/NANO-04.8_RU.pdf) | URL от автора 16.12.2026 |
| 32 | NANO-04.9 — ATmega328PB изнутри: IRQ, режимы сна и пробуждение процессора | — | [YouTube](https://youtu.be/pCENz9G88L0) | [Документация](../labs/NANO-04-Interrupts/09-Sleep-IRQ/README.md) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/09-Sleep-IRQ/index.html) | URL от автора 14.12.2026 |
| 33 | NANO-04.10 — Автономная периферия, polling и IRQ | — | [YouTube](https://youtu.be/t14N87vylHs) | [Документация](../labs/NANO-04-Interrupts/10-Autonomous-Polling-IRQ/README.md) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/10-Autonomous-Polling-IRQ/index.html) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/10-Autonomous-Polling-IRQ/NANO-04.10_RU%20%281%29.pdf) | URL от автора 16.12.2026 |
| 34 | Итоги NANO-04 — аннотация выхода книги «Аппаратные прерывания изнутри» | — | [YouTube](https://youtu.be/QbjPXEMsYf8) | [Книга (RU) · DOI / Zenodo](https://doi.org/10.5281/zenodo.25228833) · [Раздел курса](../labs/NANO-04-Interrupts/README.md) | URL от автора 16.12.2026 |

## AVR. Инструменты разработки и программирование

| Порядок | Тема | Смотреть | Материалы | Источник URL |
|---:|---|---|---|---|
| 01 | ISP: как на самом деле программируется микроконтроллер · Вводная лекция | [YouTube](https://youtu.be/kAfE_9nGTjk) | [Документация](../articles/README.md) | [GitHub](../README.md) |
| 02 | USBasp: переход с libusbK на WinUSB через Zadig · AVR-01 | [YouTube](https://youtu.be/MNa_KX2bzEg) | [Документация](../docs/USBasp.md) | [GitHub](../README.md) |
| 03 | AVRDUDESS 2.20: чтение Flash, EEPROM, fuse и lock · AVR-02 | [YouTube](https://youtu.be/i0PSwz7ZnX0) | [Документация](../docs/AVRDUDE.md) | [GitHub](../README.md) |
| 04 | AVRDUDE 8.3 и PowerShell: резервное копирование, клонирование, восстановление · AVR-03 | [YouTube](https://youtu.be/yFdz_7flXsU) | [Документация](../docs/AVRDUDE.md) | [GitHub](../README.md) |
| 05 | USBasp, Arduino IDE и MiniCore: прошивка без загрузчика · AVR-04 · часть 1 | [YouTube](https://youtu.be/Z-waO6E8NfI) | [Документация](../docs/Arduino-IDE.md) | [GitHub](../README.md) |
| 06 | Urboot: прошивка через UART и дизассемблирование · AVR-04 · часть 2 | [YouTube](https://youtu.be/WS_L8BGiF-M) | [Документация](../docs/Bootloaders.md) | [GitHub](../README.md) |
| 07 | Microchip Studio и Urboot: ATmega328PB на чистом C · AVR-05 | [YouTube](https://youtu.be/YSSrnBgUr5w) | [Документация](../docs/Microchip-Studio.md) | [GitHub](../README.md) |
| 08 | Microchip Studio и USBasp: объединение приложения с Urboot · AVR-06 | [YouTube](https://youtu.be/koptu6LSJqk) | [Документация](../docs/Microchip-Studio.md) | [GitHub](../README.md) |
| 09 | AVR GNU Toolchain 4.0.0: разработка без привязки к IDE · Теория перед AVR-07 | [YouTube](https://youtu.be/ku94obj75CE) | [Документация](../docs/Toolchain.md) | [GitHub](../README.md) |
| 10 | AVR GNU Toolchain 4.0.0: GCC 15.1.0 и первая компиляция · AVR-07 | [YouTube](https://youtu.be/aU1K_TE_uRo) | [Документация](../docs/Toolchain.md) | [GitHub](../README.md) |
| 11 | MPLAB for VS Code, OpenAI Codex и AVR GNU Toolchain · AVR-08 | [YouTube](https://youtu.be/GC1nk4ypmdc) | [Документация](../labs/AVR-08-MPLAB/README.md) | [GitHub](../README.md) |
| 12 | ATmega328PB, MPLAB, Codex и Urboot: аппаратные испытания · AVR-09 | [YouTube](https://youtu.be/9TX7789VWbs) | [Документация](../labs/AVR-09-MPLAB-PB/README.md) | [GitHub](../README.md) |
| 13 | Чтение сигнатуры, fuse и Flash через USBasp и WebUSB · AVR-10 · Shorts | [YouTube](https://youtu.be/Rq0T9VrpL5s) | [Документация](../labs/AVR-10-WebUSB/README.md) | [GitHub](../README.md) |
| 14 | Прошивка Urboot прямо из браузера: WebUSB + USBasp · AVR-11A · Чистый Urboot | [YouTube](https://youtu.be/aUjaJHv8rcU) | [Документация](../labs/AVR-11-Factory/AVR-11A-RESULTS.md) | [GitHub](../labs/AVR-11-Factory/AVR-11A-RESULTS.md) |
| 15 | Urboot + InfoBlink: электронный паспорт Arduino Nano ATmega328PB · AVR-11A | [YouTube](https://youtu.be/GYJGBoo96Qk) | [Документация](../labs/AVR-11-Factory/AVR-11B-README.md) | [GitHub](../README.md) |
| 16 | Локальный WebUSB-программатор: Urboot и InfoBlink через USBasp · AVR-11B | [YouTube](https://youtu.be/F8H0DrCYYZw) | [Документация](../labs/AVR-11-Factory/AVR-11B-README.md) | [GitHub](../README.md) |
| 17 | Прошиваем Urboot + InfoBlink через USBasp — полный образ Flash Arduino Nano ATmega328PB · AVR-11B-2 | [YouTube](https://youtu.be/1d9NZfH8Ivs) | [Документация](../labs/AVR-11-Factory/AVR-11B-README.md) | [GitHub](../labs/AVR-11-Factory/AVR-11B-README.md) |

## Правило сопровождения

Номер работы NANO/AVR не является порядковым номером видео. При поступлении точного URL регистрировать идентификатор видео, тему, связь с лабораторной работой, место просмотра и источник. Дедупликация по 11-символьному ID YouTube. Новые ролики не помещать произвольно в середину; место определяется содержательной зависимостью. При изменении порядка обновлять каталог и веб-страницу синхронно. Не переносить отдельное видео на другой номер работы без подтверждения. Не заявлять, что изменён нативный плейлист YouTube, если операция в YouTube не выполнена.
