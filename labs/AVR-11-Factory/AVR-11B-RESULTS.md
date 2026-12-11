# AVR-11B — preliminary Port E observation, 2026-12-03

Видео AVR-11B-2 (ссылка предоставлена автором 11.12.2026): [Прошиваем Urboot + InfoBlink через USBasp — полный образ Flash Arduino Nano ATmega328PB](https://youtu.be/1d9NZfH8Ivs). Видеозапись дополняет протокол, не заменяя первичные артефакты испытаний.

Operator supplied the InfoBlink UART output below and confirmed that PE0 and PE1 are separately exposed on this board.

```text
PIN  INPUT (HIGH samples)  INPUT_PULLUP (HIGH samples)
PE0  HIGH(16/16)  HIGH(16/16)
PE1  HIGH(16/16)  HIGH(16/16)
PE2  HIGH(16/16)  HIGH(16/16)
PE3  HIGH(16/16)  HIGH(16/16)
BOARD_HINT=EXTENDED_CANDIDATE
```

This is a successful passive read on the observed extended-layout board. The routing confirmation is the operator's observation, not an electrical continuity measurement. HIGH with pull-up does not prove a free pin. Active GPIO tests and a corresponding classic-layout test are pending. Full InfoBlink passport and independent Flash readback have not yet been supplied.

InfoBlink 1.2 simplifies presentation without changing the input-only sampling algorithm. It retains a warning about possible PE0/GND and PE1/VCC connections and the five-line startup heartbeat. Version 1.2 still requires a board test.


## 2026-12-03 — captured reference and WebUSB v0.2

Operator reports InfoBlink and AVR-11A CMD launcher working with both board variants. Raw logs for both variants not supplied. Captured full Flash from a working board using AVRDUDE ISP read-only. Reported serial number 50513239424D6901102D.

- Reference: bin/urboot-infoblink.bin, 32768 bytes.
- SHA-256: F80828324D92FB34726809FAB014B62E9B4E929AE1EE6CAF2AA5813468066E84.
- Boot-only SHA-256: 055163C1AD03C2CD10C31CA142F1B6E3A1F8EC23253850A23EFE32EDFA955A90.
- Both images retrieved from GitHub and independently hashed in software; boot regions identical.
- RESET 3F CF A3 04; relocated vector at 0x0064: 0C 94 A3 04.
- Application: 59 nonblank pages. Boot: 3 pages.
- Archive commit: ac53b360bec2458289da24fdea0b300aca8c8dc5.
- WebUSB v0.2 commit: db711aff4a79df64c672fd2a59b35ce8d61ea773.
- Mock USBasp tests: 10 PASS with actual images and computed SHA-256: boot, application (RESET page last; no erase or boot writes), nonblank app, wrong boot, wrong signature, wrong fuses, corrupt write, short write, corrupt image, changed EEPROM.
- Start-AVR11B.cmd and start_avr11b.py published; launcher derived from AVR-11A, checks both images, loopback only, ports 8778–8788. Windows execution not yet tested.
- Hardware WebUSB v0.2 and application-only ISP mode remain pending. Only prepared FF D7 F5 FF boards supported; no fuse migration. Do not equate mock PASS with hardware PASS.

## WebUSB v0.3 — full image mode

Commit 54396b908400205af8478e457a2836aeacd60801. Primary full mode: one chip erase, blank check, 3 boot pages, 59 application pages (page zero last), full Flash verification and EEPROM/fuse comparison. Separate modes retained under collapsed details. 13 mock tests PASS using exact archived bytes and an equality-based hash oracle; deployed WebCrypto SHA-256 unchanged. Test harness EEPROM corruption injection corrected to persistent corruption before final pass. Hardware tests pending for all v0.3 modes. No fuse migration; prepared FF D7 F5 FF only. Existing AVR-11B launcher unchanged.

## WebUSB v0.4 — independent HTML pages

- avr11b.html: full Urboot + InfoBlink only.
- avr11b-separate.html: boot-only and application-only only.
- Start-AVR11B.cmd: full page; Start-AVR11B-Separate.cmd: separate page. Both use start_avr11b.py and the unchanged archived images.
- v0.3 preserved in commit 54396b908400205af8478e457a2836aeacd60801.
- 24 automated mock checks PASS, including actual UI-script clicks with a simulated DOM and WebUSB, disallowed modes, reference byte equality, write order, failure paths and confirmation reset. Real browser uses unchanged WebCrypto SHA-256; tests inject byte-equality oracle.
- Windows launch and hardware tests pending. Prepared FF D7 F5 FF boards only. Use one programmer window at a time.


## Independent ISP readback — operator log

The supplied PowerShell transcript shows downloading the v0.2 files from commit 136318ec3e6631e014906de91226c7ac0a1919a3, then reading the entire Flash via AVRDUDE and USBasp:

```powershell
avrdude -c usbasp-clone -p m328pb -n -A -U flash:r:avr11b-readback.bin:r
Get-FileHash .\urboot-infoblink.bin, .\avr11b-readback.bin -Algorithm SHA256
```

```text
Reading | ################################################## | 100% 6.74 s
Writing 32768 bytes to output file avr11b-readback.bin
Avrdude done. Thank you.

SHA256 F80828324D92FB34726809FAB014B62E9B4E929AE1EE6CAF2AA5813468066E84
SHA256 F80828324D92FB34726809FAB014B62E9B4E929AE1EE6CAF2AA5813468066E84
```

**Independent full Flash readback: PASS (matching SHA-256).** The supplied transcript alone does not establish which operation wrote the image or provide the WebUSB programming journal. The readback occurred before downloading v0.3 and v0.4. Subsequent download of the five v0.4 files (commit 8447f2f2862fa3eb3f79cb1238a6df1c5e16b79a) completed without reported errors. Hardware tests of v0.4 and its CMD launchers remain pending.
