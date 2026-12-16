# KONTAKTS · AVR PWM Lab · NANO-05.1H

**0.2.0-PWM SOURCE CANDIDATE · BROWSER MODEL P1–P10 accepted · HARDWARE NOT RUN.**

Dedicated source package for Timer0, Fast PWM WGM=3 (fixed TOP=255), OC0A/PD6/D6.
A. A. Malachevsky · KONTAKTS — Engineering Laboratories · 16.12.2026.
The previous AVRPL 0.1.1/0.1.2 and all NANO-04 images remain untouched. This candidate uses
a different narrow UART protocol, AVRPWM/1, not backward-compatible with AVRPL's arbitrary
register-access interface. It replaces only the application when explicitly uploaded.
References and design patterns: [NANO-05 hardware plan](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/main/labs/NANO-05-PWM/01-Fast-PWM/03-HARDWARE-PLAN.md),
[NANO-04.6H Timing Lab](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/main/tools/AVR-Timing-Lab),
[Logic 2 API](https://saleae.github.io/logic2-automation/automation.html).

## Installation for viewers

Use the pinned installation command in the [NANO-05.1 learner guide](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/main/labs/NANO-05-PWM/01-Fast-PWM).
Install-PWM.ps1 downloads the exact commit into a version directory, checks source SHA-256,
validates both PowerShell scripts, creates/reuses that revision's private Python venv,
installs pinned top-level packages, records pip freeze, and builds without programming.
Use -NoBuild to install without compiling. No existing source with a different digest is overwritten.
Requirements: Windows PowerShell 7.3+, Python 3.9+ (compatible with pinned packages for the local
Python version), AVR-GCC that supports atmega328pb, AVRDUDE with urclock support, working Urboot,
and separately installed Saleae Logic 2. AVR toolchain and Logic 2 are not silently installed.
The launcher discovers AVR tools on PATH or the previous KONTAKTS toolchain path; use -Toolchain
for other installations. Fresh Windows installation and actual AVR compilation remain to be tested.

## Before working with the board

1. Close previous lab web servers and any serial terminal; no concurrent COM or Logic 2 access.
2. With the board unpowered remove ISP and prior input/output loopbacks and active loads.
   Connect analyzer CH0 → D6/OC0A/PD6 and common GND, checking voltage compatibility.
   Other existing passive probes can stay if correctly connected. D0/D1 remain UART0.
3. On the Windows host start PowerShell 7.3+ in the unpacked AVR-PWM-Lab directory.
   The launcher prefers the private .venv installed by Install-PWM.ps1, then the known
   Saleae Python venv or an explicitly provided -Python path. Only the installer provisions
   private dependencies; external environments are unchanged.
4. Probe INFO and VERSION first. This read-only protocol probe may fail if the installed
   firmware uses a different protocol; it never uploads and never retries a mutation.
   Opening a COM port may cause a board reset on some adapters despite DTR/RTS settings.
   Verify device, bootloader and port rather than assuming old Monitor is installed.

```powershell
.\Start-PWM.ps1 -Action Probe -Port COM4
.\Start-PWM.ps1 -Action Build
```

Build compiles locally with AVR-GCC ATmega328PB support (GCC 15.1.0 used earlier), -Werror,
16 MHz, verifies Intel HEX below 0x7E80 and absence of strong IRQ handlers, saves
ELF/HEX/LST/NM/map/GCC version, source hashes and BUILD-*.zip. **No upload.**
If the installed toolchain or Python is elsewhere, provide -Toolchain <bin> or -Python <exe>.
PowerShell AST/AVR compilation must pass on the Windows host; not verified in the Linux
authoring environment. Return BUILD_ARCHIVE and build transcript before proceeding.
If a build or upload fails, preserve evidence and do not automatically rerun.

After separately accepting build output and confirming the correct board with Urboot:
```powershell
.\Start-PWM.ps1 -Action Upload -Port COM4
```
**Upload replaces current application**, but no bootloader/fuse/EEPROM write requested.
AVRDUDE urclock, m328pb, 115200 baud; -n identification followed by application-only write
with verification. The local receipt pins the verified HEX. If another application is
later flashed, the receipt is not a live flash proof; recognize wrong INFO/VERSION and
do not reuse receipt across a different target. No ISP programming in this package.

## Stage A — HARDWARE WEB

Start Logic 2 → Preferences → Automation Server (localhost:10430). Confirm physical
device, CH0 and valid sampling rate (default 2 MS/s; glitch filter not configured).
```powershell
.\Start-PWM.ps1 -Action Web -Port COM4
```
Open http://127.0.0.1:8770/ (opened by launcher). Choose **H1**, then **Выполнить и измерить**.
The host sends STOP, PWM0 APPLY, reads real registers, discards startup transient,
runs a timed Logic 2 capture, saves SAL/CSV, reads registers again, stops timer,
and presents actual measurements/physical CH0 edges, not model data.
Open capture.sal in Logic 2 from the printed archive to zoom or inspect cursor measurements.
Compare H1 vs H2 (same period, width changes) and H4 (one-tick impulse).
Use any other selected case as desired. Browser panels only run one case per click.
No simulation fallback: if UART/API/capture/parser fails, result remains incomplete;
failure ZIP is retained. Close the server with Ctrl+C before batch.
STOP is a protocol action; on loss of communication the timer may continue, so reset or
disconnect power if needed.

## Stage B — HARDWARE CLI

The same image and acquisition core; no reflash between cases.
```powershell
.\Start-PWM.ps1 -Action Batch -Port COM4
```
Optional subset: `-Cases H1,H2,H4`. Default executes all 11 capture cases sequentially.
The original H1–H8 plan numbering is preserved; H5 is split into A/B, H9/H10
cover remaining P3/P10. H8 includes an actual H1 setup before STOP.

| Hardware | Browser | N | OCR0A | COM | DDR | Expected |
|---|---|---:|---:|---:|---:|---|
| H1 | P1 | 64 | 127 | 2 | 1 | T 1024 µs, HIGH 512 µs |
| H2 | P2 | 64 | 63 | 2 | 1 | T 1024 µs, HIGH 256 µs |
| H3 | P4 | 64 | 63 | 3 | 1 | T 1024 µs, HIGH 768 µs |
| H4 | P5 | 64 | 0 | 2 | 1 | T 1024 µs, HIGH 4 µs |
| H5A | P6 | 64 | 255 | 2 | 1 | HIGH constant |
| H5B | P9 | 64 | 255 | 3 | 1 | LOW constant |
| H6 | P7 | 8 | 127 | 2 | 1 | T 128 µs, HIGH 64 µs |
| H7 | P8 | 64 | 127 | 2 | 0 | DDR=0 readback; electrical input not asserted |
| H8 | — | 64 | 127 | 2 | 1→0 | H1 then STOP; CS/COM/DDR=0 |
| H9 | P3 | 64 | 191 | 2 | 1 | T 1024 µs, HIGH 768 µs |
| H10 | P10 | 64 | 128 | 2 | 1 | T 1024 µs, HIGH 516 µs |

Each run creates a timestamped directory and one ZIP in runs/. The batch ZIP includes one
subdirectory per case (capture.sal, digital.csv, uart.json, report.json), build receipt and
artifacts, summary.json, SHA256SUMS.txt. The CLI stops on error without silent retries, so a ZIP
can be partial. Return the entire ZIP, not just summary.json. PASS_SELECTED_SCOPE requires all
requested cases to complete within their stated scopes. Two hardware modes H7/H8 record
PIN_LEVEL_NOT_ASSERTED even on a successful run. They are not impedance measurements.

## Evidence criteria

- Timer0 readback verifies TCCR0A/TCCR0B/OCR0A, DDRD6, PORTD6, TIMSK0 before & after capture.
- 0.30 s timed acquisition; 2 MS/s ⇒ 0.5 µs sample spacing. For periodic cases ≥100 complete
  measured rising-to-rising cycles, ignoring truncated edges, with HIGH/LOW/duty/frequency.
  Every period within ±1% of the nominal period plus 2 sample intervals (predeclared nominal
  clock band, not oscillator calibration); every HIGH within 2 Ts × (1+D) of measured T×D.
- Constant levels: raw timed SAL plus CSV with expected initial level and no transitions.
  CSV export may contain only one initial row, so its ending timestamp alone need not prove
  the capture duration. Rate is requested, not an independent timebase calibration.
- H7/H8: raw capture retained, no pin-level/impedance inference from input voltage. No claim
  about internal OC0A from external pin or transition timing of double buffering.
- No changes to Timer1/2/3/4 PWM, no IRQ enabled, D6 only. Scope: settled PWM, no F_CPU calibration.
- Firmware applies only correctly ranged inputs. Acknowledgment sequence mismatch, timeout or
  serial error closes the port and forbids automatic retries. STOP releases D6 and stops clock.
  Protocol: seq INFO, VERSION, SNAP, STOP, PWM0 APPLY N OCR COM DDR. Decimal numbers only.
  SNAP fields in order: TCCR0A TCCR0B OCR0A DDRD6 PORTD6 TIMSK0 TCNT0.

## Validation status

Linux authoring: Python synthetic unit tests (including mock batch ZIP), HTML script syntax; no physical Logic 2,
Windows PowerShell or AVR-GCC ATmega328PB compiler available. No compiled HEX supplied.
Host source candidate, not HARDWARE PASS. Run Build locally first. The installer provisions only a per-revision private venv; current Windows execution is NOT RUN.
