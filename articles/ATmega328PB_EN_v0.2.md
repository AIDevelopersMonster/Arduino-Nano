# ATmega328PB: Architecture, Memory Organization, and Hardware Peripherals of an 8-Bit AVR

**Engineering and educational article • KONTAKTS / Arduino Nano series**

A. A. Malachevsky — Independent researcher  
ORCID: [0009-0008-6009-3196](https://orcid.org/0009-0008-6009-3196)  
Revision 0.2 · December 2, 2026 · English version  
DOI: [https://doi.org/10.5281/zenodo.24746544](https://doi.org/10.5281/zenodo.24746544)  
AVR video lecture: [https://youtu.be/02j07lSs8nQ](https://youtu.be/02j07lSs8nQ)  
AVR-09 laboratory video: [https://youtu.be/9TX7789VWbs](https://youtu.be/9TX7789VWbs)

## Abstract

The Microchip ATmega328PB microcontroller is examined as a self-contained computing system rather than merely a component of the Arduino Nano board. The article describes the AVR architecture, address spaces, register model, instruction execution, clocking, reset, and interrupt mechanisms. Its hardware peripherals are systematically reviewed: digital ports, timers, USART, SPI, TWI, the analog-to-digital converter, analog comparator, and capacitive touch controller. Particular attention is paid to differences from the ATmega328P and conflicts between alternate pin functions. Laboratory AVR-09 illustrates the relationship between C source code, register configuration, the machine-code image, and operation of a physical microcontroller. In this expanded revision, the internal processor and peripheral datapaths are examined as a collection of registers, buses, combinational circuits, and hardware state machines; bit widths, instruction formats, and calculated timing diagrams are provided. Datasheet specifications, educational functional models, calculated values, and observations on a particular device are distinguished. The material is intended for studying embedded computing systems and moving from Arduino library-based programming to direct hardware control.

**Keywords:** ATmega328PB, AVR, RISC, Harvard architecture, datapath, Flash, SRAM, EEPROM, GPIO, timer, USART, SPI, TWI, ISP, Urboot, embedded C, reproducibility.

**Scope.** The block diagrams below are author-developed functional models based on Microchip documentation, not reconstructed RTL, transistor-level circuits, or the physical layout of the ATmega328PB. Architectural register widths, instruction semantics, and externally relevant timing parameters are documented; the precise number of physical buses, multiplexer implementations, storage-cell types, and internal control pulses are not reconstructed. New examples are intended for future laboratories and do not imply that the corresponding blocks have already been tested on hardware.

## 1. The microcontroller as a computing system

Arduino Nano is the name of a board, whereas ATmega328PB is the name of the chip. The board contains power circuitry, a clock source, connectors, and, in common implementations, a USB-to-UART bridge. The ATmega328PB itself has no integrated USB controller. Serial communication with a computer on such a board passes through a separate chip. The bootloader, Arduino Core, and user application are software rather than part of the hardware architecture.

This distinction allows the device to be studied at several levels: physical pins and electrical constraints; registers and hardware state machines; machine instructions; the compiler and loading of the executable image. Correct operation at one level does not automatically establish correctness at the others. Successful compilation, for example, does not mean that a peripheral is connected to the appropriate pins.

The ATmega328PB maintains architectural continuity with the ATmega328P while adding resources important to autonomous controllers: additional serial interfaces, two 16-bit timers, and Port E. This is neither an increase in the main memory capacity nor a transition to a wider CPU core. The manufacturer explicitly warns that the PB cannot be regarded as an unconditional pin-compatible replacement for the P [1–3].

### 1.1. Main specifications

| Parameter | ATmega328PB |
|---|---|
| Processor | 8-bit AVR RISC; 32 working registers; 131 instructions; two-cycle multiplier |
| Clock frequency | Up to 20 MHz subject to supply voltage and temperature conditions |
| Program memory | 32 KiB Flash (16,384 words), 256 pages of 128 bytes |
| Working memory | 2 KiB SRAM |
| Nonvolatile data | 1 KiB EEPROM |
| Digital lines | Up to 27 GPIOs, including pins with system functions |
| Timers | TC0, TC2: 8-bit; TC1, TC3, TC4: 16-bit |
| PWM | 10 hardware channels; not all simultaneously available on independent pins |
| Interfaces | USART0/1, SPI0/1, TWI0/1 |
| Analog blocks | One 10-bit ADC with eight external inputs; comparator; PTC |
| System supervision | Watchdog, POR, BOD, CFD, sleep modes |
| Programming and debugging | ISP, parallel programming, Flash self-programming; debugWIRE |
| Packages | 32-pin TQFP and QFN/MLF |
| Device signature | `1E 95 16` |

*Table 1. Chip specifications compiled from [1], [2], [4]. Not a specification of a particular Nano board.*

## 2. AVR CPU architecture

### 2.1. Harvard organization and pipelining

In a Harvard architecture, instruction memory and the data address space are distinct. The program counter (PC) points to a program word, whereas load and store operations use another address space. The core can fetch the next instruction while executing the preceding one. Together with a register-based ALU, this accounts for high throughput relative to the clock frequency.

Most instructions occupy one 16-bit word; two-word instructions also exist. Not every instruction executes in one cycle: branches, memory accesses, and subroutine calls, for example, may require several cycles. Thus, "up to 20 MIPS" at 20 MHz is a peak rate for a suitable instruction sequence, not guaranteed performance for every program [1, Chs. 9, 36].

```text
          PC (14-bit word address) ──→ Flash (16K × 16)
                 ↑                           │ 16 bits
                 │                           ↓
      +------------------+        +---------------------+
      | Next address:    |←-------| Instruction register|
      | PC+1/2, branch,  |        | / decode / control  |
      | reset, IRQ, RET  |        +----------+----------+
      +------------------+                   │ control
                                             ↓
           +--------------------------+   +---------+
           | R0...R31; X, Y, Z        |↔──| ALU     |──→ SREG
           | 2 operands / result      |   | 8 bits  |
           +-------------+------------+   +---------+
                         ↕
      ══════════════ Data (8 bits) ════════════════════
            ↕             ↕                ↕
          SRAM        I/O registers    EEPROM control
          2 KiB       and peripherals      ↕
             ↑        GPIO, TC,        EEPROM 1 KiB
             │        USART, SPI,
      SP / address   TWI, ADC, PTC
      X/Y/Z / direct         ↕
                            Pins
```

*Figure 1. Functional organization of ATmega328PB based on [1, Fig. 9-1; 16]. Arrows indicate logical flows, not the exact number or physical routing of conductors. LPM/SPM, clocking, and interrupt paths are simplified and discussed below.*

### 2.2. Register file and arithmetic

Working registers R0–R31 are eight bits wide. The ALU performs addition, subtraction, logical operations, shifts, and comparisons. Register pairs form 16-bit pointers X = R27:R26, Y = R29:R28, and Z = R31:R30 (high:low). These are used for indirect addressing, array processing, and some program-memory operations.

The status register SREG contains C (carry), Z (zero), N (negative), V (signed overflow), S (N XOR V), H (half carry), T (bit storage), and I (global interrupt enable). These flags support conditional branches and multi-byte arithmetic without a separate wide ALU.

For example, adding two 16-bit numbers is implemented as two byte operations:

```asm
add r24, r22  ; low bytes, result and carry C
adc r25, r23  ; high bytes, including carry
```

If initially R25:R24 = 0x00FF and R23:R22 = 0x0001, ADD yields a low byte of 0x00 and C = 1; ADC yields a high byte of 0x01. The result is 0x0100. Thus, eight-bit architecture sets the natural operation width but does not prohibit calculations with 16-, 32-, or 64-bit integers. The cost is additional instructions, registers, and execution time. In AVR-09, for example, decimal conversion of a 32-bit counter requires division implemented in software.

### 2.3. From C to a machine instruction

In AVR-libc headers, the names `DDRB`, `PORTB`, and `PINB` represent accesses to hardware registers. The operation `DDRB |= _BV(DDB5)` configures PB5 as an output. With optimization, it may become an `SBI` instruction with I/O address `0x04` and bit 5. The actual result is established by disassembling the ELF, not by inspecting the C statement alone.

```c
DDRB  |= _BV(DDB5);    // PB5: output
PORTB |= _BV(PORTB5);  // PB5: high level
```

```asm
sbi 0x04, 5  ; DDRB, I/O address 0x04
sbi 0x05, 5  ; PORTB, I/O address 0x05
```

Both assembly instructions occupy one 16-bit word and take two cycles each. This is an educational illustration of the expected machine representation, not a separate disassembly result from AVR-09. For other registers, the compiler may use LD/ST, LDS/STS, IN/OUT, or a read-modify-write sequence. Not all peripheral registers are accessible with SBI/CBI.

### 2.4. Registers as hardware state-storage elements

Understanding the microcontroller at the digital-circuit level requires distinguishing combinational logic, whose output depends on present inputs, from sequential logic, whose output also depends on previously stored state. Functionally, one register bit can be represented as a D flip-flop with write enable: when WE is active, D is captured on the active clock edge; otherwise Q is retained. Eight such elements sharing an enable form an abstract eight-bit register. This is an educational model, not an assertion about the actual physical AVR storage cells.

| Block | Architectural width | Meaning of stored state |
|---|---:|---|
| R0–R31 | 32 × 8 bits | Operands, intermediate values, results |
| PC | 14-bit word address | 16,384 addressable Flash words |
| SREG | 8 bits | I, T, H, S, V, N, Z, C (bits 7 through 0) |
| SP (SPH:SPL) | 16-bit representation | Stack address in data space; valid SRAM ends at 0x08FF |
| X, Y, Z | 3 × 16 bits | R27:R26, R29:R28, R31:R30, not additional general-purpose registers |
| Instruction stream | 16 bits per word | Instruction occupies one or two words; internal buffer organization unspecified |
| Data path | 8 bits | Byte transfers between core and addressed devices |

*Table 2. Widths and roles of architectural blocks [1, Chs. 9–10; 16]. The 14-bit PC follows from program-memory capacity. No claim is made that all 16 SP bits are physically implemented.*

The register file is not simply 32 bytes of SRAM. The architecture allows two byte operands to be read and one result to be written in one cycle of a typical ALU operation; some operations have a 16-bit result or a 16-bit operand/result pair. Source and destination register numbers are encoded in the instruction. In the logical model, a five-bit register number selects one of 32 registers, and two read paths can independently select different operands [1, Sec. 9.4; 17].

```text
        Number d (5 bits)        Number r (5 bits)
                │                        │
                ↓                        ↓
         +-----------------------------------+
         |   R0...R31: 32 × 8 bits           |
         |  select A             select B    |
         +-----+---------------------+-------+
               │ A[7:0]              │ B[7:0]
               ↓                     ↓
            +---------------------------+ ← operation code
            | ALU: ADD, SUB, AND, ...   | ← C (for ADC)
            +------+--------------------+
                   │ R[7:0]        └──→ SREG (flags)
                   └──→ write R[d] when enabled
```

*Figure 2. Logical datapath of a two-operand instruction. The manufacturer does not disclose the physical implementation of the register-file ports or selection network.*

A full adder provides a model of one-bit addition: sum s = a XOR b XOR c_in, carry c_out = (a AND b) OR ((a XOR b) AND c_in). For a byte, combining bit positions yields the eight low result bits and the final carry. The AVR ALU supports addition architecturally, but the precise carry-acceleration mechanism in silicon is not established here. For ADD, H corresponds to carry from bit 3 to bit 4, C to carry out of bit 7, Z to a zero byte, N to the most significant result bit, V to signed overflow, and S = N XOR V. The CP comparison updates flags without writing the difference to a working register, allowing conditions to be checked without destroying operands. The multiplier operates on byte operands; MUL stores a 16-bit product in R1:R0. The need to preserve the compiler convention of a zero R1 when writing assembly is a property of the ABI, not of the ALU.

**Carry versus overflow.** For 0xFF + 1, the result is 0x00, C = 1, V = 0. For 0x7F + 1, the result is 0x80, C = 0, V = 1. The first event matters for multi-byte unsigned counting; the second for signed arithmetic.

### 2.5. Program counter, instruction register, and control unit

The PC specifies the address of the next instruction in units of 16-bit Flash words. In a functional model, the next-address selection block accepts one of several alternatives: ordinary PC advancement by the instruction length; a computed or absolute branch target; an interrupt or reset vector address; or a return address retrieved from the stack. For RJMP with signed 12-bit displacement k, the result is PC_next = PC + 1 + k within the program address space. A taken branch changes the fetch sequence and therefore requires an additional cycle compared with an ordinary one-cycle instruction.

The instruction register and decoder functionally divide the received word into an operation and operand fields. The decoder initiates register selection, ALU configuration, memory access, and updates of flags and PC. A two-word instruction requires processing the second word, such as the absolute address in LDS/STS. A fetch/decode register stage is visible in the manufacturer's block diagram, but the specific enable-signal circuits, microstates, and possible internal recoding are not published. This model must not be interpreted as a description of unknown microcode.

| Instruction | 16-bit word(s) | Flash bytes (low first) | Cycles |
|---|---|---|---:|
| `ldi r16,0x41` | `E401` | `01 E4` | 1 |
| `add r24,r22` | `0F86` | `86 0F` | 1 |
| `adc r25,r23` | `1F97` | `97 1F` | 1 |
| `sbi 0x05,5` | `9A2D` | `2D 9A` | 2 |
| `sts 0x00C6,r16` | `9300 00C6` | `00 93 C6 00` | 2 |
| `RJMP`, k = −3 words | `CFFD` | `FD CF` | 2 |

*Table 3. Calculated encodings from the AVR Instruction Set Manual [18] and instruction summary [1, Ch. 36]. In the last row −3 denotes field k, not the relative-address syntax of a particular assembler. These bytes were not extracted from the original AVR-09 ELF.*

Consider ADD: the pattern `0000 11rd dddd rrrr` encodes d and r, the working-register numbers. With d = 24, r = 22 it becomes `0000 1111 1000 0110` = 0x0F86. During execution, R24 and R22 are read, the ALU computes their sum, the result is stored in R24 at the end of the cycle, and affected SREG flags are updated. The following ADC uses the updated C. No SRAM access is needed to read these operands.

For `sbi 0x05,5`, the fields specify a five-bit I/O address and a three-bit bit number. The lowest 32 I/O addresses support SBI/CBI; IN/OUT cover 64 I/O addresses. UDR0 lies in the extended region at data address 0xC6, so an ordinary byte write uses STS or indirect ST rather than OUT/SBI. The difference in encoding follows from the addressing mechanism, not the register's purpose.

### 2.6. Pipeline and execution cycles

Harvard organization allows the next Flash word to be fetched while the preceding instruction is executed. The following calculated timing diagram shows three consecutive one-word, one-cycle instructions without branches. It describes architectural overlap, not the shape of internal electrical pulses [1, Sec. 9.6; 17].

```text
CPU cycle       1           2           3           4
Fetch          [ I0 ]      [ I1 ]      [ I2 ]       ...
Execute           —        [ I0 ]      [ I1 ]      [ I2 ]
                            ↓           ↓           ↓
                         result 0    result 1    result 2
```

*Figure 3. Educational timing diagram of pipeline filling and sequential execution.*

After the pipeline is filled, single-cycle operations have a throughput of one instruction per cycle. At 16 MHz, this means 62.5 ns per ADD/ADC and 125 ns per SBI or RJMP: nominal instruction times, excluding additional instructions, event waits, and interrupts. For BRNE on AVR, the not-taken case normally takes one cycle and the taken case two; CALL and RET generally take four cycles each on this core class. The number of C source lines cannot simply be multiplied by 62.5 ns: one statement may expand to several instructions, disappear during optimization, or invoke a library subroutine. Timing analysis requires disassembly and consideration of the actual execution path.

## 3. Memory organization

### 3.1. Three address spaces

| Space | Addresses | Purpose |
|---|---|---|
| Flash, bytes | `0x0000–0x7FFF` | Code, vectors, constants, bootloader |
| Flash, PC words | `0x0000–0x3FFF` | Instruction fetch and branches |
| EEPROM | `0x0000–0x03FF` | Nonvolatile user data |
| Data space | `0x0000–0x08FF` | Working registers, I/O, SRAM |

*Table 4. Addresses in different spaces must not be added or compared as if they were part of one flat map [1, Ch. 10; 4].*

Flash stores the program and retains it after power is removed. SRAM holds mutable data, the stack, buffers, and local objects. EEPROM is intended for parameters that must survive power removal, such as calibration data, settings, and counters of infrequent events. Flash and EEPROM have finite erase/write endurance: the datasheet summary specifies 10,000 and 100,000 cycles, respectively. EEPROM should not be used as a working counter updated on every iteration of the main loop.

The data-space map is organized as follows:

| Range | Size | Contents |
|---|---:|---|
| `0x0000–0x001F` | 32 B | R0–R31 |
| `0x0020–0x005F` | 64 B | Main I/O region |
| `0x0060–0x00FF` | 160 B | Extended I/O region, including reserved addresses |
| `0x0100–0x08FF` | 2048 B | Internal SRAM |

*Table 5. Data map based on [1, Fig. 10-2]. I/O and working registers do not reduce the specified 2048 bytes of SRAM.*

The first 64 I/O addresses support special IN/OUT addressing: I/O address `a` corresponds to data address `a + 0x20`. For PORTB these are `0x05` and `0x25`, respectively. Peripherals in the extended I/O region normally use instructions accessing data space. The same number can therefore denote different physical objects unless its address space is specified.

### 3.2. Stack and ELF sections

The stack grows toward lower SRAM addresses. It holds return addresses, saved registers, and automatic objects assigned memory by the compiler. Standard C startup code initializes the required state before calling `main()`.

When examining compilation results, it is useful to distinguish `.text` (executable code and usually some constants), `.data` (initialized mutable data: initial values in Flash and working values in SRAM), and `.bss` (zero-initialized at startup). Actual SRAM usage is not determined solely by `.data + .bss`: it also includes the stack, dynamic allocations if used, and other sections. The statement "data = 0, bss = 0" does not mean that the application uses no SRAM at all.

Classic AVR uses a distinct program-memory access model. Large immutable tables and strings may use `PROGMEM`, `PSTR()`, and `pgm_read_byte()` from AVR-libc. In the AVR-09 application, UART messages are stored in Flash and read one byte at a time. This reduces static SRAM usage but adds program-memory read instructions. When changing compilers, the actual placement of constants should be checked in the link map rather than inferred solely from `const` syntax [5].

### 3.3. Flash pages and boot section

Flash consists of 256 pages of 64 words (128 bytes). Erase and programming operations follow this page organization. A separate Boot Loader Section is selected by BOOTSZ; this is a logical boundary of the hardware self-programming mechanism, not an automatically determined bootloader file size. The fuse bits select 512, 1024, 2048, or 4096 bytes.

| BOOTSZ1:0 | Boot Section size | Start, byte address |
|---|---:|---|
| `11` | 512 B | `0x7E00` |
| `10` | 1024 B | `0x7C00` |
| `01` | 2048 B | `0x7800` |
| `00` | 4096 B | `0x7000` |

*Table 6. Conversion of word addresses in the Boot Size Configuration table [1, Ch. 31] into byte addresses.*

BOOTRST determines the hardware entry point after reset. With BOOTRST unprogrammed, execution starts at address 0; when programmed, it starts at the beginning of the selected Boot Section. A vector bootloader may instead use a software jump from address 0 to its code. The physical bootloader location, BOOTSZ, reset address, and maximum permissible application length therefore cannot generally be equated.

### 3.4. Internal buses, address decoding, and transfer directions

Three functional signal groups can be distinguished in a processor system: address, data, and control. In AVR this does not imply an external parallel bus available at pins. The internal data path in the architectural diagram is eight bits wide; data addresses are represented by 16-bit pointers, while the PC accesses a separate Flash word space. The width of the software address representation does not prove the existence of a physical 16-wire bus with particular routing. The accessible ATmega328PB data space ends at 0x08FF [1, Chs. 9–10; 16, 17].

```text
Address: X/Y/Z, SP, direct ─→ [address decoder]
                                      │ device select
Core data [7:0] ←─→ [read/write selection logic]
                          │       │        │
                          ↕       ↕        ↕
                       R0...31    I/O      SRAM
                       00...1F   20...FF   100...8FF
Control: read, write, clock, enable
```

*Figure 4. Abstraction of data-space access routing; addresses are hexadecimal. Decoder and data selection are functional blocks, not a netlist.*

For example, `sts 0x00C6,r16` directs R16 into the selected USART0 data register. With X = 0x0100, `st X,r16` saves the same byte in SRAM. `ld r17,X+` places the read value into R17 and increments X by one byte. For LPM, Z addresses Flash by bytes: bit 0 selects the low or high byte of a word, while the PC uses word addresses. LPM with post-increment advances Z by one for the next table byte, not the PC by one word. This distinction matters when calculating addresses for tables and bootloaders.

| Addressing mode | Example | What supplies the address |
|---|---|---|
| Register direct | `add r24,r22` | Two general-purpose register numbers |
| Immediate constant | `ldi r16,0x41` | Part of the instruction word; no SRAM read |
| Direct I/O | `out 0x05,r16` | I/O 0x05 = data 0x25 |
| Direct data space | `sts 0x0100,r16` | Byte address 0x0100 |
| Indirect | `ld r17,X` | Contents of X |
| Indirect with update | `ld r17,X+` | Old X, then X+1 |
| Indirect with displacement | `ldd r17,Y+5` | Y+5 |
| Program memory | `lpm r17,Z` | Flash byte address |

*Table 7. Selected addressing modes, not an exhaustive instruction-set list [18].*

The system provides no conventional DMA controller for arbitrary automatic SRAM ↔ USART array copies. Software arranges transfers between the peripheral buffer and SRAM through polling or interrupt handlers. Meanwhile, the hardware state machine can shift bits, count clocks, or complete a conversion independently of the CPU. Peripheral autonomy must not be confused with autonomous arbitrary memory access.

### 3.5. Stack, EEPROM, and Flash programming controller

On the ATmega328PB, a return address occupies two bytes. A subroutine call or accepted interrupt places the return address in SRAM through SP; SP decreases and increases on return. Standard PUSH also decrements SP after writing; POP increments it before reading. With initial SP = RAMEND = 0x08FF, a call saving a two-byte return address leaves SP = 0x08FD if nothing else is pushed. Additional register saves and local data decrease SP further. Stack collision with data buffers is a typical small-MCU failure and requires no Flash corruption. This example does not specify return-address byte order or replace the instruction description [1, Sec. 9.5; 18].

EEPROM is not mapped as another 1024 bytes of ordinary SRAM. The CPU supplies an address through EEARH:EEARL, data through EEDR, and a command through EECR. The controller implements an internal read or programming cycle and ready status. Writing requires the specified EEMPE enable and EEPE start sequence within a limited number of cycles (four); an interrupt between the operations can disrupt this sequence. Flash uses a different mechanism: SPM, a temporary page buffer, page erase/write commands, SPMCSR enables, and Boot Section/lock-bit constraints. The temporary page buffer is not the whole Flash, and a single byte cannot be assumed writable as in SRAM.

```text
 CPU ─→ EEAR (address) ─┐
 CPU ↔ EEDR (byte) ─────┼→ EEPROM controller ↔ EEPROM
 CPU ─→ EECR (command) ┘          │ ready status

 CPU: Z + R1:R0 + SPMCSR → SPM / page buffer
                                    ↓
                         Flash: erase / page write
```

*Figure 5. Functional separation of the nonvolatile-memory controllers [1, Chs. 10, 31–32]. Not a programming-sequence schematic.*

## 4. Power, clocking, and system reset

### 4.1. Frequency is more than the F_CPU constant

The specified chip supply range is 1.8 to 5.5 V. Documentation gives the following guaranteed frequency ranges: up to 4 MHz at 1.8–5.5 V; up to 10 MHz at 2.7–5.5 V; up to 20 MHz at 4.5–5.5 V. For intermediate voltages and a particular temperature, consult the safe-frequency curve and electrical characteristics [1, Ch. 33; 2].

For a Nano board nominally clocked at 16 MHz, operation at 3.3 V cannot automatically be regarded as permissible at the same frequency. A conservative operating mode must account for actual voltage, frequency, and the datasheet. `#define F_CPU 16000000UL` supplies the frequency to libraries and compile-time calculations but neither activates the oscillator, reprograms fuse bits, nor measures the clock signal.

The microcontroller includes a calibrated 8 MHz RC oscillator, a low-frequency source, a separate watchdog source, and external clocking options. CKSEL/SUT select the source and startup conditions, CKDIV8 sets initial system clock division, and CLKPR allows the divisor to be changed during execution. At 16 MHz one cycle is 62.5 ns, a calculated value for the nominal frequency.

CFD (Clock Failure Detection) detects failure of an applicable external source and switches to the internal oscillator under the manufacturer's specified conditions. Such switching prevents some forms of program stoppage but changes execution frequency and calculated UART and timer parameters. In the MiniCore configuration used for AVR-09, EFUSE = `F5`; the CFD bit is programmed, meaning the mechanism is disabled. This conclusion follows from the fuse-bit table, not a separate crystal-failure test [1, Chs. 12, 32].

### 4.2. Reset, BOD, watchdog

Reset may be initiated by power-on (POR), an external RESET signal, the brown-out detector (BOD), or the watchdog. MCUSR allows the cause of the last reset to be investigated if the information is preserved before startup code or the bootloader modifies it.

BOD is not a voltage regulator. It holds or places the system in reset when voltage falls below the applicable threshold. Nor does the watchdog guarantee program correctness: it can restore execution after certain hangs, but only with a deliberate servicing and recovery strategy. If a stalled program continues periodically resetting the watchdog, the failure may go undetected.

A custom board requires local supply decoupling capacitors, correct AVCC and AREF connections, RESET level checks, logic-level compatibility, and load-current limiting. The absolute maximum pin current must not be used as a normal operating current. LEDs require current-limiting resistors; motors need separate drivers and protection against inductive transients. Do not combine USB and programmer power without checking the circuit.

### 4.3. Power management

ATmega328PB supports Idle, ADC Noise Reduction, Power-down, Power-save, Standby, and Extended Standby. They differ in which clock domains remain active, which sources can wake the CPU, and how rapidly execution resumes. Idle can stop the CPU while peripherals continue operating; Power-down offers far fewer wake-up sources. Asynchronous Timer2 can provide a low-frequency time base with the appropriate hardware configuration. PRR0/PRR1 power-reduction registers allow unused modules to be disabled.

Datasheet sleep current for the microcontroller cannot be applied directly to an entire Nano board: the USB-to-UART bridge, power LEDs, regulator, and external devices may dominate consumption. Measurements require specified voltage, frequency, temperature, pin states, BOD mode, and power circuit.

### 4.4. Clock distribution and hardware autonomy

Clocking is part of the computing-system structure, not merely a CK input. The system oscillator and prescaler provide clk_CPU, clk_I/O, clk_FLASH, and clk_ADC domains. Timer2 can operate in an asynchronous domain, while the watchdog has an independent oscillator. Synchronous timers may receive a divided system clock; USART establishes its own frame time base, and the ADC its conversion clock. In asynchronous USART reception, a local clock is used to recover bit timing rather than arriving on a separate wire from the remote transmitter. Sleep control and PRR determine which domains and blocks are active [1, Chs. 11–14, 20–21, 24, 28].

```text
[Source selected by CKSEL] → [System prescaler CLKPR]
                               │
          ┌─────────┬──────────┼────────────┐
          ↓         ↓          ↓            ↓
       clk_CPU   clk_FLASH   clk_I/O      clk_ADC
        core       fetch       │            ADC
                           ┌───┴──┐
                           ↓      ↓
                         TC0/1  USART/SPI/TWI
                         TC3/4  dividers / FSMs

[clk_I/O or asynchronous source] → TC2
[Independent watchdog RC]        → WDT
```

*Figure 6. Simplified clock-domain map; actual startup, gating, and source-selection conditions are defined by registers and fuses.*

If Timer1 operates with a divisor of 64, its count pulse occurs every 64 system cycles even when the CPU performs an unrelated operation. In deep sleep, however, the corresponding clock domain may stop. Asynchronous external events require synchronization, and crossing a clock-domain boundary is not instantaneous. With asynchronous Timer2, software access must take account of ASSR register-update busy flags rather than assuming a write is already visible to the counter. This illustrates the difference between writing an interface register and completion of an operation by the hardware block.

## 5. GPIO, pins, and compatibility with ATmega328P

### 5.1. Digital ports

The four ports PB, PC, PD, and PE contain 8, 7, 8, and 4 lines, respectively. Each group uses DDRx direction registers, PORTx output latches, and PINx read registers. With DDR = 0, the corresponding pin is an input; PORT = 1 can enable its internal pull-up unless globally disabled. With DDR = 1, the PORT latch determines the output level if an alternate function has not overridden control. Reading PINx returns the logical state of the input path.

Writing one to a PINx bit toggles the corresponding PORTx latch. For example, `PINB = _BV(PINB5);` can toggle only PB5. Do not blindly replace it with `PINB |= ...`: reading the states of other pins and then writing them back can toggle additional bits. Likewise, read-modify-write operations on multi-bit registers require attention to concurrent access from interrupt handlers.

The figure 27 does not mean 27 freely available pins on every board. PB6/PB7 may be used for a crystal, PC6 for RESET, and PE0/PE1 may not be routed to Nano headers at all. The chip pinout must be compared with the board schematic. On PB, PE2/PE3 are shared with ADC6/ADC7; on P, these two analog inputs in the 32-pin package do not constitute an ordinary digital port.

### 5.2. Changes relative to ATmega328P

| Resource | ATmega328P | ATmega328PB |
|---|---|---|
| Core / Flash / SRAM / EEPROM | AVR / 32 / 2 / 1 KiB | AVR / 32 / 2 / 1 KiB |
| GPIOs (maximum) | 23 | 27, including PE0–PE3 |
| 8-bit timers | 2 | 2 |
| 16-bit timers | 1 | 3 |
| USART / dedicated SPI / TWI | 1 / 1 / 1 | 2 / 2 / 2 |
| PWM channels | 6 | 10 |
| ADC in 32-pin package | 8 × 10 bits | 8 × 10 bits |
| PTC / CFD / OCM | These PB blocks absent | Provided |
| ISP signature | `1E 95 0F` | `1E 95 16` |
| DIP-28 package | P variants available | Not offered for PB according to [1] |

*Table 8. Comparison based on [1–3, 6]. PWM counts describe timer resources, not the number of guaranteed independent external signals.*

In TQFP-32/QFN-32, four pins have substantially different functions:

| Pin number | ATmega328P | ATmega328PB |
|---:|---|---|
| 3 | GND | PE0 |
| 6 | VCC | PE1 |
| 19 | ADC6 | ADC6 / PE2 |
| 22 | ADC7 | ADC7 / PE3 |

*Table 9. Pin-function changes according to AT15007 [3].*

Replacing P with PB on an existing PCB therefore requires a circuit review. If pins 3 and 6 are wired as P power pins, they cannot subsequently be treated as free PB GPIOs. Driving such a pin to the opposite level may cause overload. Compatibility of basic functions and program code does not imply electrical interchangeability.

### 5.3. Alternate-function conflict map

The table lists selected overlaps particularly relevant to Nano-based system design; the complete list is in the I/O Multiplexing chapter [1].

| Resource / signal | Chip port | Competing functions |
|---|---|---|
| USART0 RX/TX | PD0 / PD1 | OC3A / OC4A; Nano USB–UART |
| USART1 TX/RX | PB3 / PB4 | MOSI0 / MISO0, OC2A on PB3 |
| SPI0 SCK | PB5 | D13 LED; XCK1 |
| TWI0 SDA/SCL | PC4 / PC5 | ADC4 / ADC5 |
| TWI1 SDA/SCL | PE0 / PE1 | ACO/ICP4 on PE0, T4 on PE1 |
| SPI1 MOSI/SS | PE3 / PE2 | ADC7 / ADC6; T3 / ICP3 |
| SPI1 MISO/SCK | PC0 / PC1 | ADC0 / ADC1 |
| OC3B and OC4B | PD2 | Each other; INT0 |

*Table 10. Author-developed conflict matrix based on [1, Ch. 6].*

For example, the second USART enables communication with a separate module while UART0 remains available for a diagnostic terminal, but ordinary SPI0 communication over MOSI/MISO then conflicts with USART1. SPI1 can resolve the conflict if PE2/PE3 and PC0/PC1 are accessible and free. The second TWI is useful for isolating two groups of sensors with identical I²C addresses, but some Nano boards do not expose PE0/PE1. Before writing code, the engineer should construct a pin-allocation table for all modes.

### 5.4. Internal organization of one GPIO line

A digital port can be functionally divided into the PORTxn data latch, DDxn direction latch, output driver, pull-up enable logic, input buffer, and read synchronization path. Output direction and output value are independent states. With DDxn = 0, the output driver must not actively drive the level; with DDxn = 1, it is controlled by PORTxn or the selected peripheral function. A pull-up is not equivalent to an actively driven logic one. The input path observes voltage at the pin rather than simply copying PORT. PORT and PIN can therefore disagree if an output is overloaded; such a condition should not deliberately be created in an experiment [1, Ch. 17; 19].

```text
                          Alternate function
                               │ data / enable
                               ↓
Bus → PORTxn ──────→ [value selection] ──────┐
                                             ↓
Bus → DDxn ────────→ [enable] ──────→ [driver] ↔ Pxn
                                                  ↕
                          PORT/DD/PUD → [pull-up logic]
                                                  │
                                                  ↓
Bus ← PINxn ←── [synchronizer] ←───── [input buffer]
```

*Figure 7. Logical path of one GPIO line based on [1, Fig. 17-2; 19]. Value and enable selection may be overridden by a hardware peripheral; the exact override arrangement depends on the pin.*

| DDR | PORT | Ordinary GPIO mode (PUD = 0) |
|---:|---:|---|
| 0 | 0 | Input without internal pull-up |
| 0 | 1 | Input with pull-up to supply |
| 1 | 0 | Low-level output |
| 1 | 1 | High-level output |

*Table 11. Logical direction and output-latch model. Alternate functions and system constraints may change the mode.*

In AVR-09, `PORTB |= _BV(PORTB5)` may become SBI at I/O address 0x05, changing the PORTB5 latch. If DDB5 = 1 and SPI0 has not taken control of the line, the output stage changes PB5's level. The board LED is an external electrical load whose polarity depends on the circuit. The input buffer converts analog voltage to a logical level; the output stage is functionally like a push-pull driver with upper and lower switches and a high-impedance state when both are off. This is not a claim about the transistor-level implementation of the actual chip. The input path has a synchronization delay; reading PIN immediately after an external signal changes is not a zero-delay measurement. GPIO study must distinguish writing the latch, changing the pin level, and recognizing the input level. Writing one to PINxn toggles PORTxn; this is special hardware semantics, not an ordinary SRAM operation.

## 6. Timers and interrupts

### 6.1. Hardware time counters

A timer is a hardware state machine that changes a count register under the selected clock source. Software configures the mode, prescaler, and compare threshold, after which counting proceeds without a CPU instruction for each tick. This is the practical meaning of parallel hardware-block operation in a single-processor system.

| Timer | Width | Main capabilities |
|---|---:|---|
| Timer0 | 8 | Overflow, CTC, PWM A/B; external counting |
| Timer1 | 16 | CTC, PWM A/B, Input Capture, external counting |
| Timer2 | 8 | CTC, PWM A/B, asynchronous clocking |
| Timer3 | 16 | CTC, PWM A/B, Input Capture, external counting |
| Timer4 | 16 | CTC, PWM A/B, Input Capture, external counting |

*Table 12. Summary based on [1, Chs. 18–21]. Source and prescaler selection depend on the timer; not all timers use the same clocking arrangement.*

In Normal mode, the counter reaches its maximum and overflows. In CTC (Clear Timer on Compare Match), the count cycle is determined by the compare register. In PWM mode, changing the output transition time relative to the period yields an adjustable duty cycle. Input Capture saves the counter value in hardware on an input event, useful for measuring period, pulse duration, or frequency. The PB's OCM module can combine certain compare output signals; the precise configuration should be taken from datasheet Chapter 22.

### 6.2. Timer1 calculation for laboratory AVR-09

For CTC with TOP = OCR1A, the match period is:

**T = (OCR1A + 1) × N / f_CPU**, where N is the prescaler divisor.

With f_CPU = 16,000,000 Hz and N = 64, the count frequency is 250,000 Hz and the interval 4 µs. A period of T = 0.1 s requires 25,000 counts, hence OCR1A = 24,999. A single 16-bit counter easily accommodates this value; an eight-bit counter would require a change of scale or counting several overflows.

```c
TCCR1B = 0;             // stop timer
TCCR1A = 0;             // normal pin control
TIMSK1 = 0;             // timer interrupts disabled
TCNT1  = 0;
OCR1A  = 24999;
TIFR1  = _BV(OCF1A);    // W1C flag: write one to clear
TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10);
```

In AVR-09, the program polls OCF1A, clears it, and uses one tick for LED on and nine ticks for LED off. The calculated period is 1 s with a 10% duty cycle. PB5 is controlled by software, not by a Timer1 hardware compare output. This distinction matters: software-response jitter and hardware tick duration are different quantities. The 100 and 900 ms intervals were not measured with an oscilloscope.

Flag polling is convenient for introductory study, but if the main loop is occupied for longer than the period, several events may merge into one set flag. A larger system should use short ISRs, a tick counter, or a hardware compare output where available. Access to 16-bit timer registers follows the manufacturer's byte sequence and temporary-register rules; atomicity is necessary when shared with an ISR [1, Ch. 19].

### 6.3. Interrupts and concurrent operation

ATmega328PB has a vector table covering reset, timer events, external INT0/INT1, pin changes PCINT, USART, SPI, TWI, ADC, and other events. Compared with P, vectors for extended peripherals are added. DS40001906C lists 45 positions including reset (44 interrupt sources). A vector has a fixed position, and its handler runs on the AVR itself; interrupts do not create an additional CPU core.

Interrupt acceptance normally requires a local enable bit, the global I flag, and the corresponding hardware event. After acceptance, the ordinary instruction sequence is interrupted and the return address saved on the stack. The compiler generates ISR entry and exit code and saves the necessary context; RETI resumes execution. For simultaneously pending requests, service order is determined by vector position, not arrival time as in a general-purpose queue.

A variable modified by an ISR and read by the main loop is usually declared `volatile`, but this does not make multi-byte access atomic. Reading a 32-bit counter on an eight-bit CPU requires protection against interruption mid-operation. AVR-libc provides `ATOMIC_BLOCK(ATOMIC_RESTORESTATE)` from `<util/atomic.h>` for this purpose. Critical sections should be short to avoid increasing service latency for other devices.

### 6.4. Timer structure and exchange with the 8-bit CPU

Timer1/3/4 include a count-clock source, a 16-bit TCNTn counter, OCRnA/OCRnB compare registers, match logic, mode control, OCnA/OCnB output generation, and ICRn capture. The principle is the same: hardware changes counter state, while combinational compare logic detects equality to a programmed threshold. WGM defines the TOP source and counting mode; COM defines hardware output response; TIMSK enables interrupts. A match flag and the compare output are distinct paths of the same event. In PWM, some compare registers are double-buffered, with transfer at a defined point in the cycle, avoiding some malformed pulses when changing thresholds [1, Ch. 19; 20].

```text
clk_I/O / external input → [selection / prescaler]
                                      │
                                      ↓
                  I/O ↔ [TCNTn: 16 bits] ← WGM / clear
                              │
              ┌───────────────┴─────────────┐
              ↓                             ↓
       [TCNT=OCRnA/B]                [capture in ICRn]
              ↑                             ↑
          OCRnA/B (16)               ICPn / event

Compare result ─┬→ OCF flags → IRQ when enabled
                └→ [COM / output logic] → OCnA/B
```

*Figure 8. Functional diagram of a 16-bit timer. Capture and compare are shown for the applicable modes; ICRn may also participate in defining TOP.*

The CPU bus transfers one byte, whereas the timer count can change between two reads. For coherent access to 16-bit TCNTn and ICRn, the low byte is read first while the high byte is simultaneously saved in the temporary register TEMP; the high byte is then read. On a write, the high byte is loaded first, then writing the low byte transfers both to the destination register. Documented exceptions exist, notably OCRnA/B reads do not use TEMP; follow the rules for the particular register. TEMP is shared by 16-bit accesses within the timer, so an ISR accessing registers of that timer may interfere with the composite operation. An atomic section is needed where such concurrency exists [1, Sec. 19.3; 20].

```text
Educational CTC, TOP = 3, one count per pulse:
Tick         0    1    2    3    4    5    6    7    8
TCNT         0    1    2    3    0    1    2    3    0
Equality                    *                   *
Cycle        |<--- 4 intervals --->|
```

*Figure 9. Abstract counting periodicity. The asterisk denotes the compare condition, not the exact flag edge; use manufacturer timing diagrams for the relationship between OCF, OC, and clk_I/O.*

At nominal 16 MHz in AVR-09, four quantities differ substantially: 62.5 ns for a CPU cycle, 4 µs for a Timer1 count interval with N = 64, 100 ms for a compare period with TOP = 24999, and approximately 1 s for a software cycle of ten periods. The CPU toggles PB5 in response to a flag, so the response need not occur in the same cycle as the compare event. With a hardware OC output, the response is determined by peripheral mode rather than software polling delay.

### 6.5. Hardware interrupt path and context preservation

An event such as an OCR1A match sets OCF1A. Local enable OCIE1A and global I in SREG permit request acceptance. Already pending requests are ordered by vector priority; the current multi-cycle instruction completes. On IRQ acceptance, the CPU saves the return address on the stack, clears I, and directs fetch to the corresponding vector (subject to vector-location configuration). Hardware interrupt acceptance on this AVR takes at least four cycles; an ordinary JMP in the vector adds three, and the ISR software prologue adds more. RETI restores PC and sets I. SREG as a whole and working registers are not automatically saved by hardware on entry: the handler or compiler must preserve necessary context [1, Sec. 9.7, Ch. 15; 18].

```text
Event → flag → local mask ────────┐
Other sources → flags/masks ──────┼→ vector selection
SREG.I ───────────────────────────┘        ↓
                       CPU: finish current instruction
                              PC → stack; I = 0
                                     ↓
                         vector → ISR → RETI
```

*Figure 10. Simplified interrupt-request path. Different sources have different flag-clearing rules.*

For a continuously running CPU at 16 MHz, four cycles correspond to 250 ns; four plus three cycles with JMP correspond to 437.5 ns before execution at the branch target, under ideal conditions with no wait for the preceding instruction and excluding the prologue. Wake-up from sleep, synchronization delays, and interrupt blocking add time. This is a calculated lower bound for the specified path, not a measured AVR-09 latency.

## 7. Serial interfaces

### 7.1. USART0 and USART1

USART is a hardware implementation of serial communication that converts a parallel byte into a bit stream and vice versa. In asynchronous mode, the communicating devices do not transmit a separate clock signal; baud rate, word length, parity, and stop bits must therefore agree. An 8N1 configuration means one start bit, eight data bits, no parity, and one stop bit.

The main registers are UCSRnA/B/C, UBRRnH/L, and UDRn, with n = 0 or 1. UDRE indicates that another byte can be written to the transmit buffer; TXC indicates completion of transmission. The two events are not interchangeable, for instance when controlling the direction of a half-duplex RS-485 transceiver.

For asynchronous operation with U2X = 0, the baud rate is B = f_CPU / [16 × (UBRR + 1)]; with U2X = 1, it is B = f_CPU / [8 × (UBRR + 1)]. At 16 MHz, the closest integer settings for nominal 115200 baud yield:

| Mode | UBRR | Calculated baud rate | Error relative to 115200 |
|---|---:|---:|---:|
| Normal (×16) | 8 | 111,111 baud | −3.55% |
| Double speed (×8) | 16 | 117,647 baud | +2.12% |

*Table 13. Calculation using the equations in [1, Ch. 24].*

AVR-09 uses the second option. Communication was confirmed on this test setup, but this is not a universal error margin: frequency deviations at both ends, frame length, electrical conditions, and the datasheet's allowable-error tables must be considered. At 9600 baud in normal mode, UBRR = 103, giving approximately 9615.4 baud and an error of approximately +0.16%.

```c
UCSR0B = 0;
UCSR0A = _BV(U2X0);
UBRR0H = 0;
UBRR0L = 16;
UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
UCSR0B = _BV(RXEN0) | _BV(TXEN0);
```

This is the UART0 configuration of the tested board. USART1 has an analogous register model but uses different pins. Transmission at TTL/CMOS levels is not an RS-232 interface; RS-232 requires level conversion. The Nano's USB-to-UART bridge performs a further, separate interface-conversion function.

#### 7.1.1. Transceiver: parallel byte and serial frame

USART contains two independent transfer directions. An eight-bit write to UDRn places the byte in the transmit buffer (in nine-bit mode, the ninth bit is supplied separately through TXB8n). When the TX shift register becomes free, hardware transfers the buffer contents into it. Frame control adds the start bit, parity if required, and stop bits. Once the buffer is empty, UDRE allows another byte to be supplied although the current frame is still leaving TXD. TXC becomes active when transmission has completed and no byte remains pending in the buffer. Software therefore need not wait for an entire frame to be transmitted before supplying the next one [1, Secs. 24.3, 24.7; 21].

Reading the same logical UDRn address uses another path: data comes from a two-level receive buffer. RXD passes through clock and data recovery logic, after which bits enter the RX shift register; hardware checks the frame and places the result and corresponding status into the buffer. Asynchronous mode uses an oversampling factor of 16 or 8 depending on U2X. Samples near the center of the bit are used to make a majority decision; this does not amount to filtering arbitrary noise. FE indicates a framing error, DOR indicates data loss due to overrun, and UPE indicates a parity error. To associate status correctly with the received character, read UCSRnA first (and the relevant UCSRnB bit in nine-bit mode), then UDRn. RXC indicates unread data [1, Secs. 24.8–24.9; 21].

```text
             ═══ CPU data bus, 8 bits ═══
                 │ write            ↑ read
                 ↓                  │
              UDRn TX           UDRn RX
              [1 buffer]        [2-level FIFO]
                 ↓                  ↑
            [TX shift]          [RX shift]
                 ↓                  ↑
           [frame/parity]    [frame / parity /
                 │             recovery]
                 ↓                  ↑
               TXDn               RXDn

    UBRR / clock ─→ TX timing and RX sampling clock
    UCSRnA/B/C  ─→ format, mode, enables
    TX flags: UDRE, TXC; RX: RXC, FE, DOR, UPE
```

*Figure 11. Functional USART organization based on [1, Fig. 24-1; 21]. UDRn writes and reads address different buffers. Shift registers are not mapped as ordinary general-purpose registers.*

On the Nano, the external USB-to-UART bridge converts computer USB packets into TX/RX logic signals. It is not part of the microcontroller's USART. The AVR transmitter itself generates the TXD logic level; this path contains neither integrated RS-232 level conversion nor an RS-485 differential driver.

#### 7.1.2. Tracing an instruction from Flash to TXD

Consider an isolated educational example with USART0 already configured and UDRE0 = 1. The instructions `ldi r16,0x41` and `sts 0x00C6,r16` load the ASCII character "A" into R16 and then transfer the byte to UDR0. The instruction register receives the first LDI word; the decoder selects R16 and the eight-bit constant. For STS, the second word specifies the destination address. USART hardware starts a frame when its shift register is ready. The two CPU instructions take three cycles (187.5 ns at 16 MHz), but the serial frame is much longer. This is an educational trace, not a disassembled AVR-09 instruction sequence. A real program must poll UDRE before STS or use interrupt-driven control.

```text
ASCII 'A' = 0x41 = 0100 0001 (MSB...LSB)
Time →      idle | start | D0 D1 D2 D3 D4 D5 D6 D7 | stop
TXD             1 |   0   |  1  0  0  0  0  0  1  0 |   1
                     each bit = 1/B

       At B = 117647 baud: 8.5 µs/bit; 85 µs/8N1 frame.
```

*Figure 12. Calculated TXD level sequence for 0x41 in 8N1 mode (LSB first). Not an oscilloscope trace.*

At the ideal nominal AVR-09 clock, one frame takes 1360 CPU cycles (10 × 8 × 17), and the steady continuous stream is limited to approximately 11,765 bytes/s without gaps. This is the calculated physical UART throughput for the selected divisor, not measured application-output speed or a guarantee of correct communication with every USB-to-UART bridge. In MSPIM mode, both directions use USART transmit/receive resources for synchronous SPI-like exchange; this is an alternative operating mode of the same resources, not additional independent UART and SPI interfaces operating simultaneously [1, Ch. 25].

### 7.2. SPI0 and SPI1

SPI is a synchronous serial interface with SCK clock, MOSI/MISO lines, and an SS device-select signal. During an exchange, bits shift in both directions; transmission and reception occur simultaneously. CPOL and CPHA define clock mode. The master (controller) generates SCK; the slave (peripheral) responds when appropriately selected. SPI offers high speed and low overhead but does not define a universal device-addressing scheme. Design must account for the sensor's required mode, bit order, active select level, and maximum clock frequency.

In ordinary SPI master mode on ATmega328PB, the maximum SCK frequency can reach f_CPU/2. At 16 MHz this is a calculated 8 MHz; the permissible speed of a particular peripheral and PCB may be lower. The separate SPI1 has its own control, status, and data registers. Application SPI0 must be distinguished from ISP: over the same principal SPI0 signals, the hardware programming interface uses a protocol activated by the RESET state. When a programmer is connected, conflicts with external devices must be avoided.

#### 7.2.1. Shift registers, clock, and slave select

The dedicated SPIn includes an eight-bit shift path, a received-byte buffer, clock divider, mode and SS control logic, and registers SPCRn, SPSRn, SPDRn. In ordinary master mode, writing SPDRn starts eight shift clocks if the module is configured and ready. The CPU selects the slave through a separate GPIO; the SPI master itself does not automatically generate a universal SS frame. After eight clocks the received byte is moved into the receive buffer, SPIF indicates completion, and an IRQ is possible if SPIE is enabled. Writing SPDR during an incomplete shift may cause WCOL; the next transmit byte is supplied after the current one completes. The receive buffer must be read before the next byte finishes, or data may be lost. This is the classical PB SPI, not an SPI implementation with the expanded FIFOs of modern AVRs [1, Ch. 23; 22].

```text
           Master                         Slave
         CPU / SPDR                    CPU / SPDR
             ↓                             ↓
     +----------------+   MOSI   +----------------+
     | 8-bit shift    |─────────→| 8-bit shift    |
     | register       |←─────────| register       |
     +-------+--------+   MISO   +--------+-------+
             ↓                            ↓
       RX buffer                      RX buffer
             ↓                            ↓
         CPU / SPDR                   CPU / SPDR
     [clock] ────────── SCK ──────→ [control]
     GPIO ───────────── SS ───────→ [select]
```

*Figure 13. Exchange between two shift registers. MOSI and MISO are two directions of transfer within one synchronous transaction.*

With MSB-first order and initial master and slave words of 0xA5 and 0x3C, each side receives the other's word after eight clocks. At f_SCK = 8 MHz, eight periods take 1 µs, excluding software gaps and SS transitions. In SPI mode 0 (CPOL = 0, CPHA = 0), SCK idles low, data is sampled on the leading (rising) edge, and the next bit changes relative to the trailing edge. The first bit is established before the first sampling edge. These settings must match the slave specification. In ATmega328PB master mode, the behavior of the master's own hardware SS input also matters: if configured as an input and driven low, MSTR can clear. The master's own SS is normally configured as an output and held in a safe state [1, Secs. 23.3–23.4].

### 7.3. TWI0 and TWI1

TWI is compatible with the I²C operating principle. SDA and SCL use open-drain or equivalent hardware operation; suitable external pull-up resistors are required. Addressing enables several devices to share the bus. TWI0 and TWI1 have separate registers and pins. According to [7], master and slave modes, arbitration, and SCL frequencies up to 400 kHz are supported.

For master mode, the calculated SCL frequency is f_CPU / [16 + 2 × TWBR × prescaler]. At 16 MHz with prescaler = 1, TWBR values of 72 and 12 correspond to 100 and 400 kHz. These are calculations, not measurements. Actual edge shape depends on pull-up resistance, total capacitance, and line length. The presence of a second TWI on the chip does not by itself mean that it is available on Nano headers.

#### 7.3.1. TWI as a bus state machine

TWI comprises an SCL generator (TWBRn and prescaler), a bus interface with TWDRn shift register, a TWARn/TWAMRn address-match block, TWCRn/TWSRn state control, and arbitration logic. To send zero, the driver pulls the line to ground; to send one, it releases the line, allowing an external resistor to raise its voltage. A master transmitting one also observes actual SDA. If another master drives zero, the observed state allows hardware to detect arbitration loss. Another participant can hold SCL low (clock stretching), so divider-derived timing does not guarantee total transaction duration [1, Ch. 26; 23].

```text
  ═══════ CPU bus ═══════
    │        │         │
  TWBRn    TWDRn     TWCRn/TWSRn
    ↓        ↕         ↕
 [SCL gen] [shift] ←→ [FSM / arbitration]
    │        │         ↑
    │        │      TWARn/TWAMRn (address)
    ↓        ↓
 [open drain / input] ↔ SCL, SDA ↔ external bus
             ↑ external pull-ups
```

*Figure 14. Functional TWI structure based on [1, Sec. 26.5; 23].*

For example, to write one byte to a device with seven-bit address 0x50, the controller generates START, sends address word 0xA0 (0x50 shifted left by one with W = 0), receives ACK/NACK, transfers the byte, and generates STOP. Each address or data byte is followed by a ninth acknowledge clock. The CPU may observe status codes 0x08 for START, 0x18 for SLA+W with ACK, and 0x28 for a data byte with ACK (with status bits isolated by mask 0xF8). NACK, arbitration, and errors require separate branches of the software state machine. With TWINT = 1, TWI awaits CPU action at the relevant stage; in specified states SCL is held low. To continue, TWINT is cleared by writing one, not zero. This illustrates a handshake between hardware and software state machines; the new educational example has not been tested on physical TWI hardware.

## 8. Analog devices

### 8.1. ADC and reference voltage

The ATmega328PB contains one 10-bit successive-approximation converter (SAR) whose eight external analog inputs are connected through a multiplexer. These are not eight independent converters operating simultaneously. ADMUX selects the input and reference voltage; ADCSRA controls start, enable, mode, and prescaling; ADCL/ADCH hold the result.

The ideal quantization model for input voltage from 0 to Vref has 1024 levels, with LSB = Vref / 1024. At Vref = 5.000 V, the step is 4.8828 mV; with the nominal 1.1 V internal reference, approximately 1.0742 mV. The maximum code is 1023; ideal quantization does not include offset, gain, nonlinearity, or noise. A resolution of 10 bits does not guarantee 10-bit absolute accuracy.

For full resolution in normal mode, the manufacturer recommends an ADC clock of 50–200 kHz. With f_CPU = 16 MHz and divisor 128, it is 125 kHz; a typical normal conversion takes 13 ADC cycles, or 104 µs (approximately 9.6 thousand conversions per second without additional delays). The first conversion after enabling the module takes more cycles. In practice, channel switching, input settling, sensor output impedance, and interference matter [1, Ch. 28].

For a right-adjusted result, ADCL must be read first, followed by ADCH; this order ensures coherence of the register pair. AVCC and AREF must be connected according to the electrical circuit. The nominal internal reference must not be regarded as a precision source without calibration.

### 8.2. Analog comparator and PTC

The comparator determines which of two input voltages is greater without producing a 10-bit number. Its output can support interrupts, measurement of threshold-crossing times, and other hardware interactions. On PB, ACO is available on PE0, where it competes with other alternate functions.

PTC (Peripheral Touch Controller) supports capacitive controls such as buttons, sliders, and wheels. It supports self-capacitance (change in an electrode's self-capacitance) and mutual capacitance (change in the mutual capacitance of electrodes). The manufacturer specifies up to 24 self-capacitance channels and up to 144 mutual-capacitance sensors with an appropriate matrix configuration [8]. These are not 144 independent physical pins. Sensor availability depends on electrode layout, pin allocation, measurement parameters, and QTouch software support.

### 8.3. Accuracy constraints and errata

Official documentation must be checked not only for the main chapters but also for errata applicable to the silicon revision. For example, the online Errata section reports degraded ADC performance for Rev. A–D at VDD from 2.7 to 4.1 V, including possible missing codes. For accurate measurements, the manufacturer suggests operating outside that range [9]. The silicon revision of the AVR-09 device was not determined, and its ADC was not tested. Consequently, the presence or absence of this effect on our board cannot be asserted. This is a separate future laboratory.

### 8.4. SAR ADC structure and the result path to the CPU

A typical SAR converter can be functionally represented by an analog multiplexer, sample-and-hold block, comparison circuit with an internal DAC, and successive-approximation register. A continuous voltage arrives at the analog input; digital logic successively tests binary hypotheses beginning with the most significant bit. The result is transferred to ADCL/ADCH. ADMUX controls input/reference selection, ADCSRA controls conversion start and enable, ADIF indicates completion, and ADIE permits an interrupt. This models the SAR function and PB register interface, not the actual transistor-level implementation of the DAC or comparator [1, Ch. 28; 24].

```text
ADC0...ADC7 → [MUX] → [sample/hold] ──→ (+) comparator
                ↑                             ↑ (-)  │
           ADMUX / Vref                       │      ↓
                                        [DAC] ← [SAR 10 bits]
                                                   │
CPU ↔ ADCSRA (control) ← ADIF ← completion         ↓
CPU ← ADCL / ADCH ←──────────── [result register]
                    ADC clock / prescaler
```

*Figure 15. Educational functional model of a SAR ADC with feedback through the DAC.*

Let Vref = 5.0 V, Vin = 2.75 V, an ideal DAC produce Vref × k/1024, and the rule of the educational model be to retain a trial bit if its threshold does not exceed Vin. Then k_floor = floor(1024 × 2.75/5.0) = 563. Binary search illustrates operation of the SAR register:

| Bit under test | Trial code | Decision | Retained code |
|---:|---:|---|---:|
| 9 | 512 | Keep | 512 |
| 8 | 768 | Reject | 512 |
| 7 | 640 | Reject | 512 |
| 6 | 576 | Reject | 512 |
| 5 | 544 | Keep | 544 |
| 4 | 560 | Keep | 560 |
| 3 | 568 | Reject | 560 |
| 2 | 564 | Reject | 560 |
| 1 | 562 | Keep | 562 |
| 0 | 563 | Keep | 563 |

*Table 14. Binary search in an idealized SAR. Not the datasheet transfer characteristic, not a description of exact code-transition thresholds, and not an ADC measurement.*

The resulting educational code is 563 = 0x233 (10 bits). The actual transfer characteristic and code transitions follow the manufacturer's accuracy definitions, and the 13 ADC cycles of a normal conversion include hardware phases in addition to the ten comparison steps. A 125 kHz ADC clock corresponds to 8 µs per cycle and a calculated 104 µs per normal conversion. With ADLAR = 0, the right-adjusted result occupies ADCL (low eight bits) and ADCH (high two bits); reading ADCL blocks updates to the pair until ADCH is read. If too much time elapses between the reads, a new conversion may complete without updating the result. For eight-bit reading, the special arrangement ADLAR = 1 and reading ADCH is allowed. The analog comparator is a different block: it produces an indication of the relation between two voltages (ACO) and may trigger an event/interrupt, but does not perform binary search. PTC forms a separate capacitive-electrode measurement path; it is addressed at the level of the manufacturer's functional structure rather than replacing an undisclosed analog algorithm with conjecture.

## 9. Programming, configuration memory, and identification

### 9.1. Three distinct mechanisms

The first mechanism is hardware in-system serial programming (ISP). An external programmer (such as USBasp) places AVR in programming mode and reads/writes memory, signature information, and configuration bits using the corresponding protocol. ISP does not require a working user application or UART bootloader, but it depends on correct hardware connection and valid programming-mode entry conditions.

The second mechanism is self-programming by code executing on the AVR. A bootloader receives data through an interface such as USART0 and uses the microcontroller's Flash operations. SPM, memory pages, boot-section boundaries, and lock bits constrain this mechanism. A vector bootloader may modify the initial execution entry point. Its protocol and behavior depend on its implementation, not just the microcontroller model.

The third mechanism is debugWIRE debugging through RESET with the appropriate configuration. It is neither a UART bootloader nor JTAG. Debugging requires a compatible tool; changing DWEN without understanding how to exit debugWIRE may eliminate ordinary ISP access. A chip's support for a feature does not imply USBasp can act as a debugger for it.

### 9.2. Fuse bits, lock bits, and signature

Fuse bits determine configuration parameters retained after power removal. Most associated functions are active when the relevant bit is programmed to zero. LFUSE contains clock parameters; HFUSE includes SPIEN, DWEN, EESAVE, BOOTSZ, and BOOTRST, among others; PB EFUSE contains BODLEVEL and CFD. Lock bits control memory access and operations in the application and boot sections. They are not cryptographic protection and provide no universal guarantee against all physical or software attacks.

The ATmega328PB signature `1E 95 16` is stored in a special address space distinct from user Flash. It identifies the device model, not an individual chip. PB also provides an individual device identifier. A bootloader's protocol response must not automatically be equated with directly reading the hardware signature. A device-selection error must not be bypassed indiscriminately with AVRDUDE's `-F` option.

Before modifying configuration, back up Flash, EEPROM, fuses and lock bits, calculate hashes, check power, and read the actual signature through ISP. Chip Erase may destroy the application and EEPROM contents if EESAVE was not set before the operation. Creating a backup does not mean that all protected data is readable or that recovery is always possible; this depends on protection settings and access mode.

## 10. Experimental verification: AVR-09

### 10.1. Test setup and method

On December 2, 2026, laboratory AVR-09 was performed on a Nano board with ATmega328PB. Environment: VS Code and MPLAB, AVR-GCC 15.1.0, ATmega_DFP 3.6.299, AVRDUDE 8.3, USBasp, and USB–UART. The bootloader was installed through MiniCore 3.1.3. The project was built for `-mmcu=atmega328pb` with `-O1` optimization. Results are reported from the open laboratory's protocol and source files [10]; these are documented operator observations, not a new series of measurements performed in preparing the article.

| Test item | Observation |
|---|---|
| Hardware signature (ISP) | `1E 95 16`, consistent with PB |
| Original bootloader | 512 B at `0x7E00–0x7FFF`; protocol reported `1E 95 0F` |
| Original bootloader comparison | SHA-256 matched the reference Optiboot from Arduino AVR Boards 1.8.8 |
| New bootloader | Urboot, 384 B at `0x7E80–0x7FFF`; UART protocol reports `1E 95 16` |
| Application | 696 B `.text`, `.data = 0`, `.bss = 0` |
| Application UART | Consecutive Cycle 6–19 messages, 14 complete lines |
| GPIO PB5 | Operation confirmed by the operator |
| Repeat upload from VS Code | 896 B of prepared image written and verified; 0.09 s per stage |
| Urboot integrity | All 384 B matched before and after the first manual application upload |

*Table 15. Abridged protocol [10]. Write and verify times exclude opening the port, establishing communication, and other overhead.*

### 10.2. Why an incorrect signature does not imply the wrong silicon

ISP identified ATmega328PB. The old Optiboot reported the ATmega328P signature, and the extracted 512 bytes of code had the same SHA-256 as the reference `optiboot_atmega328.hex` converted to BIN. Together these observations indicate a bootloader built for a different AVR model. A signature transmitted over a software protocol can be derived from build-time constants. Divergent responses therefore do not automatically imply a silicon defect, USB driver problem, or ISP error.

After switching to Urboot, the protocol response corresponded to PB. The test established agreement between the identifier and ISP, but did not determine whether the new bootloader physically reads the hardware signature row on every request. Distinguishing hardware identification from protocol identification is a general methodological conclusion.

### 10.3. Differences between the two boot images

| Parameter | Initial state | After MiniCore Burn Bootloader |
|---|---|---|
| LFUSE | `FF` | `FF` |
| HFUSE | `DA` | `D7` |
| EFUSE | `FD` | `F5` |
| LOCK | `CF` | `FF` |
| BOOTSZ, section size | 2048 B | 512 B |
| BOOTRST | 0, Boot Section entry | 1, address 0 entry |
| Actual bootloader code | Last 512 B | Last 384 B |

*Table 16. Measured configuration bytes and their interpretation according to [1, Chs. 31–32; 10]. These describe a specific test setup, not universal values for all Nano boards.*

With the original HFUSE = DA configuration, the hardware boot section starts at `0x7800`, although the extracted Optiboot code is located only at the end of Flash. The reason for successful execution in this configuration was not investigated separately. After Urboot installation, the hardware section begins at `0x7E00`, while the code itself starts at `0x7E80`. Vector-based startup explains why the new configuration does not require programming BOOTRST to zero.

### 10.4. Flash modification during a read operation

After installing Urboot, before uploading an application, a complete ISP Flash dump was obtained. A read was then performed using AVRDUDE 8.3 `urclock` with `-n`. The program reported `En passant forcing reset vector to point to vector bootloader`. Comparison of dumps revealed a change of exactly four bytes at `0x0000–0x0003`:

```text
Before UART read (ISP): FF FF FF FF
After UART read (UART): 3F CF 75 72
Repeated ISP read:      3F CF 75 72
```

The subsequent independent ISP dump matched the UART dump in SHA-256, but not the original ISP dump. This rules out an explanation based solely on host-side output-file formatting. Examination of the AVRDUDE 8.3 `urclock.c` implementation shows a Flash-read branch that adjusts the vector and issues a first-page programming command [11].

Word `0xCF3F` is RJMP with a signed 12-bit displacement of −193 words. Starting from PC = 0, accounting for PC + 1 and wraparound in the 14-bit address space, the target word address is 0x3F40, corresponding to byte address 0x7E80. It matches the start of the installed Urboot. The purpose of the following two bytes was not established separately.

The observation is limited to AVRDUDE 8.3, this vector bootloader, and the initial Flash state. It does not imply that every Urboot read changes Flash, all AVRDUDE versions ignore `-n`, or a hardware defect of ATmega328PB has been found. For strict preservation of the initial state in this configuration, independent ISP reading served as the reference method. Do not reproduce this experiment on unknown or valuable firmware without a backup and explicit permission to modify memory.

### 10.5. From source code to a physical signal

The AVR-09 application performs three functions: configures PB5 as an output, creates a Timer1 CTC time base, and outputs a cycle counter over UART0. The project does not use Arduino Core. The HEX file described 696 bytes in `0x0000–0x02B7`. AVRDUDE prepared 896 bytes across seven pages according to protocol and bootloader requirements; this is not the size of the original application. Standard verification of the prepared image was performed after writing.

The result demonstrates operation of a particular hardware/software path: clock system, CPU, program memory, GPIO, Timer1, USART0, and bootloader interacted sufficiently correctly to accomplish the task. It does not establish operation of other peripheral blocks. Exact GPIO pulse durations, actual oscillator and UART frequency, absolute ADC accuracy, sleep current, and EEPROM endurance were not measured.

## 11. Methodology for further engineering study

Rather than repeating the same Blink function using different libraries, it is useful to increase the number of verified hardware mechanisms. Each experiment should have a configuration, source code, measurable criterion, and explicit limits on conclusions.

| Educational task | Observable quantity and criterion |
|---|---|
| GPIO and machine code | Disassembly, PB5 logic analysis, SBI/CBI and software-cycle duration |
| Timer1/3/4 | CTC period, hardware compare output, jitter and Input Capture measurement |
| USART0/1 | Independent communication channels, SPI0 conflict analysis, error and frame checks |
| SPI0/1 and TWI0/1 | Waveforms/protocol decoding; actual availability of lines |
| ADC | Reference input voltage, linearity, noise, repeatability, and applicable errata |
| EEPROM | Known nonempty pattern, retention checks after reset and power removal |
| System functions | Reset causes, watchdog, CFD in an agreed safe experiment, sleep modes |
| PTC | Electrode capacitance change, false triggers, and interference immunity |

*Table 17. Proposed program of study. These are plans for new laboratories, not reported AVR-09 results.*

When working with an AI agent, define the MCU model, clock parameters, permitted operations, and success criteria in advance. The agent can help develop the program, but electrical connections, authorization to write, fuse parameters, and final observations remain subject to engineering control. Firmware writing must be a separate, explicitly authorized operation. Repository [10] demonstrates this separation: an MPLAB build and a separate VS Code upload task requiring confirmation.

### 11.1. End-to-end educational task: from instruction to electrical signal

The existing AVR-09 environment and a new minimal application can be used to verify the expanded architectural model. The proposed measurements are digital signals directly at PB5 and TXD0 relative to common ground, with compatible levels. To analyze machine code, retain the ELF and execute `avr-objdump -d -S default.elf` and `avr-size default.elf`. Compare instruction encodings, addresses, nominal cycle counts, and the observed waveform. Successful hardware programming cannot be equated with verified instruction semantics. The measurement instrument, sampling frequency, and electrical connections must be recorded before the experiment.

| Experiment | Relationship to verify | What cannot be asserted in advance |
|---|---|---|
| ADD/ADC and result storage | Registers, ALU, carry, SRAM bytes | Physical adder topology |
| SBI/CBI on PB5 | Instruction encoding, I/O address, output driver | Actual delays without measurement |
| CTC/OC and OCF polling | Autonomous timer and software latency | Zero jitter of software-controlled output |
| Sending 0x41 via USART | UDR, shift path, start and stop | Agreement of actual and calculated baud rate |
| SPI/TWI | Data register, hardware state machine, physical signal | Second-channel operation without accessible pins |
| SAR with known Vin | Analog path, result, accuracy | Ideal transfer characteristic |

*Table 18. Proposed experiments for further verification of the expanded model. Not results of completed measurements.*

## Conclusion

The ATmega328PB is an evolution of classical AVR architecture with substantially expanded peripherals while retaining the same main-memory capacity. Its educational engineering value lies in the accessibility of its hardware model: relatively small memory, a manageable register interface, and the ability to trace software actions through machine instructions to signals. Additional hardware timers and interfaces enable more complex autonomous systems, but their benefit depends on pin mapping and resource availability on the specific board.

AVR-09 shows that a complete PB application can be developed, built, and programmed without the Arduino Framework. It also demonstrates the need for independent verification: a software bootloader response may differ from the hardware signature, and an operation designated as a read may modify the initial Flash bytes in a particular version of a software tool.

This article does not claim to replace the official datasheet or establish exhaustive hardware verification of ATmega328PB. It provides an engineering model for subsequent laboratories: architecture → register → instruction → hardware signal → measurement → reproducible conclusion.

## References and reproduction materials

1. Microchip Technology Inc. *ATmega328PB. AVR Microcontroller with Core Independent Peripherals and PicoPower Technology. Complete Datasheet*, DS40001906C, February 2018. [PDF](https://ww1.microchip.com/downloads/en/DeviceDoc/40001906C.pdf). Chapters 4–6, 9–17, 18–29, 30–33, 35–36, 38.
2. Microchip. *ATmega328PB*, official product page and [online datasheet](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-A776416B-6758-4DC9-A76B-3E1A2C264BFC.html). [Product page](https://www.microchip.com/en-us/product/ATmega328PB).
3. Atmel / Microchip. *AT15007: Differences between ATmega328/P and ATmega328PB*, Application Note 42559. [PDF](https://ww1.microchip.com/downloads/en/AppNotes/Atmel-42559-Differences-between-ATmega328P-and-ATmega328PB_ApplicationNote_AT15007.pdf); [pin differences](https://onlinedocs.microchip.com/oxy/GUID-CBDC1838-0100-4F26-A45A-134958193C3B-en-US-4/GUID-6BC8A676-2600-40D5-8552-5A9F6B50C7DF.html).
4. Microchip. ATmega328PB: Memory Programming, [Signature Bytes](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-1CA1F31E-B953-4F6F-8166-716E99FB56EC.html), [Page Size](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-93DE0C10-0938-40B9-BF0C-74517AD57B3E.html), [Fuse Bits](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-C7972027-7588-4DC4-A86A-B6AB9C639317.html).
5. AVR-libc. [Program Space Utilities](https://avrdudes.github.io/avr-libc/avr-libc-user-manual/group__avr__pgmspace.html), [Atomic Blocks](https://avrdudes.github.io/avr-libc/avr-libc-user-manual/group__util__atomic.html). Language and library reference mechanisms.
6. Microchip. [ATmega328P: product page](https://www.microchip.com/en-us/product/ATmega328P) and the corresponding datasheet.
7. Microchip. ATmega328PB, [TWI Features](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-A48B7299-5988-4AD8-9ACD-B4FE48F8DFFB.html).
8. Microchip. ATmega328PB, [PTC Features](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-1D0FB43C-62DA-4552-B428-B7112A7B0DD4.html).
9. Microchip. ATmega328PB, [Errata Rev. A–D](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-77CC4618-339A-4354-99F3-722601AF6F67.html). Check the current documentation and the particular silicon revision.
10. KONTAKTS. AVR-09: ATmega328PB, MPLAB, Codex, and Urboot. [Laboratory](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/8729a3008803b95147281d27017e0932584cb3cd/labs/AVR-09-MPLAB-PB); [protocol](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/8729a3008803b95147281d27017e0932584cb3cd/labs/AVR-09-MPLAB-PB/RESULTS.md); [source code](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/8729a3008803b95147281d27017e0932584cb3cd/labs/AVR-09-MPLAB-PB/main.c); [package copy on Google Drive](https://drive.google.com/drive/folders/11gYCw_7PDfpsmq1ei3IADU-AiRO9Rc6V).
11. AVRDUDE. Version 8.3, [urclock.c](https://github.com/avrdudes/avrdude/blob/v8.3/src/urclock.c). Branch containing the message `en passant forcing reset vector`.
12. A. A. Malachevsky. ISP: How a Microcontroller Is Actually Programmed. [DOI: 10.5281/zenodo.24698554](https://doi.org/10.5281/zenodo.24698554).
13. A. A. Malachevsky. AVR GNU Toolchain 4.0.0: Development Independent of an IDE. [DOI: 10.5281/zenodo.24703519](https://doi.org/10.5281/zenodo.24703519).
14. A. A. Malachevsky. MPLAB for VS Code, OpenAI Codex, and AVR GNU Toolchain 4.0.0. [DOI: 10.5281/zenodo.24710114](https://doi.org/10.5281/zenodo.24710114).
15. [MiniCore](https://github.com/MCUdude/MiniCore), [Urboot](https://github.com/stefanrueger/urboot), [Arduino AVR Core](https://github.com/arduino/ArduinoCore-avr). Source projects for bootloaders and AVR support.

16. Microchip. ATmega328PB, [AVR CPU core architecture, Sec. 9.1](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-3796F3EA-72E7-4987-9D50-8805139A5F2E.html) and [online table of contents](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/index.html).
17. Microchip. ATmega328PB, [register file, Sec. 9.4](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-80B612DF-C219-4442-9233-BD66303261C4.html), [instruction execution timing, Sec. 9.6](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-00885335-14FC-4AFF-9D60-0980181CAE0B.html), [SRAM, Sec. 10.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-0A2A6458-A2D9-4084-85AE-8A44DB0FFBA2.html).
18. Microchip. [AVR Instruction Set Manual](https://onlinedocs.microchip.com/oxy/GUID-0B644D8F-67E7-49E6-82C9-1B2B9ABE6A0D-en-US-23/index.html); [ATmega328PB, Instruction Set Summary](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-D673337B-0269-4C6C-9B06-0B654B905D18.html). Instruction formats and cycle counts for the relevant core.
19. Microchip. ATmega328PB, [GPIO, Sec. 17.2](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-970072BB-8D00-4E13-B003-0575183AD6E8.html).
20. Microchip. ATmega328PB, [16-bit timer registers, Sec. 19.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-E0377935-18F8-4C60-A591-4B3F2F777DAF.html), [Counter Unit, Sec. 19.5](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-7FDBDB2A-6E58-4311-BE4C-CD0A86DEF244.html), [Output Compare, Sec. 19.8](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-37947E0D-CC4C-47CD-86D2-6A531520ED55.html).
21. Microchip. ATmega328PB, [USART block diagram, Sec. 24.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-9E5C22BC-5A8C-4B88-8038-8C5A4F8D8729.html), [transmission, Sec. 24.7](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-94A8B61B-263D-4FD7-995E-8B922E5169CE.html), [reception, Sec. 24.8](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-492CA165-B902-4BAD-B395-DC560B421D27.html).
22. Microchip. ATmega328PB, [SPI, Sec. 23.2](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-EA616601-7803-40A6-99D8-B2409EADEE67.html).
23. Microchip. ATmega328PB, [TWI, Sec. 26.5](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-040DE362-AA2E-4385-A054-BA9237314F22.html).
24. Microchip. ATmega328PB, [ADC, Sec. 28.2](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-AD160391-6A79-47DE-A064-2E438B4A9AA3.html), [starting a conversion, Sec. 28.3](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-4EE9BA73-26C1-4A26-A198-3699FB3F41F1.html).

**Course materials:** [GitHub Arduino-Nano](https://github.com/AIDevelopersMonster/Arduino-Nano) · [AVR video series](https://www.youtube.com/playlist?list=PLVoFIRfTAAI7YuGq114TGkFuOenAWNWje) · [roadmap](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/main/ROADMAP.md).

**Status:** expanded educational revision 0.2 for further review and publication. Structural and functional models, calculated ISA examples, and timing diagrams have been added; the AVR-09 experimental results have not been extended. Publication: [DOI 10.5281/zenodo.24746544](https://doi.org/10.5281/zenodo.24746544). AVR-09 figures and outcomes are taken from the protocol; original binary dumps are not included. The new educational code fragments have not been run separately on hardware.
