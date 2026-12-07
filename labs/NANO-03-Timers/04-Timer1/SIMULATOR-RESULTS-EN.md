# NANO-03.4 — Timer1 simulator exercise results

KONTAKTS · ATmega328PB · 2026-12-07 · v1.0

All nine exercises A–I were completed according to the video author; seven have screenshots available in the conversation, and F/G are author-confirmed as shown in the video. The video was not independently reviewed here. This is a functional simulator study, not hardware validation. Core assertions: 13/13 PASS.

| Exercise | Expected result | Observed / evidence |
|---|---|---|
| [A](img/01-A-elapsed-time.svg) | 500 ticks at /64 = 2 ms | TCNT1=500; 4 µs/tick; screenshot |
| [B](img/02-B-ctc-1khz.svg) | 4000 ticks, 4 compare events per channel, 1 kHz | A/B=1000 Hz, TCNT1=0, TIFR1=0x06; screenshot |
| [C](img/03-C-phase-control.svg) | 1 kHz, OCR1B=249/749 gives 135°/45° lead | OCR1B=749, 8000 ticks, 8/8, 1 kHz; screenshot; other subchecks not independently captured |
| [D](img/04-D-overflow-w1c.svg) | 10 ticks from 65530 → 4; W1C TOV1 leaves 0x06 | 16 ticks → 10, TIFR1=0x06 after clear; screenshot |
| [E](img/05-E-input-capture-period.svg) | ICR1=0,250; Δ=1000 µs | matches, ICF1 set; screenshot |
| [F](img/06-F-input-capture-width.svg) | ICR1=0,125; Δ=500 µs | author-confirmed video exercise, no separate screenshot; expected values only |
| [G](img/07-G-external-event-count.svg) | 5 T1 pulses, TCNT1=5 after ordinary step | author-confirmed video exercise, no separate screenshot; expected values only |
| [H](img/08-H-icr1-as-top.svg) | ICR1=999 TOP, both 1 kHz, no capture, TIFR1=0x26 | matches; screenshot |
| [I](img/09-I-capture-overflow.svg) | 65530→4, Δ=40 µs for 10 ticks | 65530→5, Δ=44 µs for 11 ticks, TIFR1=0x27; screenshot |

Reference illustrations are idealized reconstructions, not actual waveforms or screenshots. The plot is indexed by accepted model ticks (up to 4096); input changes appear at the next accepted tick, so capture records matter more than the ICP1 trace. The manual T1 pulse contains both edges; edge selection is not independently demonstrated. [Russian illustrated report](SIMULATOR-RESULTS.md) · [SVG gallery](img/README.md) · [English theory and register reference](01-THEORY-EN.md) · [English lab guide PDF](pdf/NANO-03.4_Timer1_Laboratory_Guide_EN.pdf).

Hardware validation, PWM, IRQ, CPU instruction execution and cycle-accurate timing remain outside the scope of this result. The HTML blob is unchanged.
