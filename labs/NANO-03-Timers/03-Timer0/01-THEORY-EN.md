# NANO-03.3 — Laboratory guide. Part I: Timer0 architecture and simulator fidelity

KONTAKTS · A. A. Malachevsky · ATmega328PB · 2026-12-06

[Russian version](01-THEORY.md) | [Simulator](index.html) | [Part II — practical exercises](02-PRACTICE-EN.md) | [NANO-03 series](../README.md)

Duration: 15–20 minutes. This guide concerns Timer/Counter0 of the ATmega328PB specifically, rather than similarly named timers in other MCU families. It describes the published HTML with blob SHA 2008930dd8567433573b139e421381b38f5d8808. The simulator is an educational functional model, not an AVR emulator.

## 1. Why Timer0 is useful

A hardware counter can measure elapsed time, count external events, generate periodic signals and notify the CPU of events. In the classic Arduino AVR core, Timer0 normally supports millis(), micros(), delay() and PWM on D5/D6; details depend on the core. Bare-metal programs need not use those functions. Reconfiguring Timer0 in a program using the Arduino core may disrupt system timekeeping. Unlike the 16-bit timers, Timer0 has no dedicated hardware Input Capture unit.

## 2. Functional signal path

```text
clkI/O ── prescaler ────┐
                        ├─ MUX (CS02:0) ── TCNT0 ── counting logic (WGM)
PD4/T0 ── synchronizer ─┘                    │
                                ┌─────────────┴─────────────┐
                             OCR0A                       OCR0B
                             compare A                   compare B
                                │ OCF0A                     │ OCF0B
                             COM0A                       COM0B
                                │ OC0A                      │ OC0B
PORTD6 ──────────────────── MUX A      PORTD5 ────────── MUX B
                                │ DDRD6                     │ DDRD5
                             PD6/D6                      PD5/D5
```

PRR0.PRTIM0 controls the peripheral clock; TOV0 indicates overflow. TIMSK0 and the global I bit in SREG control interrupt enabling, but are not required for hardware comparison. The functions on PD6, PD5 and PD4 are fixed in the silicon: COM does not assign arbitrary pin numbers. DDR enables the output driver; PORT holds the GPIO latch. When DDR=0, PORT can control the pull-up (if enabled); the pin level depends on the external circuit.

## 3. Registers and bits

| Register | Bits and purpose |
|---|---|
| TCNT0 | 8-bit counter, 0–255, readable/writable by the CPU |
| OCR0A, OCR0B | 8-bit compare values |
| TCCR0A | 7:6 COM0A; 5:4 COM0B; 1:0 WGM01:00 |
| TCCR0B | 7:6 FOC0A/B (strobes); 3 WGM02; 2:0 CS02:00 |
| DDRD/PORTD/PIND | Direction, output latch and pin reading (writing a one to PIND toggles the corresponding latch) |
| TIFR0 | Bit 2 OCF0B, bit 1 OCF0A, bit 0 TOV0; write-one-to-clear (W1C) |
| TIMSK0 | OCIE0B, OCIE0A, TOIE0 — interrupt masks |
| PRR0 | PRTIM0 — Timer0 clock gating |
| GTCCR | Prescaler control, including PSRSYNC; shared resource, not modeled |

CS=000 stops the counter; 001 /1; 010 /8; 011 /64; 100 /256; 101 /1024; 110 external falling edge on T0; 111 external rising edge on T0.

WGM=000 Normal (TOP=255); 010 CTC (TOP=OCR0A). Other valid WGM settings: 001 and 101 Phase Correct PWM, 011 and 111 Fast PWM (TOP depends on the mode); 100 and 110 are reserved. PWM is covered separately.

COM in Normal/CTC: 00 GPIO; 01 toggle; 10 clear; 11 set. The last two settings do not by themselves generate a periodic square wave. PWM uses a different COM table.

## 4. Mathematical model

For clkI/O=16 MHz and an internal prescaler N:

- f_tick = 16 MHz / N
- t_tick = N / 16 MHz

Normal: 256 ticks per counter cycle; TOV0 is set on the 255→0 transition. CTC: OCR0A+1 ticks; the counter runs from 0 through OCR0A and then returns to zero. TOV0 does not occur during ordinary CTC cycles with TOP<255. A compare event can set its flag even when COM=00.

In toggle mode, two matches form a complete output period:

f_OC = f_tick / [2(TOP+1)].

For N=64 and OCR0A=249: 4 µs per tick, 1 ms between A matches, a 2 ms full period, and 500 Hz. OCR0B=124 produces a second signal of the same frequency, shifted by 125 ticks = 500 µs (assuming both OC latches start at zero and both channels use toggle). When OCR0B>TOP, regular B matches are unreachable. Do not confuse the frequency of compare events, output transitions and complete waveform periods.

