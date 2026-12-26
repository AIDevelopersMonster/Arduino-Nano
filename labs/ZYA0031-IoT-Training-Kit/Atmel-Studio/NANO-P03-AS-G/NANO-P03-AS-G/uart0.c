#include "config.h"
#include "uart0.h"
#include <avr/interrupt.h>
#include <math.h>

#define RX_BUF_SIZE 128U
#define RX_BUF_MASK (RX_BUF_SIZE - 1U)

static volatile uint8_t g_rxRing[RX_BUF_SIZE];
static volatile uint8_t g_rxHead = 0;
static volatile uint8_t g_rxTail = 0;

void uart0_init_115200(void) {
    uint8_t s = SREG;
    cli();
    g_rxHead = 0;
    g_rxTail = 0;
    /* F_CPU = 16 МГц, U2X0 = 1 -> UBRR0 = 16 (117647 бод, +2.1%, стандарт Urboot/Arduino) */
    UCSR0A = _BV(U2X0);
    UBRR0H = 0;
    UBRR0L = 16U;
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00); /* 8N1 */
    UCSR0B = _BV(RXEN0) | _BV(TXEN0) | _BV(RXCIE0);
    SREG = s;
}

#ifdef USART0_RX_vect
ISR(USART0_RX_vect)
#else
ISR(USART_RX_vect)
#endif
{
    uint8_t st = UCSR0A;
    uint8_t b  = UDR0;
    if (st & (_BV(FE0) | _BV(DOR0))) {
        return;
    }
    uint8_t next = (uint8_t)((g_rxHead + 1U) & RX_BUF_MASK);
    if (next != g_rxTail) {
        g_rxRing[g_rxHead] = b;
        g_rxHead = next;
    }
}

bool uart0_rx_available(void) {
    return (g_rxHead != g_rxTail);
}

int16_t uart0_getc(void) {
    if (g_rxHead == g_rxTail) return -1;
    uint8_t b = g_rxRing[g_rxTail];
    g_rxTail = (uint8_t)((g_rxTail + 1U) & RX_BUF_MASK);
    return (int16_t)b;
}

void uart0_putc(char c) {
    while (!(UCSR0A & _BV(UDRE0))) {
    }
    UDR0 = (uint8_t)c;
}

void uart0_puts(const char *s) {
    while (*s) {
        uart0_putc(*s++);
    }
}

void uart0_puts_P(const char *progmem_s) {
    char c;
    while ((c = (char)pgm_read_byte(progmem_s++)) != '\0') {
        uart0_putc(c);
    }
}

void uart0_println_P(const char *progmem_s) {
    uart0_puts_P(progmem_s);
    uart0_putc('\r');
    uart0_putc('\n');
}

void uart0_print_u32(uint32_t v) {
    char buf[11];
    uint8_t n = 0;
    if (v == 0UL) {
        uart0_putc('0');
        return;
    }
    while (v > 0UL) {
        buf[n++] = (char)('0' + (v % 10UL));
        v /= 10UL;
    }
    while (n > 0U) {
        uart0_putc(buf[--n]);
    }
}

void uart0_print_i32(int32_t v) {
    if (v < 0L) {
        uart0_putc('-');
        uart0_print_u32((uint32_t)(-(v + 1L)) + 1UL);
    } else {
        uart0_print_u32((uint32_t)v);
    }
}

void uart0_print_2d(uint8_t v) {
    uart0_putc((char)('0' + (v / 10U)));
    uart0_putc((char)('0' + (v % 10U)));
}

static char hex_nibble(uint8_t n) {
    n &= 0x0FU;
    return (n < 10U) ? (char)('0' + n) : (char)('A' + (n - 10U));
}

void uart0_print_hex2(uint8_t v) {
    uart0_putc('0');
    uart0_putc('x');
    uart0_putc(hex_nibble((uint8_t)(v >> 4)));
    uart0_putc(hex_nibble(v));
}

void uart0_print_hex4(uint16_t v) {
    uart0_putc('0');
    uart0_putc('x');
    uart0_putc(hex_nibble((uint8_t)(v >> 12)));
    uart0_putc(hex_nibble((uint8_t)(v >> 8)));
    uart0_putc(hex_nibble((uint8_t)(v >> 4)));
    uart0_putc(hex_nibble((uint8_t)v));
}

void uart0_print_float(float v, uint8_t decimals) {
    if (isnan(v) || isinf(v)) {
        uart0_puts_P(PSTR("0.0"));
        return;
    }
    if (decimals > 3U) decimals = 3U;

    uint32_t mult = 1UL;
    for (uint8_t i = 0; i < decimals; ++i) mult *= 10UL;

    bool neg = (v < 0.0f);
    float av = neg ? -v : v;
    uint32_t scaled = (uint32_t)(av * (float)mult + 0.5f);

    if (neg && scaled > 0UL) {
        uart0_putc('-');
    }

    uint32_t ip = scaled / mult;
    uint32_t fp = scaled % mult;
    uart0_print_u32(ip);

    if (decimals > 0U) {
        uart0_putc('.');
        uint32_t div = mult / 10UL;
        while (div > 0UL) {
            uart0_putc((char)('0' + ((fp / div) % 10UL)));
            div /= 10UL;
        }
    }
}
