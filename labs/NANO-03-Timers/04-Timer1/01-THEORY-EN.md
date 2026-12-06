# NANO-03.4 — Timer1. Part I: purpose, operation and control

KONTAKTS · A. A. Malachevsky · ATmega328PB · 2026-12-06 · v1.0  
[Russian](01-THEORY.md) · [Exercises](02-PRACTICE-EN.md) · [Simulator](index.html)

## 1. Why use Timer1?
A timer counts hardware clock events, not software loop iterations. The programmer chooses clock, cycle length and event actions. The peripheral runs independently of CPU instruction execution while clocked.

| Goal | Configuration | Result |
|---|---|---|
| Elapsed time | Normal, internal clock, prescaler | TCNT1 difference |
| Signal generation | CTC, TOP, toggle, DDR output | Periodic OC1A/B |
| External count | CS=6/7, T1=PD5/D5 | Number of selected edges |
| Period/pulse width | Normal, internal clock, ICP1=PB0/D8, ICES1 | Two hardware timestamps in ICR1 |

OC1A=PB1/D9 and OC1B=PB2/D10 are fixed alternate pin functions.

## 2. Counting time
TCNT1 has 65536 states, 256 times Timer0. At 16 MHz:
| N | Tick | Normal wrap |
| --- | --- | --- |
| 1 | 62.5 ns | 4.096 ms |
| 8 | 0.5 µs | 32.768 ms |
| 64 | 4 µs | 262.144 ms |
| 256 | 16 µs | 1.048576 s |
| 1024 | 64 µs | 4.194304 s |
f_tick=f_clk/N; t_tick=N/f_clk. At /64, 250 ticks=1 ms. Normal wraps 65535→0. Δ=(end−start) mod 65536 is valid for an interval shorter than one wrap at an unchanged rate without counter writes. Longer intervals require overflow tracking; TOV1 is not an event counter.

## 3. Hardware signal generation
Normal TOP=65535. CTC (Clear Timer on Compare Match), WGM=4: TOP=OCR1A; WGM=12: TOP=ICR1 and input capture is disabled. Reachable compare with COM=01 yields f_OC=f_clk/[2·N·(TOP+1)]. Two toggles make one period. At /8, TOP=999 produces 1 kHz, TOP=1999 produces 500 Hz. OCR1B sets event position, not an independent frequency. CTC OCR writes are not PWM-double-buffered; reducing TOP below TCNT1 can miss a match. Stop and reinitialize in the basic exercises.

Example from reset, bare metal, exclusive Timer1:
~~~c
#include <avr/io.h>
/* interrupts disabled; exclusive Timer1/PB1/PB2 */
PRR0 &= ~_BV(PRTIM1);
TCCR1B=0; TCCR1A=0; TIMSK1=0;
DDRB |= _BV(DDB1);
TCNT1=0; OCR1A=999;
TIFR1=_BV(ICF1)|_BV(OCF1A)|_BV(OCF1B)|_BV(TOV1);
TCCR1A=_BV(COM1A0);
TCCR1B=_BV(WGM12)|_BV(CS11);
~~~
TCCR1A=0x40, TCCR1B=0x0A. COM=00 returns GPIO without stopping counting. CS=0 stops counting; PRR0.PRTIM1 gates the peripheral clock.

## 4. Input Capture
On the selected ICP1 edge, hardware copies TCNT1 into ICR1 and sets ICF1 without resetting the count. The CPU must read the capture before the next event overwrites it. Same-polarity edges give period; opposite edges give pulse width. At /64, Δ=125 gives 500 µs. Duty cycle = high time / period for a stable signal. After reading ICR1, change ICES1 when needed and clear ICF1 with a direct W1C write, not |=. Account for overwrite and edge-change races. Use Normal rather than ICR1-as-TOP for timestamp measurements. ICNC1 requires four consecutive equal samples, adding latency; it is not an analog filter.

## 5. 16-bit registers on an 8-bit CPU
Write H then L; read TCNT1/ICR1 L then H. TEMP is shared within the timer. Reading L latches H; writing L commits both bytes. Reading OCR1A/B does not use TEMP. Protect the operation if an ISR uses the shared TEMP (save SREG/cli/restore or ATOMIC_BLOCK). C generates the appropriate byte order, but volatile does not guarantee atomicity against interrupts.
~~~asm
; semantic example, not actual disassembly
ldi r16,0x12
sts 0x85,r16
ldi r16,0x34
sts 0x84,r16
~~~
Read with lds r16,0x84; lds r17,0x85. Timer1 registers are extended I/O; TIFR1 is short I/O. Memory-mapped peripheral registers are not SRAM cells.