## 5. How the HTML simulator works

The JavaScript variables count, oc[2], flags and events[2] represent the counter, compare-output latches, event flags and cumulative diagnostic event counts. tick() checks CS, PRTIM0 and the clock-source type; compares the current count against OCR; sets flags and applies COM; then updates count. pin() selects GPIO or OC and accounts for DDR. snap() retains the last 256 states; render() draws the signal path, registers, history and calculated frequencies.

The controls are the configuration source. Displayed register values are derived from those controls, not read from a physical MCU. The generated C code illustrates initialization; the browser does not execute it.

## 6. Fidelity and limitations

| Property | What the simulator reproduces | What the programmer must know |
|---|---|---|
| Counting, TOP, comparison, COM, DDR | Steady-state Normal/CTC logic | No guarantee of exact event timing; the CPU and bus are not emulated |
| Prescaler | Calculation of hardware frequencies | Animation executes 1/8/32 steps about every 60 ms regardless of N; animation speed is not a frequency measurement |
| External T0 | One click represents the selected edge of one complete pulse | CS=110 and 111 produce the same result for a complete pulse; real synchronization and frequency limits are not modeled; hardware T0 can also count transitions of its own output pin, which HTML disallows |
| Flags | Sticky OCF/TOV flags, clear-all operation | events contains diagnostic counters, not AVR registers; hardware W1C allows selective clearing, and interrupt servicing can also clear a flag |
| CS=0 | Counter state retained | Prescaler may keep running; first-tick phase is not modeled |
| PRTIM0=1 | Counting freezes | Model permits configuration changes while gated; restore peripheral clocking before accessing its registers on hardware |
| Model RESET | Clears count/oc/flags/events/history and pauses | UI configuration is retained; this is NOT hardware RESET, which resets registers and DDR |
| TCNT0 writes | Only zeroing during model RESET | No arbitrary counter write; on hardware a TCNT0 write blocks comparison on the next timer clock |
| OCR in CTC | Immediate TOP change, missed match if TOP is reduced below TCNT | Exact races between writes and comparison are not modeled; PWM double buffering is absent |
| GPIO/OC | 0/1 or X (input), P (conditional pull-up) | P does not guarantee HIGH; no external load, PUD, driver contention or analog behavior |
| Plot | Last 256 snapshots | Horizontal axis represents model steps, including stopped steps; GPIO changes may appear in history only on the next step; a complete period at TOP=249 cannot fit in the window |
| OC frequency | Steady-state toggle formula | Calculated even if DDR=0; not a measurement at the physical pin |
| FOC, TIMSK, IRQ, PWM | Not implemented | Do not use this HTML to validate these features |
| C code | Displays register values | Whole-register DDRD/PORTD writes affect other peripherals. With PRTIM0=1 the displayed write order is not a safe initialization sequence. Do not copy it without review. |

On real hardware, enable peripheral clocking first, stop the timer, configure registers, clear the required flags, and then start the timer. For example, with exclusive use of Timer0:

```c
PRR0 &= ~_BV(PRTIM0);
TCCR0B = 0;
TCCR0A = 0;
TIMSK0 = 0;
DDRD |= _BV(DDD6);
TCNT0 = 0;
OCR0A = 249;
TIFR0 = _BV(TOV0) | _BV(OCF0A) | _BV(OCF0B);
TCCR0A = _BV(COM0A0) | _BV(WGM01);
TCCR0B = _BV(CS01) | _BV(CS00);
```

This example assumes Timer0 is allocated to the application and no competing function uses PD6. Do not clear the entire PORTD register: in the earlier experiments this could disable OC3B through OCM.

## 7. References and status

- [Microchip ATmega328PB, 18.4 Counter Unit](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-C535C3DE-93BE-482B-840C-A3C5323E0424.html)
- [18.7 Modes of Operation](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-EE052380-37FE-45F8-9F76-D0F9CE27688B.html)
- [18.9.5 TCNT0](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-7CF8FE25-D12E-493D-BE26-DB80AFEC9C48.html)
- [AVR42785: I/O multiplexing](https://onlinedocs.microchip.com/oxy/GUID-F1D3F9D0-0855-4720-A619-7553CF68EBAA-en-US-2/GUID-FEC40A30-7CFF-4EB2-AD7C-92E5BAA65DBC.html)
- [Manufacturer documentation](https://www.microchip.com/en-us/product/ATmega328PB)

The source HTML has been compared with the documentation. Full hardware validation of all modes and browser tests have not yet been completed. The simulator is suitable for learning configuration logic, not for firmware certification or real-time measurements.

Next: [Part II — practical exercises](02-PRACTICE-EN.md).
