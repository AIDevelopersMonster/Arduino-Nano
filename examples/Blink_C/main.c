#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
    DDRB |= (1 << PB5);       // D13: output
    while (1) {
        PORTB |= (1 << PB5);  // LED on
        _delay_ms(100);
        PORTB &= ~(1 << PB5); // LED off
        _delay_ms(900);
    }
}
