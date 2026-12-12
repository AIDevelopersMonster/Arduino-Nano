# NANO-04.6H6 — independent build acceptance
12.12.2026 · KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196

**BUILD ACCEPTED; FLASH NOT WRITTEN; H6 HARDWARE PENDING.** Scope: operator-supplied Windows build archive. [Preregistered experiment](H6-RESEARCH.md).

## Provenance
- Original distributed candidate NANO-04.6H6-v0.1.0.zip, SHA-256 `59ab1a097bbe60c03a944cc1683e5bd7ae56b160f929ff5cb6104d1b97c8b2dc`.
- Operator H6-BUILD-20261212-215831730.zip, 109966 bytes, SHA-256 `9a986b8ba268c595e23f504fded88466acd4ebbe8f0589a8aa4c2ba79a1a64bf`; CRC pass. Source manifest SHA-256 `1d177f1fe4b0a225a0e5fae61f4b5a738d5b2cb6797478ff2ffbcc635f52897a`; all 10 source hashes and bytes agree with distributed source archive. Build receipt BUILD_PASS, upload=false. Local Windows transcript not republished.
- GCC 15.1.0 AVR_8_bit_GNU_Toolchain_4.0.0_52; -Os; ATmega328PB 16 MHz nominal.
- All seven artifact SHA-256 values match build-info.json. Independent HEX parse validates checksum, EOF, no overlaps, 2810 contiguous bytes 0x0000–0x0AF9, below configured Urboot boundary 0x7E80. Independent ELF32 AVR program-header extraction agrees 2810/2810 bytes with HEX. .text 2674, .data 136, .bss 4.
- **Accepted HEX SHA-256:** `c13562a01537fc7489a6d342af05df62773038f336095b0efa5728a8f7d49efe`.
- Independently reran archived service/h6.py --self-test, verify_image.py, verify_build.py and verify_h6.py: four exit codes 0; regenerated foreground receipt equals supplied receipt. Unrelated Python environment spreadsheet warmup warning was emitted on startup; no effect on scripts' results.

## Machine code
- Only strong vectors 11 and 12; linked JMP bytes 0c940002 and 0c946c01 respectively; handler byte addresses 0x0400 and 0x02D8.
- 296 bytes per ISR, both byte-identical; SHA-256 `58fe6acfec117ed0f28f357b573e7ef2cb20234eef7483067328b74aef224eea`. Independently compared exact machine-byte sequence with expected instructions and 128 NOPs.
- Compared prior accepted H5 ISR listing with actual H6 image: only four bytes differ at zero-based offsets 12, 16, 22, 26, due to relocation of irq_count from SRAM 0x0192:0x0193 to 0x0188:0x0189. Timing identical: entry 4, JMP 3, prologue 7, body 142, epilogue 7, RETI 4 = 167; D10 HIGH 140; accept-to-marker 16 cycles.
- Foreground dispatch h6_window 0x0528: `41e059e068e0382f882799273323b1f4`. Exact independent byte comparison of path A (0x0538, loop 0x0542, 44 bytes) and path B (0x0564, loop 0x056E, 60 bytes) passed. 8 NOP versus 8 LDS r18,0x0188; ADIW r24,1, SBIS TIFR3 bit0, RJMP, CLI and clock stops verified.
- Normal iteration A=13 cycles, B=21 cycles; both 11 instructions. Final skip of one-word RJMP subtracts one cycle and one instruction. Nominal overhead O=8 cycles must be validated by masked controls; not a measured result yet.

## Hardware gate
Upload only reviewed HEX using Start-H6.ps1 -Action Upload with the full accepted hash. No recompilation, no fuse/EEPROM/bootloader writes. Existing COM4, D9/CH2, D10/CH3, Logic 2 API port 10430 at 2 MS/s. First run masked controls with -Action Run -Cases 0,1. If both record and physical checks pass and abs(R)<=4, run active cases 2,3. Preserve both archives. If either masked control fails, do not interpret absolute IRQ cost. If active runs disagree, record ANOMALY, not a silicon-specification violation. WDT escape implemented; recovery through existing bootloader after a watchdog reset not independently tested. All physical measurements pending. Original H1–H5 archived data unchanged.
