# NANO-03.3H — Hardware validation results / Результаты аппаратной проверки Timer0

KONTAKTS · А. А. Малачевский / A. A. Malachevsky · 06.12.2026
**HARDWARE PASS for the tested v1.0 configurations (15/15 phases).** This is not exhaustive Timer0 validation or certification of the browser simulator.

[Procedure and wiring](README.md) · [Firmware v1.0](NANO-03.3H_Timer0_v1.0.c) · [Theory and simulator](../README.md).

## 1. Evidence and provenance / Исходные данные

- Author's terminal log: AVR GNU Toolchain 4.0.0, GCC 15.1.0, compilation with -mmcu=atmega328pb -DF_CPU=16000000UL -DRUN_EXTERNAL=1 -Os -g -Wall -Wextra; text=910, data=0, bss=0 bytes. No compiler diagnostics shown. AVRDUDE 8.3, USBasp, signature 1E 95 16; fuse/lock FF D7 F5 FF read successfully after an initial transient ISP communication failure. Actual ELF/HEX and write/verify terminal logs were not supplied in the analyzed capture; firmware identity is supported by observed phase sequence, not a byte-for-byte flash readback.
- Source C attached in the session: Git blob SHA bfb415c1a3a7eef1326cd9f735011dd161e7db7b; SHA256 8a98430a3b1505e6b66d2c9deea4b3e7b356aaa27834ffb5d22f49407a9b52e2. This equals the repository source.
- Logic 2 screenshot and original exported CSV digital(3).csv, 172321 rows including terminal sample, last timestamp 10.055680000 s, digital sampling 2 MS/s (0.5 us). CSV SHA256 7981e22f0c9991d0066de56f925c24be431f9a731246a9c10886d1a446785312. Raw CSV and screenshot were supplied in chat; not uploaded to this repository in this commit.
- Channel order (column position, not duplicate Russian header names): CH0 OC0A/D6, CH1 OC0B/D5, CH2 phase bit 2/D11, CH3 phase bit 3/D2, CH4 OC4A/D1, CH5 phase bit 1/D8, CH6 phase bit 0/D7, CH7 T0/D4. Wiring corresponds to the planned loopback; the CSV cannot independently confirm the resistor values.

## 2. Analysis / Метод анализа

Decode phase = CH6 + 2*CH5 + 4*CH2 + 8*CH3. Group consecutive equal phase codes, ignoring blocks shorter than 20 ms (two-port update transients). Select the complete sequence 1..15 followed by 0 after reset; exclude the earlier partial run and reset. First phase begins at 2.814702000 s; final phase 0 starts at 7.492006000 s. Exclude first and last 5 ms of each stable phase. For phase 8 divide its interval into thirds and exclude 5 ms at each end of each third.

For each channel, rising-edge frequency = (number of rising edges minus 1)/(last rising edge time minus first). Values in parentheses below are numbers of full rising-edge intervals. For inactive outputs inspect state and both-edge transition count within the trimmed window. All active-channel periods varied by no more than one sample (0.5 us) within each analyzed phase; no missing full periods detected in those windows. Internal expected frequency = f_ref * 2000/[2*N*(TOP+1)]; external expected frequency = f_T0/[2*(TOP+1)]. Use contemporaneous reference for each phase. Maximum absolute relative ratio error among active OC channels: 1.706 ppm (0.0001706%), within the educational 0.2% criterion. This measures ratios in this capture, not independent oscillator accuracy.

## 3. Phase measurements / Измерения

