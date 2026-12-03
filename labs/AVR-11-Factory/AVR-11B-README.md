# AVR-11B — InfoBlink + AVR-11A launcher

Status: candidate application; Arduino compile and board tests pending. AVR-11A programmer and pure Urboot image unchanged.

## InfoBlink

Open `firmware/InfoBlink/InfoBlink.ino` in Arduino IDE with MiniCore 3.1.3. Select ATmega328 / 328PB, External 16 MHz, Yes (UART0), baud 115200, EEPROM retained, BOD 2.7 V, select actual COM port. Standard Upload through USB-UART, not Upload Using Programmer; do not burn the bootloader again. Disconnect USBasp first; one power source. Compile and upload with verbose logs enabled. Open Serial Monitor 115200 with newline ending. INFO repeats the passport; PE repeats passive input sampling; HELP lists commands. Visual LED and UART RX/TX tests are independent. Compare live UID with AVRDUDE ISP UID. Port E never actively driven, internal pull-ups switched off after scan. The board hint is not routing proof.

Actual measurements: signature, UID, fuse/lock, boot CRC32, raw reset vector, EEPROM non-FF byte count, four PE input levels with/without pull-ups. CRC32 4422E520 was computed from the exact 384 B boot section of archived reference and is an identity check, not a cryptographic signature. Pin map and capacities are device reference values, not functional tests. Additional interfaces not activated.

Sources:
- https://onlinedocs.microchip.com/oxy/GUID-CBDC1838-0100-4F26-A45A-134958193C3B-en-US-4/GUID-6D4BB10B-985D-4E72-B3CE-B759DD89B4FA.html
- https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-86A5E9C7-7954-46AE-A60F-6FF502A8DFBB.html
- https://github.com/MCUdude/MiniCore/blob/v3.1.3/avr/variants/pb-variant/pins_arduino.h
- [AVR-11A hardware results](AVR-11A-RESULTS.md)

## Local launcher

Place Start-AVR11A.cmd, start_avr11a.py, urboot-only.html, and bin/urboot-only.bin in the same AVR-11A directory layout. Double-click Start-AVR11A.cmd. Python 3.8+ only, no pip packages. Checks exact image length and SHA-256; listens on 127.0.0.1, tries 8767 through 8777, serves only the programmer page and boot image. Opens Chrome or Edge when detected; otherwise default browser. Keep window open, Ctrl+C to stop. If port changes, WebUSB may ask for permission again. No automatic hardware permission, erase or write. The browser's USBasp selection and explicit erase confirmation remain mandatory. No change to hardware-tested HTML.
