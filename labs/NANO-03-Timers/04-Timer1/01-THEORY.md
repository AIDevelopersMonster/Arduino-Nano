# NANO-03.4 — Timer1. Часть I: зачем, как работает, как управлять

KONTAKTS · А. А. Малачевский · ATmega328PB · 06.12.2026 · v1.0  
[English](01-THEORY-EN.md) · [Практикум](02-PRACTICE.md) · [Имитатор](index.html)

## 1. Зачем нужен Timer1
Таймер — аппаратный счётчик, не программный цикл. Программист выбирает источник такта, длину цикла и действия при событиях; периферия продолжает работу независимо от выполнения инструкций CPU, пока получает такт. Timer1 решает четыре задачи: отсчёт времени, автономное формирование сигналов, подсчёт внешних событий и аппаратное измерение момента внешнего события.

| Задача | Что настраиваем | Что получаем |
|---|---|---|
| Отсчёт времени | Normal, внутренний такт, предделитель | Разность TCNT1 |
| Генератор | CTC, TOP, COM=toggle, DDR=1 | OC1A/B с заданной частотой |
| Внешний счёт | CS=6/7, T1=PD5/D5 | Количество выбранных фронтов |
| Измерение периода/ширины | Normal, внутренний такт, ICP1=PB0/D8, ICES1 | Две аппаратные метки времени ICR1 |

OC1A=PB1/D9, OC1B=PB2/D10. Это фиксированные функции кристалла; COM не выбирает произвольный номер вывода.

## 2. Счётчик и время
16-битный TCNT1 имеет 65536 состояний, в 256 раз больше Timer0. При f_clk=16 МГц:
| N | Такт | Оборот Normal |
| --- | --- | --- |
| 1 | 62,5 нс | 4,096 мс |
| 8 | 0,5 мкс | 32,768 мс |
| 64 | 4 мкс | 262,144 мс |
| 256 | 16 мкс | 1,048576 с |
| 1024 | 64 мкс | 4,194304 с |
f_tick=f_clk/N; t_tick=N/f_clk. При N=64 разность 250 тактов = 1 мс. Переполнение Normal: 65535→0. Для интервала меньше полного оборота и неизменной конфигурации Δ=(end−start) mod 65536. При более длинном интервале нужен учёт переполнений. TOV1 — флаг, не накопитель количества переполнений.

## 3. Сигнал без программных задержек
Normal: TOP=65535. CTC (Clear Timer on Compare Match), WGM=4: TOP=OCR1A. CTC WGM=12: TOP=ICR1; аппаратный Input Capture выключен. Для достижимого OCR и COM=01: f_OC=f_clk/[2·N·(TOP+1)]. Два сравнения нужны для полного периода. Например, N=8, TOP=999 → 1 кГц; TOP=1999 → 500 Гц. OCR1B задаёт момент события, не отдельную частоту. В CTC нет PWM-буферизации OCR: если новый TOP ниже TCNT1, можно пропустить совпадение. Для базовых опытов остановить таймер и инициализировать заново.

Пример из reset, без Arduino Core, Timer1 выделен приложению:
~~~c
#include <avr/io.h>
/* interrupts disabled, no other use of Timer1 or PB1/PB2 */
PRR0 &= ~_BV(PRTIM1);
TCCR1B = 0; TCCR1A = 0; TIMSK1 = 0;
DDRB |= _BV(DDB1);
TCNT1 = 0; OCR1A = 999;
TIFR1 = _BV(ICF1)|_BV(OCF1A)|_BV(OCF1B)|_BV(TOV1);
TCCR1A = _BV(COM1A0);
TCCR1B = _BV(WGM12)|_BV(CS11);
~~~
TCCR1A=0x40, TCCR1B=0x0A. TCCR1A/B определяют действие и такт, DDRB включает драйвер. Для полного периода 1 мс TCNT1 проходит 1000 тактов дважды. При COM=00 аппаратный счёт продолжится; при CS=0 остановится; PRR0.PRTIM1 выключает такт блока, а не только счёт.

## 4. Input Capture: измерение, а не генерация
На выбранном фронте ICP1 аппаратно переносит TCNT1 в ICR1 и выставляет ICF1. Счётчик не обнуляется. CPU может прочитать результат позже, но должен успеть до следующего захвата. Два фронта одной полярности дают период, противоположные — длительность высокого/низкого уровня. При /64 и Δ=125 длительность 500 мкс. Для duty cycle измерить high time и полный период одного устойчивого сигнала: D=t_high/T. Менять ICES1 после чтения ICR1 и очищать ICF1 записью 1, не оператором |=. Учитывать скорость событий, возможность перезаписи захвата и гонки смены фронта. Для измерения использовать Normal, не CTC с ICR1 как TOP. Noise Canceler ICNC1 требует четырёх одинаковых отсчётов, добавляет задержку; это не аналоговый фильтр.