## 6. Register and field reference
Data address is byte-addressed. Short I/O address applies only to data 0x20–0x5F (subtract 0x20). R/W = read/write; W1C = write one to clear. L/H addresses are explicit. Preserve reserved bits.

| Register | Full English name | Data address | I/O address | Bits | Purpose |
| --- | --- | --- | --- | --- | --- |
| TCCR1A | Timer/Counter1 Control Register A | 0x80 | — | 8 | COM/WGM: outputs and mode |
| TCCR1B | Timer/Counter1 Control Register B | 0x81 | — | 8 | CS/WGM/ICES/ICNC: clock, mode, capture |
| TCCR1C | Timer/Counter1 Control Register C | 0x82 | — | 8 | FOC1A/B: force compare strobe |
| TCNT1 | Timer/Counter1 Register | L 0x84; H 0x85 | — | 16 | Current count; R/W |
| ICR1 | Input Capture Register 1 | L 0x86; H 0x87 | — | 16 | Timestamp; writable TOP only in applicable WGM |
| OCR1A | Output Compare Register 1 A | L 0x88; H 0x89 | — | 16 | Compare A; TOP in WGM=4 |
| OCR1B | Output Compare Register 1 B | L 0x8A; H 0x8B | — | 16 | Compare B |
| TIFR1 | Timer/Counter1 Interrupt Flag Register | 0x36 | 0x16 | 8 | Flags; W1C |
| TIMSK1 | Timer/Counter1 Interrupt Mask Register | 0x6F | — | 8 | IRQ enable; zero in exercises |
| PRR0 | Power Reduction Register 0 | 0x64 | — | 8 | PRTIM1, bit 3: clock gating |
| DDRB | Port B Data Direction Register | 0x24 | 0x04 | 8 | DDB1/2: D9/D10 drivers; DDB0: D8 |
| PORTB | Port B Data Register | 0x25 | 0x05 | 8 | GPIO latch/pull-up |
| PINB | Port B Input Pins Address | 0x23 | 0x03 | 8 | Pin read; writing 1 toggles PORTB |
| DDRD | Port D Data Direction Register | 0x2A | 0x0A | 8 | DDD5=0: T1/D5 input |
| PORTD | Port D Data Register | 0x2B | 0x0B | 8 | PORTD5=0 with external T1 |
| GTCCR | General Timer/Counter Control Register | 0x43 | 0x23 | 8 | PSRSYNC/TSM; shared prescaler, not modeled |
| ACSR | Analog Comparator Control and Status Register | 0x50 | 0x30 | 8 | ACIC: alternate capture source |
| SREG | Status Register | 0x5F | 0x3F | 8 | I: global IRQ enable |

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

## 7. Simulator fidelity
A discrete functional model, not an AVR emulator. JavaScript state is not silicon memory; the displayed C is an illustrative initialization and is not executed. Compare events are modeled on a tick from a matching count, not guaranteed cycle-accurate. Frequencies are calculated, not measured from animation. History holds up to 4096 accepted ticks; the axis is model steps. Input/GPIO changes appear in the graph on the next accepted tick. Capture history and repeated captures with ICF1 already set are model diagnostics, not hardware storage or flags. A T1 pulse contains both edges; CS=6 and 7 each accept one model step. Capture while stopped or gated is not modeled; this is a model limitation, not a hardware assertion. No ICNC/ACIC/FOC, IRQ/PWM, TEMP/CPU execution, accurate synchronizer delay, electrical load, register-write races or arbitrary TCNT1 writes. Model RESET preserves configuration and instructional initial count; not MCU reset. Editing configuration pauses animation, not hardware CS. Use presets and explicit steps; reinitialize after changing TOP. Core functional assertions executed; browser and hardware validation pending.

## Sources
- [Microchip ATmega328PB product and datasheet](https://www.microchip.com/en-us/product/ATmega328PB)
- [Register Summary, chapter 35](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-05F454E7-6DE3-4D77-9C23-FEBE05568812.html)
- [16-bit register access, §19.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-E0377935-18F8-4C60-A591-4B3F2F777DAF.html)
- [Input Capture, §19.6](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-D7891C64-41BB-410A-B974-8439BBF393E9.html)
- [Using Input Capture, §19.6.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-A55E12E2-5F05-4C0F-A588-BF0347326DEE.html)
