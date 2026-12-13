/* H7: both Timer2 COMPA and Timer1 COMPA flags already pending, I=0.
 * A records GPIOR0==1; B records ==3. No claim about subcycle timing.
 * SBI has no SREG side effect. ISR handlers do not write GPIOR0.
 */
#include <avr/io.h>
.text
.global h7_probe
.type h7_probe,@function
h7_probe:
    sei
    sbi _SFR_IO_ADDR(GPIOR0),0
    sbi _SFR_IO_ADDR(GPIOR0),1
    cli
    ret
.size h7_probe, .-h7_probe
