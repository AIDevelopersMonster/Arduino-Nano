# H0.1 — operator terminal record, 11.12.2026

**PREFLIGHT_PASS: 89/89 (reported by operator terminal).** Primary result ZIP `20261211-103416334.zip` has not been independently inspected in this turn. No H1 acceptance yet.

- Source H0: `a7e943624c47c69b6f4b8a85017c1646d1bc923c`; installer revision `c95b5a76a4e12f9bddc4d0565c46ae27536b30b7`.
- pyserial 3.5 loaded by temporary PYTHONPATH pointing to existing AVR Peripheral Lab logic2 .deps; no installation into Saleae virtual environment.
- AVRDUDE 8.3, urclock, COM4, 115200 baud. Signature 1E 95 16. Input image 4278 bytes; bootloader page preparation 4480 bytes; 4480 bytes verified. No reported fuse or EEPROM writes.
- UART monitor identity and 89 checks passed. PD23 observed 00 → 04 → 0C → 08 → 00 with I=0 and PCICR/PCIFR/PCMSK2=0. CFG and PCIE under CLI passed. STOP_FINAL PD23=0C, PCICR=PCIFR=0, count=0. Inputs return high with pull-ups after outputs released.
- This is wiring/configuration preflight, not PCINT ISR verification. Next H1, separate Logic 2 capture.

The public installer still assumes a specific accepted ZIP and pre-existing dependencies; portability deferred at author's direction. Do not claim fresh-PC reproduction.
