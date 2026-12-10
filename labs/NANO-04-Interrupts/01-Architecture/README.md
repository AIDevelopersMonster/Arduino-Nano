# NANO-04.1 — Архитектура прерываний ATmega328PB

А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196  
v0.1 · 10.12.2026 · THEORY / MODEL; HARDWARE NOT RUN

[Программа](../README.md) · [Практикум](02-PRACTICE.md) · [Имитатор](index.html)

## 1. Событие и процессор

Аппаратное событие, флаг, индивидуальная маска и глобальное разрешение — разные сущности. Для запоминаемого флага F и индивидуального разрешения E запрос допустим при F AND E AND SREG.I. Это не формула задержки. Уровневые источники имеют собственную семантику. Флаг не является очередью: несколько событий до обслуживания могут слиться в один запрос.

```mermaid
flowchart TD
 A[Аппаратное событие] --> B[Флаг или активное условие]
 B --> C[Индивидуальная маска]
 C --> D[SREG.I]
 D --> E[Выбор допустимого вектора]
 E --> F[CPU: адрес возврата в стек, I=0]
 F --> G[Вектор и ISR]
 G --> H[Программное восстановление контекста]
 H --> J[RETI]
```

OC-выход таймера может работать без IRQ. Polling — программная проверка состояния; IRQ — аппаратная передача управления CPU. Функциональная схема не является топологией кристалла.

## 2. Регистровая карта

Все регистры 8 бит, SP — пара байтов с 12 реализованными битами. Data address отличается от I/O address. IN/OUT доступны в I/O 0x00–0x3F, SBI/CBI — 0x00–0x1F.

| Регистр | Полное название / назначение | Data | I/O | Доступ |
|---|---|---|---|---|
| SREG | Status Register / состояние CPU | 0x5F | 0x3F | R/W, аппаратное управление I |
| SPL / SPH | Stack Pointer Low / High / указатель стека | 0x5D / 0x5E | 0x3D / 0x3E | R/W, аппаратное изменение |
| MCUCR | MCU Control Register / управление MCU | 0x55 | 0x35 | R/W, специальные последовательности |
| EIFR | External Interrupt Flag Register / флаги INT | 0x3C | 0x1C | W1C |
| EIMSK | External Interrupt Mask Register / маски INT | 0x3D | 0x1D | R/W |
| TIFR0 | Timer/Counter0 Interrupt Flag Register | 0x35 | 0x15 | W1C |
| TIMSK0 | Timer/Counter0 Interrupt Mask Register | 0x6E | — | R/W |
| TIFR1 | Timer/Counter1 Interrupt Flag Register | 0x36 | 0x16 | W1C |
| TIMSK1 | Timer/Counter1 Interrupt Mask Register | 0x6F | — | R/W |

### SREG

| 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0 |
|---|---|---|---|---|---|---|---|
| I | T | H | S | V | N | Z | C |
| 0x80 | 0x40 | 0x20 | 0x10 | 0x08 | 0x04 | 0x02 | 0x01 |

I — Global Interrupt Enable, глобальное разрешение; T — Bit Copy Storage; H — Half Carry; S — Sign (N xor V); V — Two's Complement Overflow; N — Negative; Z — Zero; C — Carry. SREG не сохраняется автоматически.

### Timer1

| Бит | 5 | 2 | 1 | 0 |
|---|---|---|---|---|
| TIFR1 | ICF1 | OCF1B | OCF1A | TOV1 |
| TIMSK1 | ICIE1 | OCIE1B | OCIE1A | TOIE1 |
| Маска | 0x20 | 0x04 | 0x02 | 0x01 |

Input Capture — захват; Output Compare — сравнение; Overflow — переполнение. Например OCF1A/OCIE1A — флаг/разрешение сравнения A. TOV0/TOIE0 — бит 0, 0x01. EIFR.INTF0/EIMSK.INT0 — бит 0, 0x01, флаг/разрешение INT0; INT1 — бит 1, 0x02. Модель INT0 фронтовая. W1C: запись TIFR1 = _BV(OCF1A) очищает выбранный флаг; не применять OR read-modify-write. Для представленных источников принятие соответствующего вектора очищает флаг.

## 3. Таблица векторов

45 позиций, RESET + 44 IRQ, 18 таймерных векторов. Адреса для таблицы в начале Flash, словный адрес и смещение в байтах. Названия нормализованы по источникам, имена макросов avr-libc проверить по установленному заголовку. Приоритет среди допустимых запросов — меньший адрес.

