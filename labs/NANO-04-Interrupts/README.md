# NANO-04 — Аппаратные прерывания ATmega328PB

**[Открыть видео раздела NANO-04 в порядке просмотра](https://aidevelopersmonster.github.io/Arduino-Nano/videos/#interrupts)** · [Каталог с источниками](../../docs/VIDEO-INDEX-RU.md).

## Видеоматериалы: порядок просмотра

1. [Введение в аппаратные прерывания ATmega328PB](https://youtu.be/osfXXHdG5JI) — 3:42.
2. [Архитектура системы прерываний](https://youtu.be/3eVZEEbrg7k) — 13:23.
3. [Создаём аппаратный Monitor прерываний AVR Interrupt Lab](https://youtu.be/DY6_YPodPP0) — 5:25.
4. [INT0/INT1: первое аппаратное испытание](https://youtu.be/141bcIJpQTA) — 6:49.
5. [INT0 и INT1: LOW, CHANGE, FALLING, RISING — аппаратные испытания](https://youtu.be/gb5IpG6H-gU) — 27:41.
6. [INT0/INT1: флаги, маски, CLI/SEI и аппаратные приоритеты](https://youtu.be/teEJPiBjg4Y) — 4:53.
7. [PCINT: четыре группы прерываний, функциональные опыты M1–M10](https://youtu.be/Mop8dy2Ndls) — 29:12.
8. [NANO-04.3H — PCINT: аппаратные опыты H1–H10, Monitor и временные диаграммы](https://youtu.be/6uzG8dATvhY) · [аппаратный практикум](03-PCINT/hardware/README.md) · [PDF аппаратного практикума](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3H_PCINT_Hardware_Laboratory_RU.pdf).
9. [NANO-04.4 — Прерывания пяти таймеров ATmega328PB — теория, имитаторы и аппаратные эксперименты](https://youtu.be/NXcQAPUFYIY) · [практикум](04-Timer-IRQ/README.md) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/04-Timer-IRQ/NANO-04.4_Timer_IRQ_Architecture_and_Laboratory_RU_series.pdf).
10. [NANO-04.5 | Arduino Nano ATmega328PB ISR, ABI, машинный код и контекст](https://youtu.be/Jss7v-m3k1Y) · [Практикум](05-ISR-Context/README.md).
11. [NANO-04.6 — Латентность, джиттер, загрузка CPU | Программный имитатор ATmega328PB](https://youtu.be/SbWM5UDDtEc) · [Практикум](06-Latency-Jitter/README.md) · [Сценарий демонстрации](06-Latency-Jitter/04-VIDEO-DEMO-RU.md).
12. [NANO-04.7 — ATmega328PB изнутри: приоритеты и вложенность прерываний](https://youtu.be/tj95JuLAj4E) · [Практикум](07-Priority-Nesting/README.md).
13. [NANO-04.8 — Атомарность, потеря событий и обмен ISR ↔ main](https://youtu.be/QNRGH9GniFI) · [Практикум](08-Atomicity/README.md) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/08-Atomicity/NANO-04.8_RU.pdf).
14. [NANO-04.9 — ATmega328PB изнутри: IRQ, режимы сна и пробуждение процессора](https://youtu.be/pCENz9G88L0) · [Практикум](09-Sleep-IRQ/README.md).
15. [NANO-04.10 — Автономная периферия, polling и IRQ](https://youtu.be/t14N87vylHs) · [Практикум](10-Autonomous-Polling-IRQ/README.md) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/10-Autonomous-Polling-IRQ/NANO-04.10_RU%20%281%29.pdf).
16. [Итоги NANO-04 — аннотация выхода книги «Аппаратные прерывания изнутри»](https://youtu.be/QbjPXEMsYf8) · **[Русская редакция книги — DOI / Zenodo](https://doi.org/10.5281/zenodo.25228833)**.

Видеоматериалы: 16 роликов. Видеоряд NANO-04 завершён; состояние аппаратных проверок приведено отдельно ниже.

А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196  
v0.2 · 11.12.2026 · 04.1 MODEL PASS; 04.2 HARDWARE PASS (14/14 выбранных сценариев)

Продолжение [NANO-03](../NANO-03-Timers/README.md), [программа NANO](../../docs/NANO-COURSE.md). NANO-05 — PWM. R4 NANO-03 остаётся отдельной открытой задачей.

| Работа | Предмет | Состояние |
|---|---|---|
| [04.1](01-Architecture/README.md) | Архитектура IRQ: флаги, маски, векторы, PC/SP/SREG | MODEL PASS |
| [04.2](02-INT0-INT1/README.md) | INT0/INT1 · [Скачать PDF NANO-04.2 напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/02-INT0-INT1/NANO-04.2_INT0_INT1_Architecture_and_Laboratory_RU.pdf) · [Протокол](02-INT0-INT1/RESULTS.md) · [Видео](https://youtu.be/teEJPiBjg4Y) | 14/14 HARDWARE PASS (выбранные сценарии) |
| [04.3](03-PCINT/README.md) | PCINT, четыре группы · [PDF 04.3H](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3H_PCINT_Hardware_Laboratory_RU.pdf) · [Видео 04.3H](https://youtu.be/6uzG8dATvhY) | MODEL PASS; HARDWARE PASS (H1–H6, H10; 8/8 захватов, 857/857 сравнений); H7–H9 отложены; этап курса завершён |
| [04.4](04-Timer-IRQ/README.md) | IRQ пяти таймеров · [Видео](https://youtu.be/NXcQAPUFYIY) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/04-Timer-IRQ/NANO-04.4_Timer_IRQ_Architecture_and_Laboratory_RU_series.pdf) | **BROWSER v1.0 MODEL PASS; [MCU PASS 15/15](04-Timer-IRQ/hardware/batch-2026-12-11/RESULTS.md); [H6–H7 PASS 83/83](04-Timer-IRQ/hardware/H6-H7-2026-12-11/RESULTS.md); 34 физических строба, частичная идентификация; H3 отложен** |
| [04.5](05-ISR-Context/README.md) | ISR, ABI, машинный код и контекст · [Видео](https://youtu.be/Jss7v-m3k1Y) | BROWSER v1.0 MODEL PASS (14/14 + [M2](05-ISR-Context/MODEL-ACCEPTANCE.md)); [HARDWARE PASS_SELECTED_SCOPE 3/3, 63/63](05-ISR-Context/hardware/2026-12-12/RESULTS.md) |
| [04.6](06-Latency-Jitter/README.md) | Латентность, джиттер, загрузка CPU · [Видео BROWSER MODEL](https://youtu.be/SbWM5UDDtEc) | BROWSER v0.1.0 CORE TESTS PASS 14/14; UI pending; [HARDWARE PASS_SELECTED_SCOPE H1–H5](06-Latency-Jitter/hardware/2026-12-12/) (6 сценариев, H4a — отдельная проверка CSV); H6 RESEARCH OPEN; МУ/итоговое видео предстоят |
| [04.7](07-Priority-Nesting/README.md) | Конкуренция запросов, приоритеты, вложенность · [Видео](https://youtu.be/tj95JuLAj4E) | MODEL 17/17; P4 PASS; [H4 WEB PASS](07-Priority-Nesting/hardware/2026-12-13/H4-WEB/ACCEPTANCE.md); CLI PASS_SELECTED_SCOPE 7/7; МУ v1.0 RU подготовлены |
| [04.8](08-Atomicity/README.md) | Атомарность, потеря событий, обмен с main · [Видео](https://youtu.be/QNRGH9GniFI) | CORE 22/22; [P2 PASS](08-Atomicity/model/2026-12-13/ACCEPTANCE.md); HARDWARE PLAN |
| [04.9](09-Sleep-IRQ/README.md) | IRQ и sleep · [Видео](https://youtu.be/pCENz9G88L0) | CORE 24/24; [P3 PASS](09-Sleep-IRQ/model/2026-12-14/ACCEPTANCE.md); WEB 1/1, CLI 10/10, 285/285 проверок MCU (локальная приёмка); МУ v1.0 RU подготовлены |
| [04.10](10-Autonomous-Polling-IRQ/README.md) | Автономная периферия, polling, IRQ · [Видео](https://youtu.be/t14N87vylHs) | MODEL PASS 24/24; [P8](10-Autonomous-Polling-IRQ/model/2026-12-14/ACCEPTANCE.md); HARDWARE PLAN |

Методика: теория → регистровая карта → имитатор → C/ASM и листинг → физический эксперимент → воспроизводимые результаты. Детализация 04.3–04.10 предварительная. Старый AVR Peripheral Lab работает с отключёнными глобальными прерываниями; его не изменяем. Отдельная прошивка, подключение и физические опыты требуют согласования. Urboot и fuse сохраняем. 2 MS/s при 16 МГц соответствует восьми номинальным тактам CPU на отсчёт, поэтому не позволяет непосредственно разрешить отдельные такты.

**Предыдущая работа — [NANO-04.5: ISR, ABI, машинный код и контекст](05-ISR-Context/README.md).** [Открыть имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/05-ISR-Context/index.html) · [Практикум](05-ISR-Context/02-PRACTICE.md). NANO-04.4 принята по выполненной программе; H3 Input Capture отложен.

**NANO-04.3H:** [HARDWARE PASS по выполненной программе](03-PCINT/hardware/README.md), [протокол](03-PCINT/hardware/batch-2026-12-11/RESULTS.md); H7–H9 — расчётные сценарии, проверка отложена.

**Завершённая учебная работа — [NANO-04.6: Латентность, джиттер, загрузка CPU](06-Latency-Jitter/README.md).** [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/06-Latency-Jitter/index.html) · [Теория](06-Latency-Jitter/01-THEORY.md) · [Практикум](06-Latency-Jitter/02-PRACTICE.md). CORE TESTS PASS 14/14; H1–H5 выполнены по выбранному объёму; отдельная исследовательская ветка H6 открыта.

**NANO-04.6H:** [AVR Timing Lab v0.1.0](../../tools/AVR-Timing-Lab/README.md) — сборка принята, шесть физических сценариев выполнены; H4a проверен отдельно.

**Исследование NANO-04.6H6:** [препринт v0.1, DOI 10.5281/zenodo.25134882](https://doi.org/10.5281/zenodo.25134882); причина однотактного расхождения открыта. [Решение о продолжении курса](06-Latency-Jitter/README.md): сначала единое МУ и итоговое видео 04.6, затем 04.7 → 04.8 → 04.9 → 04.10. H6 не блокирует учебную последовательность; дополнительные опыты при содержательной связи, только автоматизированно.

**NANO-04.7 — [завершена по выбранной программе](07-Priority-Nesting/README.md).** [Видео](https://youtu.be/tj95JuLAj4E) · [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/07-Priority-Nesting/index.html). Следующий этап: NANO-04.8.

## Стандарт интерфейса учебных имитаторов — 13.12.2026

Все новые и обновляемые имитаторы должны объяснять технические термины непосредственно в интерфейсе: английская расшифровка, русский перевод, назначение, а для регистров и битов — адрес, позиция и маска, если применимо. Подсказка при наведении, фокусе клавиатуры или касании; закрытие Esc. Пунктирное подчёркивание обозначает термин. Динамические таблицы и журнал тоже должны поддерживать пояснения. Словарь не должен менять модель, вычисления и формат результатов. Офлайн-работа сохраняется. В 04.6 и 04.7 добавлены 97 терминов; подсказки 04.7 проверены автором в реальном браузере. Ручной опыт 04.7 ограничен P4 по решению автора; остальные сценарии доступны для самостоятельной и автоматизированной проверки.
