/**
 * @file main.c
 * @date 2026-12-02
 * @brief PB5 blink and UART0 cycle counter
 */

#include <avr/io.h>
#include <avr/pgmspace.h>
#include <stdint.h>

#define F_CPU 16000000UL
#define UART0_BAUD 115200UL
#define UART0_UBRR ((F_CPU + 4UL * UART0_BAUD) / (8UL * UART0_BAUD) - 1UL)
#define TIMER1_COMPARE_100_MS (F_CPU / 64UL / 10UL - 1UL)
#define LED_OFF_TICKS 9U

static void uart0_init(void)
{
    UCSR0B = 0;
    UCSR0A = _BV(U2X0);
    UBRR0H = (uint8_t)(UART0_UBRR >> 8);
    UBRR0L = (uint8_t)UART0_UBRR;
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
}

static void uart0_write_byte(uint8_t byte)
{
    while (!(UCSR0A & _BV(UDRE0))) {
    }
    UDR0 = byte;
}

static void uart0_write_string_P(const char *message)
{
    uint8_t byte;
    while ((byte = pgm_read_byte(message++)) != '\0') {
        uart0_write_byte(byte);
    }
}

static void uart0_write_decimal(uint32_t value)
{
    char digits[10];
    uint8_t length = 0;

    do {
        digits[length++] = '0' + value % 10;
        value /= 10;
    } while (value != 0);

    while (length != 0) {
        uart0_write_byte(digits[--length]);
    }
}

static void timer1_wait_tick(void)
{
    while (!(TIFR1 & _BV(OCF1A))) {
    }
    TIFR1 = _BV(OCF1A);  // Clear the compare flag by writing a one.
}

int main(void)
{
    PORTB &= ~_BV(PORTB5);
    DDRB |= _BV(DDB5);

    uart0_init();
    uart0_write_string_P(PSTR("AVR09 ATmega328PB READY\r\n"));

    TCCR1B = 0;
    TCCR1A = 0;
    TIMSK1 = 0;
    TCNT1 = 0;
    OCR1A = TIMER1_COMPARE_100_MS;
    TIFR1 = _BV(OCF1A);

    PORTB |= _BV(PORTB5);
    TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10);

    for (uint32_t cycle = 1; ; ++cycle) {
        timer1_wait_tick();
        PORTB &= ~_BV(PORTB5);
        for (uint8_t tick = 0; tick < LED_OFF_TICKS; ++tick) {
            timer1_wait_tick();
        }

        // Start the next pulse while reporting the cycle that just ended.
        PORTB |= _BV(PORTB5);
        uart0_write_string_P(PSTR("Cycle "));
        uart0_write_decimal(cycle);
        uart0_write_string_P(PSTR("\r\n"));
    }
}
