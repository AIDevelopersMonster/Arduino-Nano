# NANO-04.6H6 — AVR saturation research
12.12.2026 · KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196

**H6 SOURCE CANDIDATE v0.1.0; AVR build and hardware tests pending.** H1–H5 original image/results remain unchanged. Candidate source package delivered separately to operator: `NANO-04.6H6-v0.1.0.zip` (19873 bytes), SHA-256 `59ab1a097bbe60c03a944cc1683e5bd7ae56b160f929ff5cb6104d1b97c8b2dc`. Source manifest 10/10 checks; ZIP CRC pass. The source package itself is not yet a GitHub file; this document records the experiment and the exact distributed archive. Base source [cbb1018f39dc492ac728b79015eabca2bc0b8816](https://github.com/AIDevelopersMonster/Arduino-Nano/commit/cbb1018f39dc492ac728b79015eabca2bc0b8816).

## H5 re-analysis

Primary operator ZIP `20261212T184101Z-9d7b4b91.zip`, SHA-256 `a430bab1851d225c092c453a476140c7caa1582c3a1d9aa648fa4280518544d1`. Recomputed directly from [original digital CSV](H5_ASM_64/digital.csv) and original UART response in report.json:
`7 OK 5 64 396 828 6 7 2 55 63 63 0 64 8 0`.

| Quantity | Value |
|---|---:|
| Timer3 window W | 66364 ticks |
| OC1A event edges | 1036 |
| completed IRQ / D10 pulses N | 396 |
| pending selected flag | 1 |
| inferred coalesced events | 639 |
| 167*N | 66132 |
| W-167*N | 232 |
| minimum intervening main instructions N-1 | 395 |
| deficit under documented model | 163 ticks |
| ISR-rise intervals | 395, all 21 samples |
| OC1A intervals | 1005 x 8 samples; 30 x 9 samples |
| D10 high widths | 389 x 18 samples; 7 x 17 samples |
| mean rise spacing relative to reference timer | 167.39350180505414 cycles |

The ratio is 64*(mean ISR-rise interval)/(mean OC1A edge interval). The uncertainty from the two long-span endpoint quantizations is much smaller than the 0.6065-cycle difference to the 168-cycle lower bound, conditional on a common timebase and correct edge correspondence. The average pulse width is not automatically unbiased under phase-locked sampling. No claim that actual silicon violates the device specification. CSV and report are not independent provenance streams; preserve SAL. The H5 count balance is accepted in selected waveform scope; full cycle accounting remains OPEN.

Device-specific Microchip ATmega328PB [9.7 Reset and Interrupt Handling](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-D7FDA569-DE8E-4844-93E5-3A7FD0B9DA02.html) states that at least one main instruction executes before servicing a pending IRQ after RETI. [9.7.1 Interrupt Response Time](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-8C0F4A60-74A0-45B1-9A2B-DF6EB2BCCB82.html) gives minimum 4-cycle entry, usual 3-cycle JMP, 4-cycle return. H6 tests these assumptions jointly, not separately.

## Preregistered H6 paired experiment

Separate firmware protocol AVRTIMEH6/1, Timer1 CTC /1, period 64, unchanged ASM ISR with 128 NOP; same D9/OC1A and D10/ISR probes, Timer3 one-overflow window. WDT one-second reset escape if foreground does not progress; no EEPROM/fuse/bootloader writes. No change to prior accepted firmware source.

| Mode | Main loop | TIMSK1 | Aim |
|---|---|---:|---|
| 0 H6A0 | 8 NOP | 0 | Masked control |
| 1 H6B0 | 8 LDS r18,irq_count | 0 | Masked control |
| 2 H6A1 | 8 NOP | 2 | Saturation |
| 3 H6B1 | 8 LDS r18,irq_count | 2 | Saturation |

Foreground assembly counts iterations in r24:r25, preserved by ISR. Normal iteration: ADIW (2 cycles), 8 NOP or 8 LDS (8 or 16 cycles), SBIS (1 cycle), RJMP (2 cycles). Final SBIS skips RJMP, terminal loop one cycle and one instruction shorter. Exact opcode verifier independently checks linked bytes of foreground entry, both branches, each loop and clock-stop path from HEX. Nominal window overhead O=8 cycles (after Timer3-start STS: Timer1-start STS, SEI, CLI, Timer1-stop STS, Timer3-stop STS).

Let M be measured iteration count and N be IRQ count. W=65536+tail. L=13M-1 (A) or 21M-1 (B). I=11M-1 main instructions. Residual R=W-L-8-167N; effective whole-window IRQ cost (W-L-8)/N (when N>0). Pre-register tolerance abs(R)<=4; both masked controls must agree first. Necessary bound I>=N-1 in active runs. Model disagreement is a valid ANOMALY, never silently accepted. If controls fail, absolute IRQ cost uninterpretable. The effective cost includes unmodelled effects and cannot identify separate entry/RETI duration. No individual pairing under overload. Isolated initial OC1A falling edge may be excluded only if initial HIGH, D10 LOW, following rising edge at least 1 ms later, no ISR in preamble; preserve raw CSV and record excluded sample.

## Candidate QA and next action

- Python syntax and synthetic balance tests passed; injected residual >4 detected.
- Synthetic initial transition and control capture test passed.
- New host analysis replay of real H5 CSV: 1036 / 396 / 639; ratio 167.39350180505414.
- Foreground exact opcode verifier synthetic fixture passed; deliberate changed opcode rejected. Common instruction encoding cross-checked against actual previous ISR bytes.
- Source manifest 10/10 verified; archive CRC passed.
- No local AVR-GCC or PowerShell. No new ELF, HEX, Windows run, or Logic 2 capture yet. Upload only after independent build review.

Operator extracts to a new directory and runs `Start-H6.ps1 -Action Build -Port COM4`; generates H6-BUILD-*.zip, without MCU writes. Later explicit Upload requires reviewed HEX SHA-256; Run uses prior Python environment. 
