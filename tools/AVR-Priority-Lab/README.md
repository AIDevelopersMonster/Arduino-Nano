# KONTAKTS · NANO-04.7H — AVR Priority Lab
**v0.1.0 — source candidate, ready for build attempt; NOT hardware accepted.** А. А. Малачевский · ORCID 0009-0008-6009-3196 · 13.12.2026.

[Programme and browser model](../../labs/NANO-04-Interrupts/07-Priority-Nesting/README.md) · [P4 acceptance](../../labs/NANO-04-Interrupts/07-Priority-Nesting/model/2026-12-13/ACCEPTANCE.md).

## 1. Stand and safety
ATmega328PB, 16 MHz, USART0 polling 38400, Urboot COM4 115200. Logic 2 API 127.0.0.1:10430. Legacy CH2=D9/PB1 (A), CH3=D10/PB2 (B), common ground. Only input probes; remove ISP and active loopbacks before upload. D9/D10 are software ISR markers, NOT compare reference outputs. C has no external marker. Keep H6 firmware until H6-R2 completed or explicitly released. No fuse, EEPROM or bootloader writes. One-shot compare requests, own mask disabled at ISR entry, only outer A/B can execute SEI, Timer3 overflow bounds normal window and watchdog backs it up. No deliberately overflowing stack. Do not retry unknown transport state; preserve failed archive and reset before investigation.

## 2. Cases and acceptance
A Timer2 COMPA vector 7, B Timer1 COMPA 11, C Timer0 COMPA 14. Byte vector addresses 0x1C, 0x2C, 0x38. Marker rising/falling represent instrumented ISR body boundaries after/before compiler prologue/epilogue, not entry acceptance or RETI.
| Index | Case | Expected MCU journal | Expected physical marker edges |
|---:|---|---|---|
|0|H1 pending A/B/C|A enter/leave, B enter/leave, C enter/leave|A+ A- B+ B-|
|1|H2 no preemption|B enter/leave, A enter/leave; A flag pending at B leave|B+ B- A+ A-|
|2|H3 high nested|B enter, A enter/leave, B leave|B+ A+ A- B-|
|3|H4 low nested|A enter, B enter/leave, A leave|A+ B+ B- A-|
|4|H6a masked flag|A flag before enable, then A enter/leave|A+ A-|
|5|H6b W1C|A flag before direct W1C, no journal|no marker transition|
|6|H7 SEI/RETI|A enter/leave with GPIOR0=1, B enter/leave with GPIOR0=3|A+ A- B+ B-|

H1 means simultaneously pending at arbitration, not simultaneous physical match. H2–H4 first match nominally ~1k/~5k CPU cycles, not precise phase alignment. H7 checks two protected foreground instructions by values 1/3, not bare entry latency. SP snapshots must pair and decrease for nested frame; exact byte count from compiler listing, not browser's five-byte model. H6b needs complete timed capture plus MCU journal (no edge alone cannot prove no interrupt). H5/H8/H9 deferred. Only H4 manual WEB; CLI all seven including repeated H4. No automatic retry.

## 3. Build first (no board access)
Windows PowerShell 7.3+, existing Python 3.9+, AVR-GCC supporting ATmega328PB (previous 15.1.0). Download Start-Priority.ps1 from an exact commit revision containing this README, pass that same 40-character revision. Default build only: no serial, avrdude, device reset or upload. Downloads sources to Desktop/NANO/AVR-Priority-Lab/versions/<revision12>. Runs Python syntax checks, synthetic MCU/CSV tests, build parser self-tests, compiler, actual disassembly gate and Intel HEX boundary check. BUILD_GATE_PASS_REVIEW_REQUIRED is not approval for flash. Send BUILD-*.zip for review, even on failure. No manual configuration necessary on the same environment as 04.6H.

## 4. After build review and H6-R2 release only
Use the same pinned launcher and revision, with -Port COM4 -H6R2Complete -Upload -Run -ExpectedHexSHA256 <reviewed 64-digit hash>. The explicit switch is an operator declaration, not automatic detection of H6 completion. Launcher checks hash of newly built HEX; mismatched image is rejected. Urboot application write only below 0x7e80 and normal avrdude verification. Close prior serial clients/services. Logic 2 open with one actual analyzer and Automation API enabled. Default 2 MS/s all eight channels, 3-second capture. Web http://127.0.0.1:8770/ defaults H4; check Logic 2 enabled and click Run. Inspect archive. Do not run until image approval. When H4 passes, Ctrl+C server; same installed image and local Python:
```powershell
.\.venv\Scripts\python.exe -I service/server.py --port COM4 --layout legacy --rate 2000000 --batch --cases 0 1 2 3 4 5 6
```
Archives in runs/*.zip. Preserve original SAL, CSV, full/partial UART bytes, source revision, ELF, HEX, map, listing, compiler and reports. Fail/incomplete cases stop series. H6b quiet capture requires start at zero and end >=2.5 seconds, not a single CSV row. MCU-only pass is separate. CSV edge ordering is not calibrated timing or cycle-accuracy claim. The first manual experiment and the seven automated tests are planned, not performed.

## 5. Status and limitations
Source candidate only. AVR-GCC compilation, actual machine-listing gate, Python self-tests, PowerShell execution and physical acceptance are not yet confirmed on the Windows stand. WEB JS parses, not browser acceptance. GCC prologue/epilogue and branch paths require manual review before flash, including source mask before SEI, safe nesting, CLI before restore, bounded stack. H6-R2 is separate and existing firmware unchanged.
