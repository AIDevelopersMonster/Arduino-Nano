# AVR-PCINT-Lab — NANO-04.3H
A. A. Malachevsky · KONTAKTS · ORCID 0009-0008-6009-3196

**0.1.0 BUILD PASS · H0.1 UART PREFLIGHT PASS (operator log, 89/89) · H1–H6, H10 HARDWARE PASS (8/8 captures, 857/857 comparisons; H10=B). H7–H9 DEFERRED; COURSE STAGE CLOSED.** Separate from the accepted AVR Interrupt Lab 0.1.0 (INT0/INT1). First stage only PCINT2 on PD2/PD3, same loops and analyser probes. [Hardware programme](../../labs/NANO-04-Interrupts/03-PCINT/hardware/README.md).

## Build only

Run Build-PCINT.ps1 with a pinned full revision containing this directory. The script downloads the source and HEX verifier, builds with the existing GNU AVR toolchain, exports ELF/HEX/LST/NM, checks application boundary and the PCINT2 symbol, prints hashes and packs evidence into a ZIP. No COM port access or programming. Review the build archive before separate upload. [H0 accepted build and listing review](docs/BUILD-2026-12-11.md).

## UART protocol (candidate)

AVRPCINT/1, USART0 polling 38400 8N1. Nonzero decimal sequence number, command, LF. One outstanding request. Not compatible with AVRIRQ/1 service; do not connect the old service to this candidate. H0.1 installer and UART preflight candidate are available; no host GUI yet; H1/H2 use separate direct UART/Logic 2 scripts.

| Command | Effect |
|---|---|
| INFO / VERSION | Identify AVRPCINT/1 ATmega328PB 16000000 / 0.1.0. |
| STOP | CLI, disable INT/PCINT and timer sources, clear masks and flags, release generators, keep last counts; remaining=0. |
| LEVEL n 0/1 | Set generator n=0 (D6→D2) or 1 (D11→D3). Prepare both levels before CFG. |
| CFG mask budget | Requires I=0 and PCICR=0; mask 4/8/12 (PD2/PD3), budget 1..1000. Save baseline, reset software state, W1C PCIF2; leaves PCIE2=0. |
| PCIE 0/1 | Disable/enable only group 2; does not clear flag or resample baseline. Enable requires configuration and budget. |
| GLOBAL 0/1 | CLI/SEI; rejects SEI with IVSEL set. |
| CLEAR 4 | Direct PCIF2 W1C; no read-modify-write. |
| MARK 0/1 | D7 phase marker. |
| SNAP | Decimal fields below. |

SNAP: I PCICR PCIFR PCMSK2 PIND_RAW PD23 previous changed rising falling count remaining capped EIMSK DDRD DDRB. PD23 and previous use bit mask 0x0C; PIND_RAW includes UART and other pins and need not equal PD23. ISR entry samples PD2/PD3, computes delta, updates previous and counters, generates D9 marker and masks PCICR when budget is exhausted. Budget is software protection, not an architectural limit. SNAP excludes ISR interference in the atomic block but not hardware transitions between register reads. No arbitrary register writes; no command to force an ISR; no change to boot/fuses.

## H0.1 — install and check wiring

Use `Install-PCINT.ps1 -Revision <full installer revision> -Archive <accepted H0 ZIP> -Upload` only after closing the old lab service and checking wiring. The script checks the exact H0 archive/HEX hashes, uses urclock at 115200 without fuse/lock writes, verifies application programming, then uses `host/preflight.py` at 38400 to check identity, all four PD2/PD3 combinations with masks and I=0, CFG and PCIE under CLI, and final STOP. Sends no commands after unknown framing/timeout. Saves ZIP with transcript and JSON. [H0.1 terminal record](docs/PREFLIGHT-2026-12-11.md): 89/89 checks reported by operator, archive review pending. Existing private pyserial directory was reused.

## H1 — first physical PCINT2 experiment

[host/run_h1.py](host/run_h1.py) reuses the existing preflight module. Use --self-test for synthetic CSV checks and --run for the physical experiment. Requires Logic 2 API enabled at localhost:10430, one physical device, existing loopback, and the same pyserial PYTHONPATH used in H0.1. Captures two marked PD2 edges, verifies register snapshots, and checks digital CSV for two D9 ISR pulses. No flash writes. [H1 accepted result](../../labs/NANO-04-Interrupts/03-PCINT/hardware/H1/RESULTS.md): 92/92 checks, two markers.

## H2 — pin mask

[host/run_h2.py](host/run_h2.py): PCMSK2=04, PD3 rises first (expected no ISR), then PD2 rises (expected one ISR, changed=04, previous=0C). Same Python and capture wiring; --self-test then --run. [H2 accepted result](../../labs/NANO-04-Interrupts/03-PCINT/hardware/H2/RESULTS.md): 92/92.

## Sequential batch

[host/run_batch.py](host/run_batch.py) runs H3–H6 and H10-I1/H10-I0 in sequence with per-case 8 s captures and one evidence ZIP; same preflight.py and pyserial setup, no upload. H10 branches on observed flag. Run --self-test before --run. First batch H3 reached both physical ISR markers and 92/92 checks but stopped on initial CSV levels. [Attempt record](../../labs/NANO-04-Interrupts/03-PCINT/hardware/H3/attempt-01/RESULTS.md). Revised startup analysis retains the raw discrepancy, adds CAPTURE_BASE before CFG, and passed local regression/self-tests; [Full hardware rerun PASS](../../labs/NANO-04-Interrupts/03-PCINT/hardware/batch-2026-12-11/RESULTS.md): 6/6 captures, 673/673 comparisons, hypothesis B in both H10 trials. H7–H9 excluded.

## Safety and scope

Before eventual upload, stop the old service and review application image. D0/D1 reserved for UART0; only the two verified 1 kΩ loops, shared ground, voltage-compatible logic analyser. No other sources. Keep old firmware and restore it separately when required. Never retry a command after an unknown outcome. RESET or power off on lost transport. Future PCINT0/1/3 and capture service are not implemented.

## Next stage — four PCINT groups

[Separate v0.2.0 candidate](v0.2/README.md). Build-only [clean deployment script](v0.2/Build-PCINT4.ps1); AVRPCINT/2, incompatible with this v0.1.0 host. Existing accepted source remains unchanged. H7–H9 pending build, review, wiring preflight and hardware test.

## NANO-04.3H video and manual

[Video](https://youtu.be/6uzG8dATvhY) · [hardware laboratory manual](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3H_PCINT_Hardware_Laboratory_RU.pdf). H7–H9 remain calculated scenarios until hardware verification.

Stage closed for course progression on 2026-12-11. The accepted v0.1.0 remains unchanged. Four-group v0.2.0 build and clean deployment are deferred; last attempt stopped at the PowerShell parser on unquoted `-Wl,-Map=monitor.map`. No v0.2 MCU writes. Next course lab: [NANO-04.4](../../labs/NANO-04-Interrupts/04-Timer-IRQ/README.md).
