/* NANO-04.6H: manual ABI-safe Timer1 COMPA ISR; same function as GCC COMPB.
 * The counter increment changes SREG, therefore save and restore SREG.
 * D10 high covers the increment and 128 NOP plus CBI, not full ISR.
 */
#include <avr/io.h>
.text
.global TIMER1_COMPA_vect
.type TIMER1_COMPA_vect, @function
TIMER1_COMPA_vect:
    push r24
    in   r24, _SFR_IO_ADDR(SREG)
    push r24
    push r25
    sbi  _SFR_IO_ADDR(PORTB), PB2
    lds  r24, irq_count
    lds  r25, irq_count+1
    adiw r24, 1
    sts  irq_count+1, r25
    sts  irq_count, r24
    .rept 128
    nop
    .endr
    cbi  _SFR_IO_ADDR(PORTB), PB2
    pop  r25
    pop  r24
    out  _SFR_IO_ADDR(SREG), r24
    pop  r24
    reti
.size TIMER1_COMPA_vect, .-TIMER1_COMPA_vect
