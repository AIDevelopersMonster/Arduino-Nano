#include <avr/io.h>
// Urboot's r2 must be saved before the CRT clears registers.
// .init sections fall through; no RET and no stack use.
.section .init0,"ax",@progbits
.global p03_capture_urboot
p03_capture_urboot:
    sts g_urbootR2, r2

// Run after stack setup but before .data/.bss init.
// Handle a watchdog reset without a reset loop.
.section .init3,"ax",@progbits
.global p03_early_watchdog
p03_early_watchdog:
    lds r24, _SFR_MEM_ADDR(MCUSR)
    sts g_rawMcusr, r24
    wdr
    sts _SFR_MEM_ADDR(MCUSR), r1
    ldi r24, (1 << WDCE) | (1 << WDE)
    sts _SFR_MEM_ADDR(WDTCSR), r24
    sts _SFR_MEM_ADDR(WDTCSR), r1