| № datasheet | Индекс | Word address | Byte offset | Источник |
|---:|---:|---|---|---|
| 1 | 0 | 0x0000 | 0x0000 | RESET |
| 2 | 1 | 0x0002 | 0x0004 | INT0 |
| 3 | 2 | 0x0004 | 0x0008 | INT1 |
| 4 | 3 | 0x0006 | 0x000C | PCINT0 |
| 5 | 4 | 0x0008 | 0x0010 | PCINT1 |
| 6 | 5 | 0x000A | 0x0014 | PCINT2 |
| 7 | 6 | 0x000C | 0x0018 | WDT |
| 8 | 7 | 0x000E | 0x001C | TIMER2_COMPA |
| 9 | 8 | 0x0010 | 0x0020 | TIMER2_COMPB |
| 10 | 9 | 0x0012 | 0x0024 | TIMER2_OVF |
| 11 | 10 | 0x0014 | 0x0028 | TIMER1_CAPT |
| 12 | 11 | 0x0016 | 0x002C | TIMER1_COMPA |
| 13 | 12 | 0x0018 | 0x0030 | TIMER1_COMPB |
| 14 | 13 | 0x001A | 0x0034 | TIMER1_OVF |
| 15 | 14 | 0x001C | 0x0038 | TIMER0_COMPA |
| 16 | 15 | 0x001E | 0x003C | TIMER0_COMPB |
| 17 | 16 | 0x0020 | 0x0040 | TIMER0_OVF |
| 18 | 17 | 0x0022 | 0x0044 | SPI0_STC |
| 19 | 18 | 0x0024 | 0x0048 | USART0_RX |
| 20 | 19 | 0x0026 | 0x004C | USART0_UDRE |
| 21 | 20 | 0x0028 | 0x0050 | USART0_TX |
| 22 | 21 | 0x002A | 0x0054 | ADC |
| 23 | 22 | 0x002C | 0x0058 | EE_READY |
| 24 | 23 | 0x002E | 0x005C | ANALOG_COMP |
| 25 | 24 | 0x0030 | 0x0060 | TWI0 |
| 26 | 25 | 0x0032 | 0x0064 | SPM_READY |
| 27 | 26 | 0x0034 | 0x0068 | USART0_START |
| 28 | 27 | 0x0036 | 0x006C | PCINT3 |
| 29 | 28 | 0x0038 | 0x0070 | USART1_RX |
| 30 | 29 | 0x003A | 0x0074 | USART1_UDRE |
| 31 | 30 | 0x003C | 0x0078 | USART1_TX |
| 32 | 31 | 0x003E | 0x007C | USART1_START |
| 33 | 32 | 0x0040 | 0x0080 | TIMER3_CAPT |
| 34 | 33 | 0x0042 | 0x0084 | TIMER3_COMPA |
| 35 | 34 | 0x0044 | 0x0088 | TIMER3_COMPB |
| 36 | 35 | 0x0046 | 0x008C | TIMER3_OVF |
| 37 | 36 | 0x0048 | 0x0090 | CFD |
| 38 | 37 | 0x004A | 0x0094 | PTC_EOC |
| 39 | 38 | 0x004C | 0x0098 | PTC_WCOMP |
| 40 | 39 | 0x004E | 0x009C | SPI1_STC |
| 41 | 40 | 0x0050 | 0x00A0 | TWI1 |
| 42 | 41 | 0x0052 | 0x00A4 | TIMER4_CAPT |
| 43 | 42 | 0x0054 | 0x00A8 | TIMER4_COMPA |
| 44 | 43 | 0x0056 | 0x00AC | TIMER4_COMPB |
| 45 | 44 | 0x0058 | 0x00B0 | TIMER4_OVF |

RESET не обычный маскируемый IRQ. MCUCR.IVSEL — бит 1 (0x02), Interrupt Vector Select, расположение IRQ-векторов; IVCE — бит 0 (0x01), Interrupt Vector Change Enable, разрешает изменение специальной последовательностью. BOOTRST относится к RESET отдельно. Модель предполагает IVSEL=0; fuse и загрузчик не изменяем.

## 4. PC, SP, вход и возврат

PC — Program Counter, словная адресация 16 Ki слов Flash. SP — указатель стека в SRAM; стек растёт вниз. Аппаратный вход сохраняет двухбайтовый адрес возврата: SP−2, сбрасывает I, передаёт управление вектору. ISR сохраняет необходимый контекст программно. RETI возвращает PC, SP+2 и устанавливает I. После SEI и RETI выполняется следующая инструкция перед обслуживанием ожидающего запроса. CLI запрещает IRQ сразу. При I=0 ISR не вытесняется. Программное включение I допускает вложенность, но не создаёт аппаратной иерархии уровней.

Учебный фрагмент C, не самостоятельная прошивка:
```c
#include <avr/io.h>
#include <avr/interrupt.h>
volatile uint8_t seen;
ISR(TIMER1_COMPA_vect) { ++seen; }
```

Учебный ASM, не реальный листинг:
```asm
push r16
in   r16, 0x3F
push r16
; тело ISR, сохранить и другие используемые регистры
pop  r16
out  0x3F, r16
pop  r16
reti
```

Сохранение SREG происходит уже после аппаратного сброса I. В main критическая секция должна восстанавливать прежнее I. RET не заменяет RETI.

## 5. Измерения

16 МГц: 62,5 нс/такт. Задержка до GPIO включает входной тракт, остаток инструкции, аппаратный вход, переход вектора, пролог и команду записи. При 2 MS/s отсчёты через 0,5 мкс; отдельные такты не разрешаются. Имитатор функциональный, не тактовый. Реальная компиляция, ELF, листинг и аппаратное измерение ещё предстоят. Не менять существующий Monitor, Urboot и fuse.

## Источники

- [Microchip ATmega328PB — Interrupt Vectors](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-F3266720-5DBF-4EA7-876C-81574D15CD24.html).
- [Reset and Interrupt Handling](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-D7FDA569-DE8E-4844-93E5-3A7FD0B9DA02.html).
- [Register Summary](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-05F454E7-6DE3-4D77-9C23-FEBE05568812.html).
