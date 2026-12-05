#include <avr/io.h>
#define HALF_DELAY_US 500

void setup() {
    DDRB |= _BV(PB1);
    PORTB &= ~_BV(PB1);
    noInterrupts();
}

void loop() {
    for (;;) {
        PORTB |= _BV(PB1);
#if HALF_DELAY_US > 0
        delayMicroseconds(HALF_DELAY_US);
#endif
        PORTB &= ~_BV(PB1);
#if HALF_DELAY_US > 0
        delayMicroseconds(HALF_DELAY_US);
#endif
    }
}
