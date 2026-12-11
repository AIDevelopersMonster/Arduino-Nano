/* No compiler prologue for vector 7. No calls inside probe or ISR.
 * All registers saved to observation buffer via STS without modifying flags.
 * No interrupt nesting. r1 is restored to zero before C ABI return.
 */
#include "probe.h"
.text
.global probe_run
.type probe_run,@function
probe_run:
    cli
    ldi r19, 146
    tst r24
    brne 1f
    ldi r19, 0
1:
    ldi r18, 0x25
    out 0x3f, r18
    ldi r18, 32
    mul r18, r19
    ldi r18, 0x3c
    sts rec+BEFORE+0, r0
    sts rec+BEFORE+1, r1
    sts rec+BEFORE+2, r2
    sts rec+BEFORE+3, r3
    sts rec+BEFORE+4, r4
    sts rec+BEFORE+5, r5
    sts rec+BEFORE+6, r6
    sts rec+BEFORE+7, r7
    sts rec+BEFORE+8, r8
    sts rec+BEFORE+9, r9
    sts rec+BEFORE+10, r10
    sts rec+BEFORE+11, r11
    sts rec+BEFORE+12, r12
    sts rec+BEFORE+13, r13
    sts rec+BEFORE+14, r14
    sts rec+BEFORE+15, r15
    sts rec+BEFORE+16, r16
    sts rec+BEFORE+17, r17
    sts rec+BEFORE+18, r18
    sts rec+BEFORE+19, r19
    sts rec+BEFORE+20, r20
    sts rec+BEFORE+21, r21
    sts rec+BEFORE+22, r22
    sts rec+BEFORE+23, r23
    sts rec+BEFORE+24, r24
    sts rec+BEFORE+25, r25
    sts rec+BEFORE+26, r26
    sts rec+BEFORE+27, r27
    sts rec+BEFORE+28, r28
    sts rec+BEFORE+29, r29
    sts rec+BEFORE+30, r30
    sts rec+BEFORE+31, r31
    in r0, 0x3f
    sts rec+SR_BEFORE, r0
    in r0, 0x3d
    sts rec+SP_BEFORE, r0
    in r0, 0x3e
    sts rec+SP_BEFORE+1, r0
    lds r0, rec+BEFORE
    sei
    nop
.global probe_resume
probe_resume:
    sts rec+AFTER+0, r0
    sts rec+AFTER+1, r1
    sts rec+AFTER+2, r2
    sts rec+AFTER+3, r3
    sts rec+AFTER+4, r4
    sts rec+AFTER+5, r5
    sts rec+AFTER+6, r6
    sts rec+AFTER+7, r7
    sts rec+AFTER+8, r8
    sts rec+AFTER+9, r9
    sts rec+AFTER+10, r10
    sts rec+AFTER+11, r11
    sts rec+AFTER+12, r12
    sts rec+AFTER+13, r13
    sts rec+AFTER+14, r14
    sts rec+AFTER+15, r15
    sts rec+AFTER+16, r16
    sts rec+AFTER+17, r17
    sts rec+AFTER+18, r18
    sts rec+AFTER+19, r19
    sts rec+AFTER+20, r20
    sts rec+AFTER+21, r21
    sts rec+AFTER+22, r22
    sts rec+AFTER+23, r23
    sts rec+AFTER+24, r24
    sts rec+AFTER+25, r25
    sts rec+AFTER+26, r26
    sts rec+AFTER+27, r27
    sts rec+AFTER+28, r28
    sts rec+AFTER+29, r29
    sts rec+AFTER+30, r30
    sts rec+AFTER+31, r31
    in r0, 0x3f
    sts rec+SR_AFTER, r0
    in r0, 0x3d
    sts rec+SP_AFTER, r0
    in r0, 0x3e
    sts rec+SP_AFTER+1, r0
    cli
    clr r1
    ret
.size probe_run, .-probe_run

.global __vector_7
.type __vector_7,@function
__vector_7:
    sts rec+ENTRY+0, r0
    sts rec+ENTRY+1, r1
    sts rec+ENTRY+2, r2
    sts rec+ENTRY+3, r3
    sts rec+ENTRY+4, r4
    sts rec+ENTRY+5, r5
    sts rec+ENTRY+6, r6
    sts rec+ENTRY+7, r7
    sts rec+ENTRY+8, r8
    sts rec+ENTRY+9, r9
    sts rec+ENTRY+10, r10
    sts rec+ENTRY+11, r11
    sts rec+ENTRY+12, r12
    sts rec+ENTRY+13, r13
    sts rec+ENTRY+14, r14
    sts rec+ENTRY+15, r15
    sts rec+ENTRY+16, r16
    sts rec+ENTRY+17, r17
    sts rec+ENTRY+18, r18
    sts rec+ENTRY+19, r19
    sts rec+ENTRY+20, r20
    sts rec+ENTRY+21, r21
    sts rec+ENTRY+22, r22
    sts rec+ENTRY+23, r23
    sts rec+ENTRY+24, r24
    sts rec+ENTRY+25, r25
    sts rec+ENTRY+26, r26
    sts rec+ENTRY+27, r27
    sts rec+ENTRY+28, r28
    sts rec+ENTRY+29, r29
    sts rec+ENTRY+30, r30
    sts rec+ENTRY+31, r31
    in r0, 0x3d
    sts rec+SP_ENTRY, r0
    in r0, 0x3e
    sts rec+SP_ENTRY+1, r0
    lds r0, rec+ENTRY
    push r1
    push r0
    in r0, 0x3f
    sts rec+SR_ENTRY, r0
    push r0
    clr r1
    push r18
    in r0, 0x3d
    sts rec+SP_BODY, r0
    in r0, 0x3e
    sts rec+SP_BODY+1, r0
    in r0, 0x3f
    sts rec+SR_BODY, r0
    sts rec+BODY_R1, r1
    /* Read the six actual live stack bytes. Z is restored from entry
       snapshot (no additional pushes). Offsets 1..6 from current SP. */
    in r30, 0x3d
    in r31, 0x3e
    ldd r0, Z+1
    sts rec+FRAME+0, r0
    ldd r0, Z+2
    sts rec+FRAME+1, r0
    ldd r0, Z+3
    sts rec+FRAME+2, r0
    ldd r0, Z+4
    sts rec+FRAME+3, r0
    ldd r0, Z+5
    sts rec+FRAME+4, r0
    ldd r0, Z+6
    sts rec+FRAME+5, r0
    lds r30, rec+ENTRY+30
    lds r31, rec+ENTRY+31
    sbi 0x05, 1
    ldi r18, 0xff
    inc r18
    sts rec+BODY_R18, r18
    lds r18, rec+COUNT
    inc r18
    sts rec+COUNT, r18
    .rept 160
    nop
    .endr
    cbi 0x05, 1
    pop r18
    pop r0
    out 0x3f, r0
    pop r0
    pop r1
    reti
.size __vector_7, .-__vector_7
