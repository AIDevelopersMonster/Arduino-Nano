# AVR-PCINT-Lab 0.2.0 — NANO-04.3H, four groups

**SOURCE CANDIDATE / BUILD AND HARDWARE NOT RUN — DEFERRED.** Separate from the accepted 0.1.0 PCINT2 firmware; no old file replacement. Protocol AVRPCINT/2, USART0 38400 8N1. Stage H7–H9. Firmware exposes a limited set of pins and masks, not every possible GPIO.

## Clean deployment

Keep existing laboratory evidence and standard external tools; no old NANO directory, old .deps, or author's ZIP required for this build. A fresh Root creates its own unique build directory, downloads this revision, compiles, checks image boundary and all four ISR symbols. With -PrepareHost explicitly, creates a new .venv inside the build directory and installs requirements from package index. No modification of old Saleae environment; inherited PYTHONPATH/PYTHONHOME cleared temporarily. Exact resolved host package versions recorded in host-freeze.txt. This tests isolated project deployment, not a bare Windows installation. The venv is not included in evidence ZIP.

Prerequisites Windows, PowerShell 7.3+, Python 3.9+ ([Python](https://www.python.org/downloads/windows/)), AVR GNU Toolchain supporting ATmega328PB (reference GCC 15.1.0, [installation article](../../../articles/AVR_Toolchain_4_RU.md)). Toolchain is resolved on PATH or the documented installation directory; use -Toolchain <bin> or -Python <python.exe> for other layouts. Internet access to GitHub/PyPI. Later steps require [AVRDUDE](../../../docs/AVRDUDE.md) with urclock/m328pb, prepared [Urboot](../../../docs/Bootloaders.md), CH340 driver, one physical Saleae-compatible Logic device and Logic 2 API. No COM open, flash upload, fuse or EEPROM operations by Build-PCINT4.ps1. Review build ZIP and accept actual image hash before separate upload.

## New wiring — only after build review

Power OFF and remove previous D6–D2 and D11–D3 experiment wiring/probes before changing layout. Check actual board routing, particularly A6=PE2 and A7=PE3. Do not drive PE0 or PE1: a classic 328P PCB may connect these package pins to rails. Use 1 kΩ per loop, common ground, compatible logic levels, no ISP attached and no other driver. Confirm continuity and no rail connection at inputs before active tests. Do not assume label proves routing. The firmware does not drive A6/A7.

| Generator command | Output | 1 kΩ to input | Group / PCINT | Logic channel |
|---|---|---|---|---|
| LEVEL 0 b | D4 / PD4 | D8 / PB0 | 0 / PCINT0 | CH0 |
| LEVEL 1 b | D5 / PD5 | A0 / PC0 | 1 / PCINT8 | CH1 |
| LEVEL 2 b | D6 / PD6 | D2 / PD2 | 2 / PCINT18 | CH2 |
| LEVEL 3 b | D11 / PB3 | A6 / PE2 | 3 / PCINT26 | CH3 |
| LEVEL 4 b | D3 / PD3 | A7 / PE3 | 3 / PCINT27 | CH4 |
| Group code bit 0 | D7 / PD7 | analyser only | code low bit | CH5 |
| Group code bit 1 | D10 / PB2 | analyser only | code high bit | CH6 |
| ISR strobe | D9 / PB1 | analyser only | high in marked part | CH7 |

The group code is 00,01,10,11 for groups 0,1,2,3; decode only while D9=HIGH. Code valid before strobe and until strobe falls. No additional phase marker: host snapshots and successive input changes delimit phases. At 2 MS/s verify code during strobe, not sub-sample transition order. Marker is not full ISR time. Five inputs and three marker channels occupy all eight digital channels; generator output waveforms are not independently captured in this configuration. Loopbacks must pass UART preflight before running experiments.

## Register and protocol contract

PCICR data 0x68; PCIFR 0x3B; PCMSK0/1/2/3 data 0x6B/0x6C/0x6D/0x73. Vector indices 3,4,5,27; program word addresses 0x0006/0x0008/0x000A/0x0036, byte addresses 0x000C/0x0010/0x0014/0x006C. Static assertions against target headers. No arbitrary register writes.

Frame: nonzero decimal sequence number, space, command, LF. Reply same seq, OK or ERR; one outstanding request. Not compatible with AVRPCINT/1. Stop on unknown outcome, no retry. STOP disables all masks and groups, releases generators, retains counts/order but sets budgets zero; RESET under STOP clears state and trace. Start each trial STOP, RESET, LEVEL 0..4 0, verify physical input baseline. No interrupts until explicit GLOBAL 1.

| Command | Effect |
|---|---|
| INFO / VERSION | AVRPCINT/2 ATmega328PB 16000000 / 0.2.0 |
| STOP / RESET | disable/release / clear software state after STOP |
| LEVEL n b | n=0..4, b=0/1; first preparation only under CLI and groups off |
| CFG g m budget | g=0..3, m nonzero subset of 01/01/04/0C respectively, 1..1000; requires all five generators prepared and directions correct, I=0 PCICR=0; captures group baseline, resets that group, W1C only its flag |
| PCIE m | 0..15 complete group-enable mask; checks configuration and remaining budgets, does not clear pending flags |
| GLOBAL b | CLI/SEI, IVSEL guard |
| CLEAR m | direct PCIFR W1C mask 1..15, requires CLI |
| SNAP | all group registers and software states, 47 decimal fields |
| ORDER | trace length, overflow (0/1), group indices in execution order |

SNAP field order: I, PCICR, PCIFR, EIMSK, prepared, order_len, order_overflow; PCMSK0..3; PINB/PINC/PIND/PINE raw; DDRB/DDRC/DDRD/DDRE; for each group 0..3: previous, changed, rising, falling, count, remaining, capped. Input bit masks 01/01/04/0C; raw port values include other pins. Atomic software snapshot excludes ISR interference but does not freeze hardware. ORDER bounded at 64; overflow disables all PCIE, per-group budget exhaustion disables that group. STOP does not clear previous observed counts; next RESET explicit.

## Planned acceptance

H0.2 build + machine image review. H0.3 install and five independent loopback checks with I=0 and PCMSK/PCICR=0. Only after these gates, automated package:
- H7: masks 01/04 on groups 0/2; pending flags 05 under CLI; CLEAR 1 -> 04; SEI services only group 2; positive control on group 0.
- H8: mask 0C, group 3, two individually observed PE2/PE3 transitions, group code 11, verify changed/rising/falling and counts, other group masks zero.
- H9: all groups pending via inputs in reverse priority 3,2,1,0 under CLI, then SEI. Expected group order 0,1,2,3 in ORDER and physical D9 strobe code. This is priority among pending interrupts, not preemption/nesting.
- Preserve observed PCIFR, group states, UART, CSV/SAL. H10 prior result applies to PCINT18/PCINT2; do not silently extrapolate to other groups.

References: [Microchip ATmega328PB vector table](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-F3266720-5DBF-4EA7-876C-81574D15CD24.html), [Port E functions](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-86A5E9C7-7954-46AE-A60F-6FF502A8DFBB.html), [PCMSK3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-815378B2-1CB0-479A-809F-012577D200A6.html).

## Deferred build attempt, 11.12.2026

Operator reported PowerShell ParserError on unquoted `-Wl,-Map=monitor.map` in Build-PCINT4.ps1. Quote the complete linker argument as `'-Wl,-Map=monitor.map'` before the next build attempt. This is a proposed syntax correction, not an accepted build. No upload occurred. Old NANO rename failed Access denied; no clean-room reproduction demonstrated. Course progression continues at NANO-04.4 independently.
