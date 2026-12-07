# NANO-03.5 — Timer2 simulator verification A–F (15–20 min)

KONTAKTS · ATmega328PB · HTML v1.0 · 7 Dec 2026

[Simulator](index.html) · [Russian step-by-step guide](02-PRACTICE.md) · [Core tests](MODEL-TESTS.md) · [Hardware procedure](hardware/README.md). These are expected results, not observed student results. Use the preset for each exercise, pause animation, use manual steps, write decimal values with the corresponding Запись (Write) button. Distinguish source ticks from counter ticks. No PWM or interrupts.

| Exercise | Steps | Expected |
|---|---|---|
| A Normal/W1C | A; N=6, +N counter ticks; W1C TOV2 | TCNT2=0, 6 ticks, 24 us, flags 0x07→0x06 |
| B Prescalers | B; N=500, +N counter ticks; reset preset, write TCCR2B=5, repeat 500 counter ticks | /32: 1 kHz, 1 ms; /128: 250 Hz, 4 ms; compare A/B=2/2 each run |
| C Dual compare | C; 500 counter ticks; write TCCR2A=18, set PORTB3 HIGH, advance 250; clear DDRB3 and step | 500 Hz both; B leads A by 500 us (90°); A becomes GPIO HIGH, then undriven; B remains active |
| D Watch crystal | D; N=32768, +N SOURCE ticks | 256 counter ticks, 1 s, TCNT2=0, overflow=1, ASSR=0x20 |
| E ASSR | E; write OCR2A=42; advance two source edges separately. Reset E; without stepping write TCNT2=17, OCR2A=99, OCR2B=33, TCCR2A=82, TCCR2B=5; attempt TCNT2=19 while busy; step twice | 0x28→0x20 with CS=0; all five pending: 0x3F→0x3F→0x20, committed values 17/99/33/82/5; duplicate write rejected in model |
| F PSRASY | F; 11 source ticks, PSRASY, 31 source ticks, one source tick | independent phases: 11/11→0/11→31/42→32/43; TCNT2=1 |

Optional C: reset preset, write OCR2B=250 and advance 500 counter ticks, A compares=2, B=0. Capture one screenshot per exercise, plus intermediate E if useful. Record observations and PASS/FAIL/NOT RUN. A–F user tests are separate from 12/12 core assertions.

Asynchronous operation and busy behavior are model-only on the current externally clocked Nano; TOSC shares XTAL pins. Model protection against busy writes is not a hardware guarantee. PSRASY is simulated in synchronous mode only; the reference phase is a teaching variable, not a second hardware timer. See the Russian guide for datasheet links and limitations.
