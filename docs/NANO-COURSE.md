# NANO — экспериментальная микроархитектура ATmega328PB

**[Открыть видеокурс NANO в порядке просмотра](https://aidevelopersmonster.github.io/Arduino-Nano/videos/#intro)** · [Каталог с источниками](VIDEO-INDEX-RU.md).

Редакция 0.6, 2026-12-11. Зафиксированная предварительная программа, восстановленная из исходного плана, предоставленного автором проекта. Статус: PLAN. Это отдельный цикл исследований архитектуры микроконтроллера, а не продолжение разработки программаторов AVR.

**[Минимальный стандарт представления информации лабораторных работ](NANO-INTERFACE-STANDARD.md)** · эталон NANO-05.3, применим также к аппаратным панелям.

## 1. Программа

| Работа | Тема | Предмет исследования | Состояние |
|---|---|---|---|
| NANO-01 | GPIO и машинные команды | Связь между программным кодом, инструкцией и физическим сигналом | Функциональные опыты выполнены; предельные измерения открыты |
| NANO-02 | Тактирование | CLKPR, предделители, реальные частоты | HARDWARE PASS; учебный этап закрыт 06.12.2026 |
| NANO-03 | Аппаратные таймеры | Автономность периферии относительно CPU; программная шкала времени (delay/millis) | R5–R7: выбранные опыты приняты; комплектность R4 открыта |
| [NANO-04](../labs/NANO-04-Interrupts/README.md) | Прерывания | Задержка реакции, сохранение контекста, джиттер | 04.1 MODEL PASS; 04.2: 14/14 выбранных аппаратных сценариев PASS; 04.3 MODEL FUNCTIONAL PASS; PCINT2 H1–H6/H10 HARDWARE PASS; H7–H9 DEFERRED; 04.4 BROWSER v1.0 MODEL PASS; [04.4H MCU PASS 15/15, 15 физических стробов (неполная идентификация)](../labs/NANO-04-Interrupts/04-Timer-IRQ/hardware/batch-2026-12-11/RESULTS.md); [H6–H7 PASS 83/83, 19 стробов](../labs/NANO-04-Interrupts/04-Timer-IRQ/hardware/H6-H7-2026-12-11/RESULTS.md); H3 отложен |
| [NANO-05](../labs/NANO-05-PWM/README.md) | PWM | Аппаратное формирование сигналов: частота, заполнение, TOP/буферизация, многоканальность | PRELIMINARY PLAN; [05.1](../labs/NANO-05-PWM/01-Fast-PWM/README.md) BROWSER MODEL CANDIDATE, 5159/5159 CORE PASS; HARDWARE NOT RUN |
| NANO-06 | USART | Буферизация, пропускная способность, загрузка CPU; влияние CLKPR на baud | План |
| NANO-07 | SPI | Синхронный обмен и аппаратная автономность | План |
| NANO-08 | TWI/I²C | Аппаратный конечный автомат протокола | План |
| NANO-09 | SAR ADC | Разрешение, точность, шум, пропущенные коды | План |
| NANO-10 | EEPROM | Организация записи и аппаратный контроллер | План |
| NANO-11 | Watchdog и Sleep | Независимые тактовые домены | План |
| NANO-12 | Расширения ATmega328PB | Исследование возможностей, отсутствующих в ATmega328P | План |

Это предварительная программа, а не обязательство выполнить все двенадцать работ. Уточнения и изменения фиксируются здесь явно; нумерация не пересекается с AVR-XX. Подготовка программаторов, чтение UID для производственного журнала и миграция fuse — отдельные задачи инструментального направления.

### Видеоматериалы практических работ NANO

- NANO-01.0 — [Saleae Logic 2, PulseView, sigrok-cli и Codex MCP — подготовка измерительного стенда](https://youtu.be/EuHW4KbSn9E) · [стенд и подготовка](../labs/NANO-01-GPIO/RESULTS.md).
- NANO-01 — [GPIO ATmega328PB: digitalWrite, PORTB, PINB, ассемблер и аппаратный Timer1](https://youtu.be/3xCSLFWAyJU) · [методика](../labs/NANO-01-GPIO/README.md) · [результаты](../labs/NANO-01-GPIO/RESULTS.md).

- NANO-02 — [CLKPR и системное тактирование ATmega328PB](https://youtu.be/275291BBSDU) · [методические указания](../labs/NANO-02-Clock/PRACTICAL-GUIDE.md) · [экспериментальный отчёт](../labs/NANO-02-Clock/README.md).
  - Публикационные материалы: [DOI / Zenodo](https://doi.org/10.5281/zenodo.24885549) · [NotebookLM (презентационные материалы / presentation materials)](https://notebook.google.com/notebook/a5a4c17c-6777-4afd-9923-076e85ec39f4).


## 2. Методология

Каждая работа исследует аппаратную функцию на пяти уровнях:

1. **Математическая и функциональная модель.** Что должен делать аппаратный блок.
2. **Регистровая модель.** Управление аппаратурой через регистры.
3. **Машинная модель.** C → ELF → дизассемблирование → инструкции AVR.
4. **Физический эксперимент.** Осциллограф, логический анализатор, измерения.
5. **Воспроизводимый результат.** Исходный код, протокол, измерения, выводы.

Цель — экспериментальная микроархитектура, а не демонстрация вызовов Arduino API. Сопоставлять теоретические прогнозы, машинный код и измерения; не выдавать прогнозы за измеренные значения. Arduino API допустим как объект сравнения. Использовать освоенные средства инструментальной серии, не повторяя её без необходимости.

### Обязательный стандарт описания регистров / Register documentation standard

Принято 06.12.2026, начиная с NANO-03.4. Основная задача — объяснить, зачем нужен аппаратный блок, как он работает и как программист им управляет.

- При первом упоминании регистра в каждом самостоятельном пособии приводить символ, полное английское название по документации конкретного MCU, русский перевод, разрядность, адрес данных (hex), I/O-адрес при наличии, назначение и особенности доступа (R/W, W1C, strobe и т. п.). Для 16-битного регистра отдельно указывать адреса L/H и порядок доступа.
- Для используемых полей и флагов раскрывать английское название, русский смысл, номер бита/диапазон, маску и аппаратный эффект. Различать адрес регистра и номер бита.
- На схемах регистров и в имитаторах указывать английские названия и адреса; для компактных элементов использовать подпись или раскрываемую справку. В RU/EN методичках и сопоставлениях C/ASM применять одинаковые обозначения.
- Для классической AVR различать data address и короткий I/O address: для data 0x20–0x5F I/O = data − 0x20; IN/OUT работают с I/O 0x00–0x3F, SBI/CBI/SBIS/SBIC — с нижними 0x00–0x1F. Для extended I/O короткий адрес недоступен. Не называть отображённые периферийные регистры ячейками SRAM.
- Проверять адреса и поля по документации именно ATmega328PB и при возможности по iom328pb.h установленного toolchain; учебный ASM отличать от реального дизассемблирования.
- Источник: [Microchip ATmega328PB, Register Summary](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-05F454E7-6DE3-4D77-9C23-FEBE05568812.html).

Начиная со следующего имитатора (после NANO-03.4), для управляющих элементов и полей регистров предусматривать всплывающие или доступные по фокусу подсказки: полное английское название, адрес, номер бита/маска, русский смысл и действие. Не изменять уже принятую версию Timer1 только ради этой функции.

### Инструментальный и архивный принцип

GUI — демонстрация, CLI — воспроизводимость, API/MCP — автоматизация. Осваивать среды по мере необходимости; не повторять все инструменты в каждой работе. Скетчи и программы снабжать авторской шапкой (Малачевский А. А., KONTAKTS, ORCID 0009-0008-6009-3196, номер, версия, назначение, подключение, ожидаемые результаты). Единая временная папка Desktop/NANO с подпапками работ. Постоянный архив — GitHub и Google Drive; сохранять успешные исходники, протоколы и измерения, а не промежуточные ошибки, кроме целевых отрицательных сценариев. Существенные ограничения измерений не скрывать. Удалять локальные материалы только после проверки переноса.

## 3. Теоретическая и инструментальная база

- [ATmega328PB — архитектура, память и аппаратная периферия](https://doi.org/10.5281/zenodo.24746544).
- [Видеолекция](https://youtu.be/02j07lSs8nQ).
- [Программа инструментальной серии AVR](../ROADMAP.md).
- [Arduino IDE и MiniCore](Arduino-IDE.md).
- [Toolchain](Toolchain.md).
- [AVR-11B — WebUSB-программаторы и эталонная прошивка](../labs/AVR-11-Factory/AVR-11B-README.md).

## 4. Точка возобновления

**Текущая работа — [NANO-04.6: Латентность, джиттер, загрузка CPU](../labs/NANO-04-Interrupts/06-Latency-Jitter/README.md).** [Видео BROWSER MODEL](https://youtu.be/SbWM5UDDtEc). BROWSER v0.1.0 CORE TESTS PASS 14/14; ручная браузерная приёмка полностью не подтверждена; HARDWARE PASS_SELECTED_SCOPE H1–H5 (6 сценариев, H4a — отдельная проверка CSV); МУ и итоговое видео предстоят. [Самостоятельный препринт H6, DOI 10.5281/zenodo.25134882](https://doi.org/10.5281/zenodo.25134882). Причина расхождения открыта; исследование не блокирует курс. После МУ и видео — 04.7, затем 04.8–04.10.

**Предыдущая работа — [NANO-04.5: ISR, ABI, машинный код и контекст](../labs/NANO-04-Interrupts/05-ISR-Context/README.md).** [Видео](https://youtu.be/Jss7v-m3k1Y). [Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/05-ISR-Context/index.html). BROWSER v1.0 MODEL PASS 14/14 + [M2](../labs/NANO-04-Interrupts/05-ISR-Context/MODEL-ACCEPTANCE.md); [04.5H HARDWARE PASS_SELECTED_SCOPE, 3/3, 63/63, 3 физических захвата](../labs/NANO-04-Interrupts/05-ISR-Context/hardware/2026-12-12/RESULTS.md). 04.4 завершена по принятому объёму; CAP не принят.

**NANO-04.4 / 04.4H:** [Видео](https://youtu.be/NXcQAPUFYIY) · [методическое пособие v1.0 RU](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/04-Timer-IRQ/NANO-04.4_Timer_IRQ_Architecture_and_Laboratory_RU_series.pdf) · [аппаратно-программный комплекс](../tools/AVR-TimerIRQ-Lab/README.md).

**[NANO-04 — все 16 видео в учебной последовательности](https://aidevelopersmonster.github.io/Arduino-Nano/videos/#interrupts).** 16.12.2026: [04.8 — атомарность](https://youtu.be/QNRGH9GniFI) · [04.10 — автономная периферия, polling и IRQ](https://youtu.be/t14N87vylHs) · [финальная аннотация книги](https://youtu.be/QbjPXEMsYf8) · [книга (RU), DOI / Zenodo](https://doi.org/10.5281/zenodo.25228833). Видеоряд завершён; сведения об аппаратной приёмке сохраняются отдельно.

**NANO-04.3 — [PCINT](../labs/NANO-04-Interrupts/03-PCINT/README.md), [M1–M10 MODEL FUNCTIONAL PASS](../labs/NANO-04-Interrupts/03-PCINT/RESULTS.md) · [видео M1–M10](https://youtu.be/Mop8dy2Ndls); [PDF напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3_PCINT_Architecture_and_Laboratory_RU.pdf); [NANO-04.3H — PCINT2 HARDWARE PASS](../labs/NANO-04-Interrupts/03-PCINT/hardware/README.md), [H3–H6/H10](../labs/NANO-04-Interrupts/03-PCINT/hardware/batch-2026-12-11/RESULTS.md), H10=B; H7–H9 отложены. [Видео 04.3H](https://youtu.be/6uzG8dATvhY) · [PDF аппаратного практикума](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3H_PCINT_Hardware_Laboratory_RU.pdf). NANO-04.1: [архитектура прерываний](../labs/NANO-04-Interrupts/01-Architecture/README.md), функциональная модель PASS. NANO-04.2: [INT0/INT1](../labs/NANO-04-Interrupts/02-INT0-INT1/README.md), 14/14 выбранных аппаратных сценариев PASS; [Скачать PDF NANO-04.2 напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/02-INT0-INT1/NANO-04.2_INT0_INT1_Architecture_and_Laboratory_RU.pdf) · [протокол](../labs/NANO-04-Interrupts/02-INT0-INT1/RESULTS.md) · [видео](https://youtu.be/teEJPiBjg4Y). NANO-03 — выбранные опыты R5–R7 завершены; R4 открыт.** NANO-01: [руководство](../labs/NANO-01-GPIO/README.md), [результаты](../labs/NANO-01-GPIO/RESULTS.md). NANO-02: [руководство и итоги](../labs/NANO-02-Clock/README.md), основной эксперимент закрыт 06.12.2026. Протокол результата сформирован из сообщений автора; исходные локальные артефакты требуют переноса. Не менять загрузчик и fuse без отдельной задачи.

## 5. Факультативы и перенос тем

- NANO-02F — динамическая смена CLKPR; самостоятельная необязательная работа.
- Влияние CLKPR на delay()/millis() — NANO-03, на UART — NANO-06.
- AVR-GCC bare metal и VS Code — самостоятельный факультатив инструментального направления, без нового номера обязательного цикла.

- [NANO-P — ZYA0031 IoT Training Kit](../examples/ZYA0031-IoT-Training-Kit/README.md) — факультативные прикладные примеры. С 27.12.2026 активная работа приостановлена; материалы P00–P03 и план P04–P12 сохранены. Основной курс NANO развивается независимо.

Факультативы не блокируют основную последовательность. Работы могут быть временно отложены ради других проектов; данная точка возобновления сохраняет исходную последовательность.


### NANO-03 — аппаратные таймеры ATmega328PB

- [Лабораторный цикл](../labs/NANO-03-Timers/README.md)
- [Видео NANO-03.1–03.2](https://youtu.be/20PJWRaTMWM)
- 03.1–03.3: HARDWARE PASS для испытанных конфигураций; [03.4 Timer1](../labs/NANO-03-Timers/04-Timer1/README.md): имитатор и методички RU/EN, аппаратный опыт предстоит; 03.5–03.6: план (Timer2, Timer3/4). Каждая часть до 60 минут.

- [R6 — синхронизация, PDF](../labs/NANO-03-Timers/R6-Synchronization/NANO-03_R6_Timer_Synchronization_RU.pdf) · [Видео](https://youtu.be/cKCTvFAetlI).
- [R7 — OCM, результаты](../labs/NANO-03-Timers/R7-OCM/RESULTS.md) · [PDF](../labs/NANO-03-Timers/R7-OCM/NANO-03_R7_Output_Compare_Modulator_RU.pdf) · [Видео](https://youtu.be/kWpJsNH0zxw).
