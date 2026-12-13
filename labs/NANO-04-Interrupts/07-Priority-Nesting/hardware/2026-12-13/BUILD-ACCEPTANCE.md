# NANO-04.7H — приёмка сборки (13.12.2026)

**BUILD_REVIEW_PASS; аппаратные испытания ещё не проводились.** Допуск к запланированным аппаратным опытам только после завершения или отдельного явного разрешения H6-R2. Никаких записей MCU при данной сборке.

- Ревизия исходников: `3ac7ba1d7a0a10c659f890af133acb57661e1079`.
- Исходный операторский архив: BUILD-20261213-132214558.zip, 128832 bytes, SHA-256 `cd33304f7c2de8f7d2fd584d5ca8464b2bfe1b52da1ef55d1bc80edaf4f44159`. Оригинал сохраняет оператор. Локальный transcript с идентификаторами компьютера не публикуется.
- Toolchain: AVR-GCC 15.1.0, AVR_8_bit_GNU_Toolchain_4.0.0_52; PowerShell 7.6.11.
- HEX SHA-256 `26ea01a68fc0717f73482294cad443c1a1a6405af59b8baa104c805d2e3b7dd6`; 3408 bytes, addresses 0x0000–0x0D4F, boundary 0x7E80. ELF text=3268, data=140, bss=64. ELF load image equals Intel HEX byte-for-byte; all 7 artifact digests match. ZIP CRC PASS.
- Independently re-executed the archived Python service --self-test: 33/33 PASS (synthetic only); archived verify_build.py: parser self-tests 2/2 and build gate PASS. Source Git blob identities match previously verified repository blobs (monitor.c 36800ee46a7f1195fae49ba0fdebbd6bb220500a; probe.S e793fbb34d3f035616563c56d98f45fccf7ac5bf; verify_build.py a5b8ecfd30f2345da58f1098276ae547e8daabba; server.py c9b886ab51115da07194f1e100a078fa62ed48a7; requirements c8fd59b5171f78d97c0f903862621fe681e80444; web f5185384641b03023926f0fd2418d6adab6fdde3).

## Full machine-code review
The original verifier stops linear scanning at RETI and does not count out-of-line branch blocks. Additional inspection follows all conditional branches, AVR skip instructions and RJMP within each complete linked function range. All reachable instructions matched the archived HEX in the ISR regions. No calls, unmatched stack operations, out-of-range branches, journal stores with I enabled, or unsafe SEI/exit states were found in this static review. This is not exhaustive proof of all hardware/peripheral states.

| ISR | Byte range [start,end) | Reachable instructions | SEI | CLI | RETI | PUSH/POP |
|---|---|---:|---|---|---|---|
| A vector 7 | 0x024C–0x038C | 135 | 0x02C0 | 0x02CA | 0x02FE | 9/9 |
| B vector 11 | 0x038C–0x04CC | 135 | 0x0400 | 0x040A | 0x043E | 9/9 |
| C vector 14 | 0x04CC–0x0602 | 131 | none | 0x0540 | 0x0572 | 9/9 |

Each saves original r0, SREG, r1, r18, r19, r24, r25, r30, r31; reverse restore. A masks TIMSK2 and stops TCCR2B at 0x0262/0x0266, B masks TIMSK1 and stops TCCR1B at 0x03A2/0x03A6, C masks TIMSK0 and stops TCCR0B at 0x04E2/0x04E6. A/B conditional SEI only after own mask/stop and entry trace. Exit trace after CLI. r1 cleared after MUL. No additional stack pushes in out-of-line code. 2-byte PC + 9 software bytes = 11 bytes incremental stack per interrupt, 22 for two active ISR frames; excludes foreground frames. Journal 8 entries x 7 bytes, bounded. Static SRAM 204 bytes.

H7 at 0x0602: SEI; 0x0604 SBI 0x1E,0; 0x0606 SBI 0x1E,1; 0x0608 CLI; 0x060A RET. Expected GPIOR0 1 for A, 3 for B. Not a measurement of one-cycle discrepancy.

## Next gate
Retain currently flashed H6 until H6-R2 completion or explicit release. After release use pinned launcher and same source revision with -Port COM4 -H6R2Complete -Upload -Run -ExpectedHexSHA256 26EA01A68FC0717F73482294CAD443C1A1A6405AF59B8BAA104C805D2E3B7DD6. The switch is operator declaration, not automatic detection. H4 in WEB with Logic 2 capture, then CLI all seven. First real capture/serial/API/CSV acceptance remains open. Any changed HEX must receive a new review. No fuse, EEPROM or bootloader write.
