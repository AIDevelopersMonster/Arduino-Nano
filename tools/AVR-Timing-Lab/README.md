# KONTAKTS · NANO-04.6H — AVR Timing Lab
**v0.1.0 — SOURCE CANDIDATE. Windows build, Logic 2 capture and hardware acceptance pending.** А. А. Малачевский · ORCID 0009-0008-6009-3196 · 12.12.2026.

[Programme 04.6](../../labs/NANO-04-Interrupts/06-Latency-Jitter/README.md) · [Hardware plan](../../labs/NANO-04-Interrupts/06-Latency-Jitter/03-HARDWARE-PLAN.md).

## Wiring and measurement
Keep legacy CH2→D9/PB1/OC1A, CH3→D10/PB2 (full CH5/CH6). Common GND. Disconnect ISP and active loopbacks before upload. D9 now hardware reference; D10 now ISR marker. No other probes are interpreted. Timer1 CTC mode 4, /1, OCR1A=OCR1B=period−1, OC1A toggles at each compare. Count **both** edges (event period is half OC1A waveform period). Timer1 COMPA index 11 (word 0x0016, byte 0x002C), COMPB index 12 (word 0x0018, byte 0x0030); only one selected mask. Both comparators share TOP. Timer3 normal /1 counts one 16-bit overflow, then main stops clocks and masks; actual window is 65536+tail CPU ticks and includes small setup/stop overhead. No UART during the burst. STOP sets OC1A latch low using FOC1A before capture, not inside it; last OC1A level held until capture ends. No change to fuse, EEPROM or bootloader.

## One image, six cases

| Case | Index | Period (cycles) | IRQ | Aim |
|---|---:|---:|---|---|
| H1 ASM | 0 | 1024 | COMPA | Physical event → marker, width |
| H2 GCC | 1 | 1024 | COMPB | Real compiler listing vs manual ASM |
| H3 ASM | 2 | 1001 | COMPA | Quantized jitter relative to foreground loop |
| H4a ASM | 3 | 512 | COMPA | Load |
| H4b ASM | 4 | 256 | COMPA | Load |
| H5 ASM | 5 | 64 | COMPA | Coalescence during bounded overload |

Both ISRs raise D10, increment same 16-bit counter, execute 128 NOP, lower D10, return; ASM explicitly saves r24/r25/SREG, GCC saves required state. NOPs deliberately stretch the pulse to >8 μs at 16 MHz. Not the 15-cycle minimal ASM from BROWSER MODEL. Predicted ASM full IRQ 167 cycles, marker-high 140 cycles, accept→marker 16 cycles; actual GCC determined only by ELF. H1/H2 compare equivalent observable operation on different compare vectors, not compiler-independent overhead in arbitrary code. H3 natural phase variation, not exhaustive single-cycle phase sweep.

## Install / launch
Windows PowerShell 7.3+, Python 3.9+, AVR-GCC ATmega328PB support (15.1.0 used before), avr-objcopy/objdump/nm/size, avrdude 8.3, existing verified Urboot/COM4 115200. Logic 2 Automation API localhost:10430. Download Start-Timing.ps1 at the exact source revision; validate PowerShell AST before running. Pass -Revision <40 SHA> -Port COM4. Default builds only, no MCU writes. Script runs Python syntax/synthetic tests, verifies strong vectors 11/12, both JMP targets, SREG save/restore, balanced stack, actual marker/counter addresses and NOPs, fixed timing path, Intel HEX addresses below 0x7e80. If anything fails, no upload. Then explicit -Upload -Run starts http://127.0.0.1:8769/; application replaced only by explicit upload. Default -SampleRate 2000000; use higher supported rate only with actual analyzer capabilities and unchanged wiring. No fallback to synthetic data. Close previous local lab services. Optional -Layout full for alternate verified wiring. Separate directory Desktop/NANO/AVR-Timing-Lab/versions/<revision12>. The original 04.5H files unchanged.

## Procedure
1. Open Logic 2, enable Automation API, ensure a single physical analyzer. Run H1 in WEB with Logic 2 checked. Inspect MCU and CSV status, two physical signals, actual listing cycles, edge spacing, count and ZIP. If failed preserve ZIP; do not retry an unknown transport state; reset target.
2. After H1 passes, stop local server Ctrl+C, use the same installed image. From the version directory run:
    `.\.venv\Scripts\python.exe -I service/server.py --port COM4 --layout legacy --rate 2000000 --batch --cases 1 2 3 4 5`
3. Each case saves UART raw, build-info, ELF/HEX/LST/NM/map, SAL/CSV, JSON and SHA256. Results in runs/*.zip. Physical waveform PASS is **not** calibrated absolute timing acceptance.

## Metrics
Physical edge count E, MCU completed IRQ N, pending selected flag P. Inferred merged E−N−P (provided both edges captured without missing transitions and no boundary ambiguity); H5 does not claim individual event/ISR pairing. Other cases require no merged events and ordered pairing. Load estimate N×C_IRQ/(65536+tail); includes Timer3 setup/stop interval, not just OC1A burst. Demand C_IRQ/period. Measured event→D10 is a quantized pin-to-pin latency including entry, vector, prologue and GPIO instruction; neither it nor D10 width equals bare IRQ-entry latency or full ISR time. 2 MS/s sample step 0.5 µs = 8 nominal CPU cycles. Sub-sample jitter not resolved. Higher rate alone does not calibrate channel skew or clock accuracy. H5 output is an inferred count balance, no exact event attribution.

## Limits
Candidate source only; no compiled AVR binary or physical measurements claimed at authoring. Local launcher must first pass build and self-tests. If GCC emits an instruction outside whitelist, STOP at build and inspect actual listing. Current model uses Timer2 while physical reference uses Timer1, chosen to reuse established D9/D10 wiring. No nested IRQ, sleep, unrestricted commands, or arbitrary hardware single-step.
Sources: [ATmega328PB vector table](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-F3266720-5DBF-4EA7-876C-81574D15CD24.html), [AVR130 timer events](https://onlinedocs.microchip.com/oxy/GUID-93DE33AC-A8E1-4DD9-BDA3-C76C7CB80969-en-US-2/GUID-E75A1448-9978-4066-A3A9-34A8B3760999.html), [Logic 2 API](https://saleae.github.io/logic2-automation/automation.html).
