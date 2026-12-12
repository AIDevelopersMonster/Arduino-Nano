# NANO-04.6H — independent build acceptance
12.12.2026 · KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196

**BUILD ACCEPTED; FLASH NOT WRITTEN; PHYSICAL TESTS PENDING.** Scope: operator-supplied Windows build archive, not hardware acceptance.

- Source revision: [cbb1018f39dc492ac728b79015eabca2bc0b8816](https://github.com/AIDevelopersMonster/Arduino-Nano/commit/cbb1018f39dc492ac728b79015eabca2bc0b8816).
- Operator archive: BUILD-20261212-211506414.zip, 108568 bytes, SHA-256 `b8908739f34c20b24db0d5ad178f46074b83d719675015d473d4f84773f433c8`. ZIP CRC pass. The original archive/transcript are retained by operator, not republished here (contains local host/user metadata).
- Toolchain: AVR_8_bit_GNU_Toolchain_4.0.0_52, GCC 15.1.0, -Os, ATmega328PB, F_CPU=16000000UL.
- Operator receipt: BUILD_PASS, upload=false, run=false.
- Eight archived source files match exact Git blobs of the pinned revision (8/8); artifact SHA-256 match build-info.json (7/7).
- Independent Intel HEX parse: checksums, EOF, no duplicate address; all 2678 bytes contiguous 0x0000–0x0A75; below configured verified Urboot boundary 0x7E80. Independent ELF32 AVR (e_machine=83) PT_LOAD extraction matches HEX 2678/2678 bytes; .text 2532, .data 146, .bss 4 bytes.
- Verified HEX SHA-256: `2921b75623538749846936b9c2667e1ca3dbdb71c03eb4ea8bd98cfe1da2b00a`.
- Vector 11, byte 0x002C: 0c 94 00 02 -> handler byte 0x0400. Vector 12, byte 0x0030: 0c 94 6c 01 -> handler byte 0x02D8.
- Extracted ISR instruction bytes from the verified image: both 296 bytes, exactly identical; SHA-256 of either ISR `e12ad43ec85aa8d445abe433b9e7536da4d92e62726ca3304c7131857c8e449f`. Independent opcode decoding: 144 instructions each, including 128 NOPs. Equal machine code is limited to this linked build and selected ISR functions, excluding vector instructions and placement.
- Independent Python synthetic host self-test from exact archived source: exit 0, SELFTEST PASS (synthetic only).

| Stage | ASM cycles | GCC cycles |
|---|---:|---:|
| Hardware entry | 4 | 4 |
| JMP | 3 | 3 |
| Prologue | 7 | 7 |
| Body including markers | 142 | 142 |
| Epilogue | 7 | 7 |
| RETI | 4 | 4 |
| Total | 167 | 167 |
| D10 HIGH | 140 | 140 |
| Accept to D10 rise | 16 | 16 |

Both handlers save r24, SREG via r24, r25, increment SRAM count at 0x0192:0x0193, execute 128 NOPs, and restore r25, SREG and r24. Three PUSH bytes plus hardware return address two bytes, five bytes of stack for this ISR excluding any preexisting main frame. Neither touches R0/R1. At nominal 16 MHz, full IRQ 10.4375 us, marker HIGH 8.75 us, accept to marker 1 us (before adding event-to-accept delay and physical pin/measurement effects).

Next: upload the independently verified HEX with Urboot and verified hash, then H1 WEB at 2 MS/s with legacy CH2=D9/OC1A, CH3=D10/ISR. Expected reference inter-edge spacing 64 us, D10 high about 8.75 us quantized to 0.5 us samples, no inferred coalescence; boundary pending possible. Absolute sub-sample timing/jitter and physical acceptance remain open. No new firmware source edits in this acceptance.
