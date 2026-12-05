#include <avr/io.h>
#define COMPARE_VALUE 7999

void setup() {
    noInterrupts();
    TCCR1A = 0;
    TCCR1B = 0;
    TIMSK1 = 0;
    DDRB |= _BV(PB1);
    TCNT1 = 0;
    OCR1A = COMPARE_VALUE;
    TCCR1A = _BV(COM1A0);
    TCCR1B = _BV(WGM12) | _BV(CS10);
}

void loop() {
    // CPU does not control GPIO.
}
