# ISP (In-System Programming) — Architecture and Principles of In-System Microcontroller Programming

*KONTAKTS engineering and education series. Arduino Nano and the AVR architecture. Edition 1.0, 1 December 2026.*

**DOI:** [10.5281/zenodo.24698554](https://doi.org/10.5281/zenodo.24698554)

**Abstract.** This article explains how a microcontroller is programmed while installed in an electronic device: from electrical connections and entry through RESET to the ISP protocol, Flash organization, Fuse Bits and interactions with bootloaders. The practical examples concern the classic Arduino Nano with the ATmega328P and compatible boards with the ATmega328PB.

## 1. What is ISP?

**ISP (In-System Programming)** is a technology for programming integrated circuits directly within an electronic device, without removing them from the circuit.

In a traditional manufacturing workflow, a microcontroller can be programmed separately and then mounted on a printed circuit board. In-system programming makes it possible to reverse the order: assemble the device first, then load the firmware through a designated interface.

ISP makes it possible to:

- program the microcontroller after assembly;
- update and recover firmware;
- install and replace bootloaders;
- change hardware configuration;
- diagnose electronic devices;
- automate programming in volume production.

ISP is a general technological concept. The specific electrical interface and protocol depend on the microcontroller architecture. This article addresses classical serial ISP in the AVR family.

## 2. Where does the programming mechanism reside?

A microcontroller combines a CPU core, Flash program memory, SRAM, nonvolatile EEPROM, configuration memory, peripherals and hardware programming logic.

ISP is part of the microcontroller's hardware architecture. It does not require an application, Arduino Core or a bootloader. Even a device with completely erased Flash may remain accessible through ISP, provided its power supply, clock and configuration permit such access.

This is the fundamental distinction between ISP and programming through a software bootloader.

## 3. Architecture of the programming system

Consider programming an Arduino Nano using USBasp.

```text
[Computer: AVRDUDE / AVRDUDESS]
                 |
                USB
                 |
              [USBasp]
                 |
      MOSI, MISO, SCK, RESET
                 |
      [AVR: hardware ISP logic]
                 |
    +-- Flash          +-- EEPROM
    +-- Fuse Bits      +-- Lock Bits
    +-- Signature
```

| Component | Purpose |
|---|---|
| Arduino IDE, Microchip Studio | Application development and building |
| AVR-GCC | Source code compilation |
| Intel HEX | Addressed representation of the firmware image |
| AVRDUDE | Control of the programming process |
| AVRDUDESS | Graphical interface for AVRDUDE |
| USBasp | Conversion of host commands into ISP signals |
| ISP | Hardware programming interface |
| AVR | Device being programmed |

ISP is neither a programmer nor a computer application. It is the mechanism for accessing the microcontroller. The compiler produces machine code, while the programmer delivers it to device memory.

## 4. The physical ISP interface

In the ATmega328P and ATmega328PB, serial in-system programming uses three SPI signal lines and RESET control. Together with power or a target voltage reference and a common ground, six electrical connections are required [1–3].

| Signal | Direction | Purpose |
|---|---|---|
| MOSI | Programmer → AVR | Commands and data |
| MISO | AVR → programmer | Returned data |
| SCK | Programmer → AVR | Clock signal |
| RESET | Programmer → AVR | Programming mode control |
| VCC | Circuit dependent | Power or target voltage reference |
| GND | Common | Common reference potential |

| Signal | AVR pin | Classic Arduino Nano |
|---|---|---|
| MOSI | PB3 | D11 |
| MISO | PB4 | D12 |
| SCK | PB5 | D13 |
| RESET | PC6/RESET | RESET |
| VCC | VCC | 5V |
| GND | GND | GND |

For ATmega328PB-compatible boards, verify the actual PCB routing. The second SPI peripheral on the ATmega328PB does not change the pins used for classical ISP.

### Standard six-pin ICSP connector

```text
         ICSP
     +-------------+
   1 | MISO   VCC  | 2
   3 | SCK    MOSI | 4
   5 | RESET  GND  | 6
     +-------------+
```

This is the logical pin numbering, not the physical connector orientation on every board. Locate the pin 1 marking and consult the board documentation. ICSP stands for In-Circuit Serial Programming. The ten-pin USBasp connector uses a different pinout; use a suitable adapter. Arduino documentation may also use COPI and CIPO instead of MOSI and MISO, respectively.

## 5. The role of RESET

During normal operation, the microcontroller executes an application from Flash. MOSI, MISO and SCK can serve as application SPI signals or as ordinary GPIO.

To enter serial programming, the programmer holds RESET low and performs the documented entry sequence. Application execution stops, and the hardware programming logic takes control of the interface.

The sequence for these AVR devices is as follows [1, 2]:

1. Ensure correct power, clocking and initial RESET and SCK levels. If SCK is not guaranteed to be low at power-up, apply the documented RESET pulse after setting SCK low.
2. After entering the reset state, observe the required delay (at least 20 ms for the described power-up sequence).
3. Send Programming Enable and check the synchronization response.
4. Perform permitted read, erase, write and verification operations.
5. Release RESET after the operations finish to allow normal startup.

Classical ISP is not programming performed concurrently with application execution. Normal target operation is suspended during programming. The external circuit must tolerate the reset state safely.

## 6. The AVR programming protocol

ISP has its own hardware interface commands. These are not CPU instructions executed from Flash. The programming-enable command is an example:

```text
MOSI: AC 53 00 00
MISO: -- -- 53 --
```

When correctly synchronized, the AVR returns `53` during transmission of the third byte. All four bytes must be transmitted; if the expected response is absent, repeat the documented entry procedure [1, 2].

| Operation | Command prefix, HEX | Purpose |
|---|---|---|
| Programming Enable | AC 53 | Enable programming |
| Read Signature | 30 00 | Read a signature byte |
| Read Flash Low Byte | 20 | Read the low byte of a word |
| Read Flash High Byte | 28 | Read the high byte of a word |
| Load Page Low Byte | 40 00 | Load a low byte into the buffer |
| Load Page High Byte | 48 00 | Load a high byte into the buffer |
| Write Flash Page | 4C | Program a Flash page |
| Read EEPROM | A0 | Read EEPROM |
| Write EEPROM | C0 | Write an EEPROM byte |
| Poll RDY/BSY | F0 | Check device readiness |
| Chip Erase | AC 80 | Erase the device |

The table lists prefixes, not complete commands. The full four-byte format includes address fields, data and control values. For example, Programming Enable and Chip Erase share the same first byte but use different second bytes. Consult the instruction table for the specific device.

## 7. Microcontroller identification

One of the first operations is reading the three device signature bytes.

| Microcontroller | Signature (HEX) |
|---|---|
| ATmega328 | 1E 95 14 |
| ATmega328P | 1E 95 0F |
| ATmega328PB | 1E 95 16 |

Despite their architectural similarities, these microcontrollers must not automatically be treated as identical. Their peripherals, registers, interrupt vector tables, configuration bits and development-tool support may differ.

Correct identification must precede any write operation. The signature identifies the microcontroller type; it does not prove that the entire memory is functional or that the application is correct.

## 8. Organization of programmable memory

| ATmega328P/PB memory | Capacity |
|---|---:|
| Flash | 32,768 bytes |
| SRAM | 2,048 bytes |
| EEPROM | 1,024 bytes |

Classical ISP provides access to Flash, EEPROM, configuration and protection memory, identification data and certain calibration data. SRAM is not an ordinary addressable memory region of classical ISP.

### Flash page organization

Flash contains 256 pages of 128 bytes, or 64 sixteen-bit words per page [1, 2].

```text
Flash: 32768 bytes (0x8000)

0x0000  +-------------------+
        | Page 0: 128 bytes |
0x0080  +-------------------+
        | Page 1: 128 bytes |
0x0100  +-------------------+
        | Page 2: 128 bytes |
        +-------------------+
        | ...               |
0x7F80  +-------------------+
        | Page 255          |
0x7FFF  +-------------------+
```

During Flash programming, data is loaded into an internal page buffer. For each word, the low byte is loaded before the high byte. Write Flash Page initiates the transfer of the buffer into nonvolatile memory. Wait for device readiness before the next operation.

Flash addresses in serial programming commands refer to 16-bit words, whereas Intel HEX generally uses byte addresses. For example, byte address `0x0100` corresponds to word address `0x0080`. The programming software performs this conversion.

## 9. Why Flash must be erased

During ordinary NOR Flash programming, a bit can transition from 1 to 0. Returning from 0 to 1 requires erasing the corresponding area. Erased memory contains `FF` bytes.

With classical ISP on these AVR devices, Chip Erase is normally performed before completely rewriting Flash. The operation removes both the application and any bootloader stored in Flash. EEPROM is preserved if EESAVE is programmed; otherwise, it is erased as well. Lock Bits are reset, while Fuse Bits retain their configuration.

EEPROM differs from Flash: when writing individual bytes through serial programming, the necessary erase cycle is performed by hardware, so a preceding Chip Erase is unnecessary.

**Practical rule:** back up first, verify the backup, and only then perform an authorized write operation. If the bootloader must be retained, use its normal upload mechanism or prepare a correct complete image and verify its contents separately. The absence of bootloader data from an application HEX file does not guarantee that the existing bootloader will survive.

## 10. Fuse Bits and Lock Bits

### Fuse Bits

Configuration Fuse Bits determine hardware settings: clock source, initial clock division, startup time, Brown-out Detection, RESET function, availability of serial programming, boot area configuration and EEPROM preservation during erase.

Many classical AVR Fuse Bits use active-low semantics: `0` means programmed, `1` means unprogrammed. Interpretation depends on the particular bit and device. Do not copy values between boards without checking the documentation.

An incorrect configuration change, such as selecting an unavailable clock source or disabling RESET, can make ordinary ISP inaccessible. Change Fuse Bits only after understanding their purpose. Not every fuse can be modified through the same interface: notably, SPIEN cannot be changed in serial programming mode on these AVR devices.

### Lock Bits

Lock Bits restrict memory reading and programming, including certain access restrictions between application and boot areas. ISP is not a mechanism for bypassing this protection. Removing some locks requires Chip Erase, which can destroy data. Restore Lock Bits after writing and verifying memory.

## 11. ISP and bootloaders — two different mechanisms

The classic Nano is normally uploaded through USB, but USB connects to the AVR through a USB–UART bridge. In this case, a software bootloader, such as Optiboot or Urboot, writes the application using Flash self-programming.

```text
UART: PC -> USB-UART -> bootloader -> Flash
 ISP: PC -> USBasp   -> ISP logic  -> memory
```

| Capability | UART bootloader | ISP |
|---|---|---|
| Requires a working bootloader | Yes | No |
| Application programming | Yes | Yes |
| Install a bootloader on an erased AVR | No | Yes |
| Modify Fuse Bits | Generally no | Yes, with restrictions |
| Recovery from a damaged bootloader | No | Yes, if ISP is available |
| Read the entire Flash | Implementation dependent | If protection permits |
| Ordinary Arduino development | Convenient | Possible |

Both mechanisms can be used on the same board. ISP provides lower-level access but requires greater care. Bootloaders may differ in the organization of their boot areas and in their handling of the RESET vector; an image prepared for one bootloader is not necessarily suitable for another.

## 12. ISP clock frequency

Distinguish between the effective AVR core clock and the SCK frequency of the serial programming interface. SCK is generated by the programmer, but the target microcontroller must have a valid operating clock.

The ATmega328P/PB documentation specifies the duration of each SCK high and low interval: at core frequencies below 12 MHz, more than two CPU cycles; at 12 MHz and above, at least three CPU cycles [1, 2]. For a symmetrical SCK signal, these imply a guideline below `f_CPU/4` or no greater than `f_CPU/6`, respectively. These are clock timing constraints, not guarantees of successful communication at the limit.

| Effective AVR clock | Theoretical SCK guideline | Conservative starting point |
|---:|---:|---:|
| 16 MHz | ≤ 2.67 MHz | 125 kHz |
| 8 MHz | < 2 MHz | 125 kHz |
| 1 MHz | < 250 kHz | 50 kHz |
| 128 kHz | < 32 kHz | 8 kHz |

Account for CKDIV8, the actual clock configuration, signal quality and speeds supported by the programmer. USBasp may support Slow SCK or speed configuration through AVRDUDE `-B`, depending on its firmware. For example, `-B 20` requests a 20 µs period, nominally 50 kHz, if supported by the programmer [4, 5].

## 13. Practical use of ISP

For the Arduino Nano, you need a USBasp, a suitable cable or ICSP adapter, a compatible Windows driver and AVRDUDE. If required, install WinUSB using Zadig for the relevant USBasp device only. A working installed driver does not need to be replaced.

Check power, connector orientation, common ground and the absence of power-supply conflicts. Connect the board with power disconnected. Use the programmer profile supported by your AVRDUDE version. In our USBasp-compatible configuration with AVRDUDE 8.3, the profile was `usbasp-clone`. Standard USBasp devices may use `usbasp`.

### Checking the ATmega328P and ATmega328PB

```powershell
avrdude -c usbasp-clone -p m328p -P usb -n -v
avrdude -c usbasp-clone -p m328pb -P usb -n -v
```

Run only the command corresponding to the microcontroller actually connected. The expected signatures are `1E 95 0F` and `1E 95 16`, respectively. Do not use `-F` to override a mismatch.

| Option | Purpose |
|---|---|
| `-c` | Programmer profile |
| `-p` | Microcontroller type |
| `-P` | Port or connection interface |
| `-n` | Suppress ordinary write operations |
| `-v` | Verbose output |
| `-A` | Do not trim trailing FF bytes when reading Flash |
| `-U` | Memory operation: read, write or verify |

### Backup and verification

Run these commands from a new, empty directory. The example uses the ATmega328P; for the ATmega328PB, replace `m328p` with `m328pb`.

```powershell
# Flash, complete binary image
avrdude -c usbasp-clone -p m328p -P usb -n -A `
    -U flash:r:flash.bin:r

# EEPROM
avrdude -c usbasp-clone -p m328p -P usb -n -A `
    -U eeprom:r:eeprom.bin:r

# Configuration and signature, separate files
avrdude -c usbasp-clone -p m328p -P usb -n `
    -U lfuse:r:lfuse.bin:r -U hfuse:r:hfuse.bin:r `
    -U efuse:r:efuse.bin:r -U lock:r:lock.bin:r `
    -U signature:r:signature.bin:r

# Compare memory against the saved copies
avrdude -c usbasp-clone -p m328p -P usb -n -A `
    -U flash:v:flash.bin:r -U eeprom:v:eeprom.bin:r
```

In `flash:r:flash.bin:r`, the first `r` means read and the last specifies raw binary format. For full accessible memory, expect 32,768 bytes of Flash, 1,024 bytes of EEPROM, one byte for each fuse/lock value and three signature bytes. Check the sizes, AVRDUDE messages and absence of errors. Lock Bits may prevent reading; in such a case the backup cannot be treated as reliable.

These commands contain no write or erase operations. The `-n` option is not a substitute for checking the intended actions: do not add `-e`, `w` operations or terminal-mode write commands. For installation and write procedures, consult the separate [USBasp guide](../docs/USBasp.md).

## 14. Designing devices that support ISP

In-system programming should be considered during PCB design:

- provide access to ISP and mark pin 1 and ground;
- allow the programmer to control RESET;
- ensure compatible supply voltages and logic levels;
- avoid output contention on MOSI, MISO and SCK;
- provide a valid clock and a safe load state during RESET;
- make it possible to disconnect external SPI devices or place them in a high-impedance state.

A 3.3/5 V switch on a USBasp does not necessarily provide full logic-level translation. Do not combine power supplies without analyzing the circuit. Production devices may use pads for spring-loaded contacts (pogo pins) instead of a connector.

## 15. Limitations of ISP

ISP communication may fail because of an unsuitable clock source, disabled SPIEN or RESET, active debugWIRE, incorrect power, contention with external devices or a damaged microcontroller.

Start troubleshooting by checking connections, power, the programmer identifier and a lower SCK speed. If the configuration requires an unavailable external clock, restore valid clocking. Some fuse configurations require a special debugWIRE disable procedure or high-voltage programming; check the device and board documentation to establish whether the recovery method is compatible.

Classical ISP is not a single-step debugging interface. It does not provide standard facilities for setting breakpoints, inspecting the registers of a running program or stepping through instructions.

## 16. ISP in other architectures

In-system programming is not limited to AVR. Different architectures offer different interfaces, including combined programming and debugging interfaces or built-in bootloaders.

| Interface or mechanism | Typical application |
|---|---|
| SPI ISP | Classical AVR |
| UPDI | Modern AVR families |
| TPI | Some ATtiny devices |
| SWD | ARM Cortex-M |
| JTAG | Microcontrollers, processors, FPGAs |
| ICSP | PIC microcontrollers |
| ROM Bootloader | Devices with a factory bootloader |

These interfaces differ electrically and in their protocols; unlike classical hardware ISP, a ROM Bootloader is a software mechanism. What they have in common is the ability to access a chip while it remains installed in a device.

## Conclusion

ISP is an essential tool in microcontroller engineering. It enables the transition from simply using a ready-made software platform to understanding machine code generation, hardware configuration and nonvolatile memory management.

The Arduino Nano provides a particularly clear example of the difference between programming through a bootloader and direct hardware programming.

**Arduino IDE is a development tool. USBasp is a programmer. ISP is the hardware mechanism for accessing the programmable device.** Understanding these distinct layers is fundamental to professional embedded systems development.

## Technical documentation

1. Microchip. [ATmega328P — product documentation](https://www.microchip.com/en-us/product/atmega328p), Memory Programming / Serial Downloading.
2. Microchip. [ATmega328PB — Memory Programming](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/index.html), sections 32.6, 32.9–32.9.4.
3. Arduino. [Arduino Nano — official documentation and pinout](https://docs.arduino.cc/hardware/nano/).
4. Thomas Fischl. [USBasp — USB programmer for AVR microcontrollers](https://www.fischl.de/usbasp/).
5. AVRDUDE. [Version 8.3 manual — command-line options](https://avrdudes.github.io/avrdude/8.3/avrdude_4.html).
6. [Zadig — Windows USB driver installation](https://zadig.akeo.ie/).
7. Microchip. [AVR Programming Interfaces](https://developerhelp.microchip.com/xwiki/bin/view/products/mcu-mpu/8-bit-avr/structure/programming-interfaces/).
8. KONTAKTS. [Arduino Nano practical course](https://github.com/AIDevelopersMonster/Arduino-Nano).