## 5. Как CPU обращается к 16-битным регистрам
В 8-битном AVR 16-битная запись выполняется H→L, чтение TCNT1/ICR1 L→H. TEMP общий для этого таймера: чтение L защёлкивает H, запись L фиксирует оба байта. Чтение OCR1A/B не использует TEMP. Если ISR обращается к общему TEMP, защищать последовательность (сохранить SREG/cli/восстановить SREG либо ATOMIC_BLOCK). Компилятор формирует правильный порядок обычного 16-битного обращения, но volatile не гарантирует атомарность относительно IRQ.
Учебный пример записи TCNT1=0x1234:
~~~asm
ldi r16, 0x12
sts 0x85, r16
ldi r16, 0x34
sts 0x84, r16
~~~
Чтение: lds r16,0x84; lds r17,0x85. Это семантический пример, не фактический листинг. Timer1 расположен в extended I/O, а TIFR1 в коротком I/O. Регистры периферии отображены в адресном пространстве, но не являются ячейками SRAM.

## 6. Справочник регистров и битов
Data address — байтовый адрес данных. I/O address существует только для data 0x20–0x5F: data−0x20. R/W — read/write; W1C — write one to clear. Для L/H приведены отдельные адреса. Зарезервированные биты не изменять.

| Register | Full English name | Data address | I/O address | Bits | Назначение |
| --- | --- | --- | --- | --- | --- |
| TCCR1A | Timer/Counter1 Control Register A | 0x80 | — | 8 | COM/WGM: выходы и режим |
| TCCR1B | Timer/Counter1 Control Register B | 0x81 | — | 8 | CS/WGM/ICES/ICNC: такт, режим, захват |
| TCCR1C | Timer/Counter1 Control Register C | 0x82 | — | 8 | FOC1A/B: строб принудительного сравнения |
| TCNT1 | Timer/Counter1 Register | L 0x84; H 0x85 | — | 16 | Текущее значение счётчика; R/W |
| ICR1 | Input Capture Register 1 | L 0x86; H 0x87 | — | 16 | Метка времени; запись TOP только в соответствующем WGM |
| OCR1A | Output Compare Register 1 A | L 0x88; H 0x89 | — | 16 | Порог A; TOP в WGM=4 |
| OCR1B | Output Compare Register 1 B | L 0x8A; H 0x8B | — | 16 | Порог B |
| TIFR1 | Timer/Counter1 Interrupt Flag Register | 0x36 | 0x16 | 8 | Флаги; W1C |
| TIMSK1 | Timer/Counter1 Interrupt Mask Register | 0x6F | — | 8 | Разрешение IRQ; в опытах 0 |
| PRR0 | Power Reduction Register 0 | 0x64 | — | 8 | PRTIM1, bit 3: блокировка такта |
| DDRB | Port B Data Direction Register | 0x24 | 0x04 | 8 | DDB1/2: драйверы D9/D10; DDB0: D8 |
| PORTB | Port B Data Register | 0x25 | 0x05 | 8 | Защёлка GPIO/подтяжка |
| PINB | Port B Input Pins Address | 0x23 | 0x03 | 8 | Чтение входов; запись 1 переключает PORTB |
| DDRD | Port D Data Direction Register | 0x2A | 0x0A | 8 | DDD5=0: вход T1/D5 |
| PORTD | Port D Data Register | 0x2B | 0x0B | 8 | PORTD5=0 при внешнем T1 |
| GTCCR | General Timer/Counter Control Register | 0x43 | 0x23 | 8 | PSRSYNC/TSM; общий предделитель, не моделируется |
| ACSR | Analog Comparator Control and Status Register | 0x50 | 0x30 | 8 | ACIC: альтернативный источник захвата |
| SREG | Status Register | 0x5F | 0x3F | 8 | I: глобальное разрешение IRQ |

