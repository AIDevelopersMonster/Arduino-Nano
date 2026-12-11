# NANO-04.4H — extension CLI, H6/H7

PASS_SELECTED_SCOPE, 11.12.2026. [Actual operator result](../../../labs/NANO-04-Interrupts/04-Timer-IRQ/hardware/H6-H7-2026-12-11/RESULTS.md): 3/3 cases, 83/83 checks, 19/19 strobes; PARTIAL_CODE_PASS on legacy layout. Existing accepted Monitor AVRTIRQ/1 0.1.0; no upload, no changes to firmware/fuses/dependencies. Stop browser server with Ctrl+C in its terminal; retain Logic 2 API 10430 and existing wiring.

- H6-W1C: Timer0 3 pending under CLI; write zero, then clear Compare A only; B and OVF serviced in order 15,16.
- H6-REPEAT: Timer2, two nominal 100ms runs under CLI, OVF only enabled; remove mask, SEI, restore mask -> one ISR9; another run under CLI and SEI -> another ISR9. Flags from Compare remain masked. The number of actual wraps is not directly measured; duration and /1024 imply multiple wraps under known nominal clock.
- H7-PRIORITY15: configure and run all five counters with I=0, stop them, observe 15 flags, SEI. Expected 7,8,9,11,12,13,14,15,16,33,34,35,42,43,44; not all 18 (CAP excluded).
- One independent timed 8s capture per case; after MARK0/STOP, wait until timed capture finishes so final edges are retained. SAL, raw CSV, report JSON and ZIP. No continuous capture pause.
- Layout legacy: CH2 strobe, CH3 MARK, b0 CH5, b1 absent, b2 CH1, b3 CH0, b4 CH7. Partial projected-code comparison against UART vector order; no claim of five-bit independent identity. Layout full: CH0–4 code, CH5 strobe, CH6 MARK. Must explicitly select actual layout; default legacy for current stand.
- Separate MCU/physical status; full or partial code results indicated, no substitution of simulated results. Physical validation uses complete MARK, all pulse counts and stable observable code. Synthetic self-tests execute before accessing devices. No hardware run here.
- Launcher reuses the already installed isolated venv and accepted source service, verifies service hash against pinned revision. For new stand use regular Start-TimerIRQ.ps1 first. Port and root configurable. No changes to browser v1.0.

Run the pinned launcher with -Revision <extension SHA> -Port COM4 -Layout legacy. InstalledRevision defaults to the accepted 75f9019 release. Report RESULT_ARCHIVE path even on failure. 

Video and complete RU guide for NANO-04.4: [YouTube](https://youtu.be/NXcQAPUFYIY) · [PDF](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/04-Timer-IRQ/NANO-04.4_Timer_IRQ_Architecture_and_Laboratory_RU_series.pdf).
