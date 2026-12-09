# Monitor 0.1.2 — OCM candidate

BUILD PASS / R7 SELECTED HARDWARE PASS / GENERAL REGRESSION OPEN. Separate from accepted 0.1.1. See [R7 results](../../../../labs/NANO-03-Timers/R7-OCM/RESULTS.md).

## Build only
In PowerShell from repository root:
```powershell
Set-Location tools/AVR-Peripheral-Lab/candidates/0.1.2
.\Build.ps1
```
Uses original device map and image verifier; -Werror, Intel HEX checks, Urboot boundary 0x7E80. No device programming. Return build output and SHA256.

## Protocol additions
- OCM STATUS — OK 0x0000 or 0x0001.
- OCM ARM — only with both CS and COM B zero, DDRD2 input, no TSM, not already armed. Clears PORTD2.
- OCM DISARM — global STOP; disconnect PD2 driver first, clear arm, CS/COM, GTCCR, GPIO. STOP and reset also clear arm.
- W/M double COM remains rejected unless armed. While armed, changes to COM/WGM low bits or PORTD2 selector with PD2 driver enabled are rejected; driver enable requires both COM B active. Existing UART and mode restrictions retained.
- Existing host remains unchanged; do not assume it supports this firmware. Dedicated R7 experiments used direct serial and Logic 2 API; general host compatibility remains unverified.

## Acceptance checklist (partially executed; see R7 results)
1. Compile with installed AVR GCC and verify register map and application HEX.
2. On unloaded target, after separate deployment approval: STATUS=0 after reset; second COM B denied in both orders; ARM denied for each active CS/COM, DDRD2 output, TSM; repeated ARM denied.
3. STOP then ARM; configure both channels with DDRD2 input; enable driver only with both COM B active. Verify selector and COM changes denied while driver active, and readback unchanged.
4. DISARM and STOP separately: DDRD2 input, PORTD2=0, CS/COM=0, GTCCR=0, STATUS=0; double COM denied again. Verify old UART/output-A, PWM and external clock protections. Verify ordinary single-channel operation.
5. Review and test FOC static combinations and dynamic CTC on analyzer, with no external loads. Confirm exact PORTD2 AND/OR mapping from official schematic before assigning expected values.

Selected R7 hardware tests passed; not all checklist conditions or legacy protections have been tested. Full regression and binary archive remain open. STOP is not a hardware emergency stop; on loss of communication disconnect power. Do not repeat mutating commands automatically. No fuse or bootloader changes.