| Field | English expansion | Register / bits | Mask | Effect / смысл |
| --- | --- | --- | --- | --- |
| COM1A1:0 | Compare Output Mode A | TCCR1A[7:6] | 0xC0 | 00 GPIO; 01 toggle; 10 clear; 11 set (non-PWM) |
| COM1B1:0 | Compare Output Mode B | TCCR1A[5:4] | 0x30 | same for B / аналогично B |
| WGM11:10 | Waveform Generation Mode (low bits) | TCCR1A[1:0] | 0x03 | 0 for Normal and CTC / 0 в Normal и CTC |
| WGM13:12 | Waveform Generation Mode (high bits) | TCCR1B[4:3] | 0x18 | WGM=0 Normal; 4 CTC OCR1A; 12 CTC ICR1 |
| CS12:10 | Clock Select | TCCR1B[2:0] | 0x07 | 0 stop; 1 /1; 2 /8; 3 /64; 4 /256; 5 /1024; 6 T1↓; 7 T1↑ |
| ICES1 | Input Capture Edge Select | TCCR1B[6] | 0x40 | 0 falling / спад; 1 rising / фронт |
| ICNC1 | Input Capture Noise Canceler | TCCR1B[7] | 0x80 | four equal samples / 4 одинаковых отсчёта; not modeled |
| FOC1A/B | Force Output Compare A/B | TCCR1C[7:6] | 0x80/0x40 | non-PWM strobe / строб, not modeled |
| ICF1 | Input Capture Flag | TIFR1[5] | 0x20 | capture or TOP=ICR1 / захват или TOP=ICR1; W1C |
| OCF1A/B | Output Compare Flag A/B | TIFR1[1]/[2] | 0x02/0x04 | compare / совпадение; W1C |
| TOV1 | Timer/Counter1 Overflow Flag | TIFR1[0] | 0x01 | MAX→0 in Normal / переполнение; W1C |
| ICIE1 | Input Capture Interrupt Enable | TIMSK1[5] | 0x20 | capture IRQ / разрешение IRQ захвата |
| OCIE1A/B | Output Compare Interrupt Enable A/B | TIMSK1[1]/[2] | 0x02/0x04 | compare IRQ / разрешение IRQ сравнения |
| TOIE1 | Timer/Counter1 Overflow Interrupt Enable | TIMSK1[0] | 0x01 | overflow IRQ / разрешение IRQ переполнения |
| PRTIM1 | Power Reduction Timer/Counter1 | PRR0[3] | 0x08 | 1 gate / отключение такта |
| DDB0/1/2 | Data Direction Port B bits 0/1/2 | DDRB[0:2] | 0x01/0x02/0x04 | 0 input / вход; 1 output / выход |
| PORTB0/1/2 | Port B Data bits 0/1/2 | PORTB[0:2] | 0x01/0x02/0x04 | GPIO latch / защёлка, pull-up / подтяжка |
| DDD5 | Data Direction Port D bit 5 | DDRD[5] | 0x20 | T1 input / вход T1 |
| PORTD5 | Port D Data bit 5 | PORTD[5] | 0x20 | GPIO latch / подтяжка |
| ACIC | Analog Comparator Input Capture | ACSR[2] | 0x04 | 0 ICP1; 1 comparator / компаратор |
| I | Global Interrupt Enable | SREG[7] | 0x80 | global IRQ / глобальное разрешение |
| PSRSYNC | Prescaler Reset Synchronous | GTCCR[0] | 0x01 | shared prescaler reset / сброс общего предделителя |
| TSM | Timer/Counter Synchronization Mode | GTCCR[7] | 0x80 | synchronization / синхронизация |

## 7. Что делает имитатор и чего не делает
Функциональный дискретный счёт, сравнение, OC, GPIO, флаги, выбор такта и ручной захват. Состояние JavaScript — не память кристалла; C выводится как учебная инициализация, не исполняется. Сравнение моделируется на шаге от совпадающего значения; точный порядок событий внутри такта не гарантирован. Частоты вычисляются, а не измеряются по анимации. История до 4096 принятых тактов, ось — шаги; изменения ICP/GPIO видны на следующем принятом такте. Отдельная история захватов не существует в аппаратуре; счётчик повторных захватов при ICF1=1 — диагностика модели. Ручной импульс T1 включает оба фронта, поэтому выбор CS=6/7 даёт один шаг в обоих вариантах. Захват при остановленном счётчике не моделируется; это ограничение, не утверждение о железе. Не моделируются ICNC/ACIC/FOC, IRQ/PWM, TEMP/CPU, точные задержки, аналоговые нагрузки, гонки записи, произвольная запись TCNT1. RESET модели сохраняет настройки и учебный начальный счётчик, не аппаратный RESET. Смена конфигурации ставит анимацию на паузу, но не является аппаратной остановкой CS. Для предсказуемого опыта использовать пресет и отдельный шаг, изменять TOP после остановки/переинициализации. Статус: функциональные проверки ядра выполнены, браузерное и аппаратное испытания ещё не выполнены.

## Источники
- [Microchip ATmega328PB product and datasheet](https://www.microchip.com/en-us/product/ATmega328PB)
- [Register Summary, chapter 35](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-05F454E7-6DE3-4D77-9C23-FEBE05568812.html)
- [16-bit register access, §19.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-E0377935-18F8-4C60-A591-4B3F2F777DAF.html)
- [Input Capture, §19.6](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-D7891C64-41BB-410A-B974-8439BBF393E9.html)
- [Using Input Capture, §19.6.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-A55E12E2-5F05-4C0F-A588-BF0347326DEE.html)
