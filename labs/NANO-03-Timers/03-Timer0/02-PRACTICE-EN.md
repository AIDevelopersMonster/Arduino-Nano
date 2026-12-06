# NANO-03.3 — Laboratory guide. Part II: practical exercises using the simulator

KONTAKTS · ATmega328PB

[Russian version](02-PRACTICE.md) | [Part I — architecture and limitations](01-THEORY-EN.md) | [HTML simulator](index.html)

Duration: 35–40 minutes; no more than 60 minutes including theory. No physical board, USBasp or logic analyzer is required. The objective is to predict behavior from register settings, observe it and explain the result. All results below are expected outcomes, not a record of experiments completed by the learner.

The current HTML interface is in Russian. English control names are accompanied by the actual Russian labels where useful.

## Preparation (3 min)

Download index.html with **Download raw file** and open it locally in Edge or Chrome. GitHub's blob page does not execute HTML. The preset experiments A–H are at the bottom of the page, in section 7. Selecting a preset sets configuration parameters and resets the model state, but does not start animation. Select **Start (Старт)** or **One TCNT tick (Один такт TCNT)**. Pause (Пауза) stops animation without changing CS. Model RESET (RESET модели) retains the settings and resets state and history.

To observe counting through 0…255, select speed 32 (approximately 0.48 s per 256 steps at the nominal frame interval). For exact stepping, pause and use One TCNT tick. In every experiment inspect the numerical values, registers, functional diagram and plot. Do not use a stopwatch to infer hardware frequencies from animation.

## A. Normal mode and overflow (5 min)

1. Select **A — Normal**. Check CS=011, WGM=000, TOP=255, OCR0A=249, OCR0B=124, COM A=01, COM B=00, DDR A/B=1, PRTIM0=0. TCCR0A=0x40, TCCR0B=0x03.
2. Select speed 32 and Start. TCNT0 runs 0…255→0, producing a sawtooth plot. After the first complete cycle, TOV0=1 and OCF0A/B=1; B matches even though its pin is configured as GPIO. Pause.
3. Select **Clear flags (W1C) (Очистить флаги (W1C))** and check TIFR0=0. The events diagnostic counters are not reset. Resume; the flags are set again.
4. Calculate f_tick=250 kHz, overflow every 1024 µs, and OC0A toggle frequency ≈488.281 Hz. D5 remains LOW.

Conclusion: the single counter overflows independently of the output states. A flag is not an event counter.

## B. CTC: 500 Hz (4 min)

Select **B — CTC 500 Гц**. Check WGM=010, N=64, OCR0A=249, TCCR0A=0x42, TCCR0B=0x03. Start. TCNT0 does not reach 255; OCF0A/B are set, and TOV0 remains zero during ordinary cycles. D6 toggles every 250 steps. The 256-snapshot history cannot show an entire period; observe OC changing between 0 and 1 and the A event counter.

Calculation: 250 × 4 µs = 1 ms between matches, a 2 ms period, 500 Hz. Why is OCR0A=249 rather than 250? Counting includes zero.

## C. Changing OCR0A (3 min)

Select **C — CTC 1 кГц**. OCR0A=124, N=64, TOP=124. Start. A complete period takes 250 steps; the calculated frequency is 1000 Hz. TCCR0A/B are unchanged compared with B.

Additional exercise: select B, start, pause when TCNT0>124 (use individual steps if necessary). Reduce OCR0A to 124 and resume. The model first counts through 255 and overflows, then resumes ordinary CTC cycles. On hardware, reducing TOP while running can also cause a missed compare match. For predictable frequency changes, stop the timer and correctly reinitialize the counter.

## D. Prescaler (3 min)

Select **D — предделитель /8** (prescaler /8). OCR0A=124, TCCR0B=0x02, WGM=010. f_tick=2 MHz, tick duration 0.5 µs, output period 125 µs, frequency 8 kHz. Compare with C. The plot looks the same in model steps, but the calculated frequency increases eightfold. This is intentional time scaling in the model, not a hardware timer error.

## E. Two compare units (5 min)

