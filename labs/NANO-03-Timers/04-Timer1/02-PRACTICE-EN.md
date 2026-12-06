# NANO-03.4 — Part II: practical exercises

KONTAKTS · ATmega328PB · v1.0 · 35–40 minutes, theory 15–20 minutes

Open [index.html](index.html) locally after downloading the raw file. The interface is Russian. Presets reset the model and pause animation. For exact results use + N тактов (+ N ticks), 1 такт (one tick), ICP1 ↑/↓ and W1C buttons. Configuration edits pause animation. Compare the register displays and predict each result before advancing.

## A. Measure elapsed time
Select preset A. 250 ticks = 1 ms; 1000 ticks = 4 ms with /64.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## B. Generate 1 kHz
Select preset B. 2000 ticks: one OC period. OCR1A=1999 gives 500 Hz; stop and reset before changing TOP.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## C. Two outputs
Select preset C. Advance 2000 ticks; change OCR1B, COM A and DDR A. B has no independent frequency.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## D. Overflow
Select preset D. 10 ticks → TCNT1=4; TOV1=1. Clear TOV1 only.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## E. Measure a period
Select preset E. ICP1 ↑; W1C ICF1; ICP1 ↓; advance 250; ICP1 ↑. Δ=250 = 1000 µs.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## F. Measure pulse width
Select preset F. ICP1 ↑; select falling edge; W1C ICF1; advance 125; ICP1 ↓. Δ=125 = 500 µs.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## G. External event count
Select preset G. Five T1 pulses → TCNT1=5. Ordinary step does not count.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## H. ICR1 as TOP
Select preset H. 1000 ticks: ICF1=1; ICP1 ↑ does not overwrite ICR1. A/B do not set TOP.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## I. Capture across wrap
Select preset I. ICP1 ↑; W1C ICF1; ICP1 ↓; advance 10; ICP1 ↑. ICR1=4, Δ=10 = 40 µs.

Record count, TOP, TCCR1A/B, ICR1, flags and observable result.

## Additional checks
In B choose CS=0; advance 250 ticks (no count). Restore /8; count resumes. Set PRTIM1; count freezes. Clear it; count resumes. In E repeat a rising capture without clearing ICF1; ICR1 is overwritten, the diagnostic count increases. In C set OCR1B>TOP; after model RESET and one full cycle no B match occurs. The model's ICR history is diagnostic only. At H, compare the ICF1 TOP event with a real capture in E. Do not equate them.

## Record
| Exercise | Prediction | Observation | PASS/FAIL/not tested |
| --- | --- | --- | --- |
| A |  |  |  |
| B |  |  |  |
| C |  |  |  |
| D |  |  |  |
| E |  |  |  |
| F |  |  |  |
| G |  |  |  |
| H |  |  |  |
| I |  |  |  |
All stated outcomes are expected, not completed learner experiments. The next step is hardware validation, including a real externally generated period and width, comparing captured timestamps with Logic 2. PWM and IRQ remain separate. See [register addresses and English expansions](01-THEORY-EN.md).
