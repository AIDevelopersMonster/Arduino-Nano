/* Fixed foreground instruction sequences. AVR-GCC ABI: protect/force in r24;
 * only call-clobbered registers; r1 zero; normal ISR preserves context.
 * Markers indicate observation windows, not the exact start/end of CLI.
 * Both waits are bounded by Timer3 overflow (watchdog backstop in C).
 */
#include <avr/io.h>
.text
.macro START2
    ldi r20,(1<<CS22)
    sts _SFR_MEM_ADDR(TCCR2B),r20
.endm
.macro STOP2
    sts _SFR_MEM_ADDR(TCCR2B),r1
.endm
.macro SNAP2
    lds r20,lab_irq
    sts lab_close_irq,r20
    in r20,_SFR_IO_ADDR(TIFR2)
    andi r20,(1<<OCF2A)
    sts lab_close_flag,r20
.endm
.macro WAITFLAG success,fail
1:
    sbic _SFR_IO_ADDR(TIFR2),OCF2A
    rjmp \success
    sbis _SFR_IO_ADDR(TIFR3),TOV3
    rjmp 1b
    rjmp \fail
.endm
.macro RACE name,kind
.global \name
.type \name,@function
\name:
    in r19,_SFR_IO_ADDR(SREG)
    mov r18,r24
    tst r18
    breq 2f
    cli
2:
    sbi _SFR_IO_ADDR(PORTB),PB1
    lds r24,lab_x
    START2
    tst r18
    brne 4f
3:
    lds r20,lab_irq
    tst r20
    brne 5f
    sbis _SFR_IO_ADDR(TIFR3),TOV3
    rjmp 3b
    rjmp 9f
4:
    WAITFLAG 5f,9f
5:
    STOP2
.if \kind == 0
    lds r25,lab_x+1
.elseif \kind == 1
    inc r24
    sts lab_x,r24
    clr r25
.else
    sts lab_x,r1
    clr r25
.endif
    sts lab_copy,r24
    sts lab_copy+1,r25
    SNAP2
    cbi _SFR_IO_ADDR(PORTB),PB1
    out _SFR_IO_ADDR(SREG),r19
    ret
9:
    STOP2
    ldi r20,1
    sts lab_fault,r20
    cbi _SFR_IO_ADDR(PORTB),PB1
    out _SFR_IO_ADDR(SREG),r19
    ret
.size \name,.-\name
.endm
RACE race_read,0
RACE race_rmw,1
RACE race_exchange,2

.global restore_probe
.type restore_probe,@function
restore_probe:
    in r19,_SFR_IO_ADDR(SREG)
    cli
    sbi _SFR_IO_ADDR(PORTB),PB1
    START2
    WAITFLAG 5f,9f
5:
    STOP2
    SNAP2
    cbi _SFR_IO_ADDR(PORTB),PB1
    tst r24
    brne 6f
    out _SFR_IO_ADDR(SREG),r19
    in r20,_SFR_IO_ADDR(SREG)
    rjmp 7f
6:
    sei
    in r20,_SFR_IO_ADDR(SREG)
7:
    andi r20,0x80
    sts lab_after_i,r20
    ret
9:
    STOP2
    ldi r20,1
    sts lab_fault,r20
    cbi _SFR_IO_ADDR(PORTB),PB1
    out _SFR_IO_ADDR(SREG),r19
    ret
.size restore_probe,.-restore_probe
