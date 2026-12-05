#include <avr/io.h>
#define HALF_DELAY_US 500

void setup() {
    DDRB |= _BV(PB1);
    PORTB &= ~_BV(PB1);
    noInterrupts();
}

void loop() {
    for (;;) {
        asm volatile("sbi %0, %1" : : "I" (_SFR_IO_ADDR(PORTB)), "I" (PB1) : "memory");
#if HALF_DELAY_US > 0
        delayMicroseconds(HALF_DELAY_US);
#endif
        asm volatile("cbi %0, %1" : : "I" (_SFR_IO_ADDR(PORTB)), "I" (PB1) : "memory");
#if HALF_DELAY_US > 0
        delayMicroseconds(HALF_DELAY_US);
#endif
    }
}