Select **E — два компаратора** (two comparators). CS=011, WGM=010, OCR0A=249, OCR0B=124, COM A/B=01, DDR A/B=1. TCCR0A=0x52, TCCR0B=0x03, DDRD=0x60. Start at speed 8 or 32. Compare A/B events and D6/D5 signals. Both calculated frequencies are 500 Hz; transitions are separated by 125 ticks (500 µs). OCR0B does not set an independent period.

Pause; set OCR0B=249, select Model RESET and Start: transitions coincide in the model. Then set OCR0B=255 and select Model RESET: after starting again, regular B matches disappear, while A continues. Check the B event counter and the dash in the B frequency field. Do not confuse the absence of new matches with a guaranteed LOW: the output may retain its previous state if the model is not reset.

## F. GPIO, COM and DDR (5 min)

Select E and Start. Do not reset the model during the following changes.

1. Set COM0A=00. D6 follows PORTD6, while TCNT0 and A events continue and D5 remains active.
2. Check/uncheck PORTD6: D6 becomes HIGH/LOW. MUX A in the diagram selects PORTD6.
3. Restore COM0A=01. D6 is controlled by OC again; PORTD6 no longer determines its output level. Uncheck DDRD6: D6 becomes X or P (if PORTD6=1), while internal counting and comparison continue. Restore DDRD6.
4. Set COM0A=10: D6 becomes LOW after the next match. Then set 11: D6 becomes HIGH after a match. These are clear/set operations, not PWM. Restore 01.

Conclusion: counting, events, output logic and the physical driver are distinct blocks. The plot records changes on the next model step. On hardware, never connect two active outputs directly to each other.

## G. Stopping the timer (4 min)

Select B and Start. While running, change CS to 000 (do not select preset G, because that would reset the model state). TCNT0, events and OC remain at their current values; the counter frequency becomes zero. Restore 011: counting resumes without zeroing.

Then check PRTIM0 and observe the frozen state; uncheck it to resume. Unlike these two mechanisms, COM=00 does not stop counting. On hardware, PRR gates the peripheral clock rather than merely selecting CS=0; do not program peripheral registers while its clock is gated. The UI Pause command does not correspond to any of these hardware commands.

## H. External event counting on T0 (4 min)

Select **H — внешний T0** (external T0). CS=111, WGM=010, DDRD4=0. Set OCR0A=3, OCR0B=1 and COM A/B=01; select Model RESET. Without starting animation, press **T0 pulse (Импульс T0 ↑↓)** four times: TCNT0 progresses through 1,2,3,0; in the model, B matches on the second click and A on the fourth. Four more clicks return OC0A to its initial state.

Change CS to 110, reset the model and repeat. The result is identical because the button represents one complete pulse ↑↓ containing both edges. One TCNT tick does not advance the external counter. Check DDRD4=1: the simulator blocks manual pulses. This is a simulator restriction, not a limitation of the physical AVR.

Conclusion: a timer can count events as well as time.

## Test record and review (4 min)

For each exercise, record CS/WGM/OCR/COM/DDR settings; TCCR0A/B values; predicted behavior; observation; explanation; PASS/FAIL/not tested. If an observation disagrees with the prediction, retain a screenshot and the settings. Do not change source code without recording the discrepancy.

| Exercise | PASS criterion | Actual result |
|---|---|---|
| A | 255→0, TOV0, W1C | |
| B | TOP=249, calculated 500 Hz, TOV0=0 | |
| C | TOP=124, 1 kHz | |
| D | 8 kHz, unchanged model step scale | |
| E | Same frequency, different phase, B unreachable when OCR0B>TOP | |
| F | COM/DDRD alter the pin without stopping counting | |
| G | CS/PRR stop counting; resumption without reset | |
| H | One external pulse produces one counter step | |

Self-check: Why does OCR0B not define an independent frequency? What happens with COM=00, DDR=0, and CS=0? Why can frequency not be measured from animation speed? How does Model RESET differ from MCU reset? How can 1 kHz be generated with N=64? The answers are in Part I and the exercises.

Next stage: confirm selected modes on the Nano using Logic 2. Do not assign HARDWARE PASS on the basis of browser results alone.
