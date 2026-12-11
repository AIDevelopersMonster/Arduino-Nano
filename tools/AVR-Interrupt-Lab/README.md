# KONTAKTS AVR Interrupt Lab
A. A. Malachevsky · ORCID 0009-0008-6009-3196 · NANO-04
0.1.0 — BUILD PASS / SELECTED HARDWARE PASS: NANO-04.2 P1–P14 (14/14).

Independent successor to AVR Peripheral Lab. Preserve old monitor, Urboot and fuses. One resident firmware and one local instrument owner; future PCINT, timers, context, timing, priority, atomicity, sleep and polling experiments are planned, not implemented.

Wiring with power off: remove previous loopbacks. D6 -> 1k -> D2, D11 -> 1k -> D3; D2/D3 inputs. Logic CH0..7 = D6,D5,D9,D10,D11,D3,D2,D7; common GND, verify voltage compatibility. No other active sources. D0/D1 reserved for UART0. D9/D10 mark only the instrumented ISR body, not the complete ISR. D7 marks experiment. CH1 reserved. STOP masks IRQ and releases generators; RESET/power removal if communication is lost.

Build only with firmware/Build.ps1. Review ELF/listing, HEX boundary and hashes before separately approving application upload through verified Urboot. No automatic programming. Monitor 38400, bootloader 115200. Host HTTP API on 127.0.0.1:8766 and browser interface are implemented and used in the selected INT0/INT1 tests. Existing timer lab unchanged.

Protocol AVRIRQ/1: sequence number then command then newline. One outstanding request, no retry after unknown state.
INFO, VERSION, STOP, SNAP, RESETCOUNTS, GLOBAL 0|1, CLEAR mask (1..3 W1C), MARK 0|1, CFG channel mode budget, MASK channel 0|1, LEVEL channel 0|1, BURST channel cycles half_period_us.
Channel 0/1; mode 0 LOW, 1 CHANGE, 2 FALLING, 3 RISING; budget 1..1000 entries per channel, masks source on exhaustion (software intervention). CFG masks and clears selected source and resets its count. BURST 1..100 cycles, half-period 50..2000 us; software delay includes ISR execution and instruction overhead, not precision timing. Set initial HIGH before CFG to avoid unintentional transitions. SNAP returns I EICRA EIMSK EIFR PIND count0 count1 remaining0 remaining1 capped DDRD DDRB in decimal. Snapshot prevents ISR interference but hardware inputs/flags can change while sampled. No arbitrary memory writes. No flash/fuse/EEPROM writes.


## NANO-04.2 — INT0 / INT1 laboratory

- [Creating the Monitor / setup video](https://youtu.be/DY6_YPodPP0) (5:25).
- [Four trigger modes: physical tests P1–P8](https://youtu.be/gb5IpG6H-gU) (27:41).

- [Laboratory guide (RU)](../../labs/NANO-04-Interrupts/02-INT0-INT1/README.md) · **[Download PDF directly](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/02-INT0-INT1/NANO-04.2_INT0_INT1_Architecture_and_Laboratory_RU.pdf)**.
- [Hardware test results P1–P14](../../labs/NANO-04-Interrupts/02-INT0-INT1/RESULTS.md) · [Video](https://youtu.be/teEJPiBjg4Y).
- [Python automation](../../labs/NANO-04-Interrupts/02-INT0-INT1/run_p9_p14.py) · [PowerShell launcher](../../labs/NANO-04-Interrupts/02-INT0-INT1/Run-P9-P14.ps1).
- [Build acceptance and selected ELF review](docs/BUILD-2026-12-10.md).

Interactive segmented capture and PCINT are planned; no new firmware or service features are implied by this documentation update.
