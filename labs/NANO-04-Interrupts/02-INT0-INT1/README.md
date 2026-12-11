# NANO-04.2 — INT0 и INT1: архитектура, управление и приоритеты

**[Открыть видео раздела NANO-04 в порядке просмотра](https://aidevelopersmonster.github.io/Arduino-Nano/videos/#interrupts)** · [Каталог с источниками](../../../docs/VIDEO-INDEX-RU.md).

А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196  
11.12.2026 · **14/14 выбранных аппаратных сценариев PASS**

## Методическое пособие v1.0 RU

**[Скачать PDF NANO-04.2 напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/02-INT0-INT1/NANO-04.2_INT0_INT1_Architecture_and_Laboratory_RU.pdf)** · [Открыть PDF на GitHub](NANO-04.2_INT0_INT1_Architecture_and_Laboratory_RU.pdf) · [Протокол испытаний](RESULTS.md).

35 страниц: теория, регистры и битовые карты, C/ASM, стенд, практикум P1–P14, фактические временные диаграммы и итоги.

## Видео

- [P1 — первое аппаратное испытание](https://youtu.be/141bcIJpQTA).
- [P9–P14 — управление прерываниями, EIMSK, EIFR, CLI, SEI, аппаратные приоритеты](https://youtu.be/teEJPiBjg4Y).

## Исходники и воспроизведение

- [AVR Interrupt Lab — Monitor v0.1.0](../../../tools/AVR-Interrupt-Lab/README.md).
- [Автоматизация P9–P14: Python](run_p9_p14.py) · [PowerShell](Run-P9-P14.ps1).
- [Предыдущий раздел NANO-04.1](../01-Architecture/README.md) · [Программа NANO-04](../README.md).

P1–P8: четыре режима двух каналов. P9–P14: маски, глобальное разрешение, накопление флага, W1C, независимость и приоритет. Следующий раздел NANO-04.3 — PCINT (PLAN). Интерактивный сегментированный захват и аппаратная отладка ATmega128A/JTAG — отдельные направления развития, не результаты текущей приёмки.
