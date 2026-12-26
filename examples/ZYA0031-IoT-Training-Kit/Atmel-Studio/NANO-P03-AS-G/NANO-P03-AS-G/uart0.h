#ifndef NANO_P03_UART0_H
#define NANO_P03_UART0_H

#include <stdint.h>
#include <stdbool.h>
#include <avr/pgmspace.h>

void uart0_init_115200(void);
void uart0_putc(char c);
void uart0_puts(const char *s);
void uart0_puts_P(const char *progmem_s);
void uart0_println_P(const char *progmem_s);
void uart0_print_u32(uint32_t v);
void uart0_print_i32(int32_t v);
void uart0_print_2d(uint8_t v);
void uart0_print_hex2(uint8_t v);
void uart0_print_hex4(uint16_t v);
void uart0_print_float(float v, uint8_t decimals);

bool uart0_rx_available(void);
int16_t uart0_getc(void);

#endif /* NANO_P03_UART0_H */