| Phase | Configuration | Stable start s | Stable end s | OC4A Hz | OC0A Hz (periods) or state | OC0B Hz (periods) or state | Observation |
|---:|---|---:|---:|---:|---|---|---|
| 1 | Normal | 2.814702000 | 3.117955500 | 7970.125 | 486.458 (142) | LOW | TOV0/OCF/W1C self-check |
| 2 | CTC /64 TOP=249 | 3.117956000 | 3.421209000 | 7970.125 | 498.133 (146) | LOW | OCF A/B, TOV0=0 self-check |
| 3 | CTC /64 TOP=124 | 3.421209000 | 3.722451500 | 7970.111 | 996.265 (289) | LOW | 2× |
| 4 | CTC /8 TOP=124 | 3.722452000 | 4.023694500 | 7970.111 | 7970.098 (2320) | LOW | 8× phase 3 |
| 5 | CTC dual A=249 B=124 | 4.023694500 | 4.324937000 | 7970.098 | 498.131 (145) | 498.131 (144) | B leads A by 501.759 us |
| 6 | B=255 > TOP | 4.324937500 | 4.628191500 | 7970.112 | 498.131 (146) | LOW | B unreachable, OCF self-check |
| 7 | COM A=00; PORTD6=0 | 4.628191500 | 4.929432500 | 7970.098 | LOW | 498.131 (144) | GPIO independent of counter |
| 8 | GPIO HIGH / Clear / Set | 4.929433000 | 5.381296000 | 7970.084 | HIGH → LOW → HIGH | 498.131 (219) | B continues; only two A transitions in interior |
| 9 | DDRD6=0 | 5.381296000 | 5.684547000 | 7970.084 | LOW | 498.130 (145) | No A edges; conditional on R2 for LOW, no impedance measurement |
| 10 | CS=0 | 5.684547500 | 5.985789000 | 7970.084 | HIGH | LOW | No edges; TCNT0 self-check |
| 11 | CS=/64 | 5.985789000 | 6.287031500 | 7970.084 | 498.129 (144) | 498.129 (144) | Resumed |
| 12 | PRTIM0=1 | 6.287032000 | 6.588274000 | 7970.071 | HIGH | HIGH | No A/B edges; reference continues |
| 13 | PRTIM0=0 | 6.588274000 | 6.889518500 | 7970.071 | 498.129 (144) | 498.129 (144) | Resumed |
| 14 | T0 rising; TOP=3 B=1 | 6.889519000 | 7.190763000 | 7970.071 | 996.258 (289) | 996.258 (289) | 4 rising T0 edges per output transition |
| 15 | T0 falling; TOP=3 B=1 | 7.190763000 | 7.492005500 | 7970.057 | 996.258 (289) | 996.258 (289) | 4 falling T0 edges per output transition |

All phases 1–15 meet the applicable observed signal criteria. Final stable phase 0: both OC0 outputs LOW, reference active until the end of the capture. Phase 9 confirms absence of OC0A switching and continued OC0B activity; digital LOW is consistent with the planned pull-down but does not measure output impedance.

## 4. Reference and comparator phase / Опора и два компаратора

Over the complete run excluding 5 ms at both ends, OC4A = 7970.091694 Hz; period range 125.0–125.5 us; apparent source clock relative to analyzer timebase = 15.940183 MHz (−0.373854% from nominal 16 MHz). Common clock and analyzer timebase are not independently calibrated. The relative ratio precision does not establish absolute oscillator accuracy.

Phase 5: both channels are about 498.131 Hz. B rising edges precede corresponding A rising edges by mean 501.759 us (min 501.5, max 502.0 us), 0.249942 of a full period, consistent with the predicted quarter-period phase difference. OCR0B does not set an independent counter period.

## 5. External T0 edge selection / Внешний счёт T0

CH4 and CH7 show 37199 rising and 37199 falling edges each in the complete trimmed run, with brief sampled differences up to one sample; both carry the same clock signal. In phase 14 the selected T0 rising edges precede or coincide with all 580 observed transitions on each OC output within 0–0.5 us. Opposite T0 edges are about 62.5–63 us earlier. In phase 15 the selected falling edges precede or coincide with all 580 observed transitions on each OC output within 0–0.5 us; rising edges are about 62.5–63 us earlier. These are sample-level associations, not a calibrated synchronizer latency measurement. Counting selected T0 edges between consecutive OC transitions (including coincident edge using 0.75 us association tolerance) gives exactly 4 for each of 579 intervals on each output in each phase. Full OC period is therefore 8 external input periods. Measured f_OC0A/B=996.258 Hz, f_T0≈7970.07 Hz. Both rising and falling edge selection are observed, not inferred only from frequency.

## 6. Conclusions / Выводы

- Normal, CTC, OCR0A TOP, prescaler ratios, dual compare, unreachable compare B, COM output selection and GPIO override, clear/set, clock stop/resume via CS and PRR, and external T0 count on both edges are confirmed for these settings.
- Completion of the full programmed sequence is indirect evidence that programmed TIFR0/W1C and stopped TCNT0 checks did not fail. The registers were not independently observed on the analyzer.
- CPU instructions do not generate the periodic OC waveform in this test; the firmware configures autonomous hardware.
- These results support the qualitative Normal/CTC model and its frequency formulas for the tested configurations. Browser tests, exact cycle-level compare timing, hardware reset semantics versus model reset, PWM, IRQ, all register-write races, electrical impedance, independent timebase calibration and full mode coverage remain outside this result. No claim that all aspects of the simulator are validated.
