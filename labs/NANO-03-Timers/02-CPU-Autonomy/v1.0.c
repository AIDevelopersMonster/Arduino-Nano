/* KONTAKTS | NANO-03.2 v1.0 | reconstructed from session source */
#include <avr/sleep.h>
#include <stdint.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#if !defined(__AVR_ATmega328PB__)
#error "ATmega328PB required"
#endif
static void hardware_init(void) {
 cli(); clock_prescale_set(clock_div_1);
 UCSR0B=0; UCSR1B=0; PRR0=0; PRR1=0;
 TIMSK0=0; TIMSK1=0; TIMSK2=0; TIMSK3=0; TIMSK4=0;
 TCCR0A=0; TCCR0B=0; TCCR1A=0; TCCR1B=0;
 TCCR2A=0; TCCR2B=0; TCCR3A=0; TCCR3B=0; TCCR4A=0; TCCR4B=0;
 ASSR=0; PORTB=0; PORTD=_BV(PORTD2);
 DDRB=_BV(DDB0)|_BV(DDB1)|_BV(DDB3);
 DDRD=_BV(DDD1)|_BV(DDD2)|_BV(DDD4)|_BV(DDD6)|_BV(DDD7);
 TCNT0=0; OCR0A=249; TCCR0A=_BV(COM0A0)|_BV(WGM01);
 TCNT1=0; OCR1A=7999; TCCR1A=_BV(COM1A0);
 TCNT2=0; OCR2A=124; TCCR2A=_BV(COM2A0)|_BV(WGM21);
 TCNT3=0; OCR3A=1999; OCR3B=1999; TCCR3A=_BV(COM3B0);
 TCNT4=0; OCR4A=999; TCCR4A=_BV(COM4A0);
 TCCR0B=_BV(CS01)|_BV(CS00);
 TCCR1B=_BV(WGM12)|_BV(CS10);
 TCCR2B=_BV(CS21)|_BV(CS20);
 TCCR3B=_BV(WGM32)|_BV(CS30);
 TCCR4B=_BV(WGM42)|_BV(CS40);
}
static volatile uint32_t result=1;
static void workload(uint16_t iterations) {
 uint32_t x=result;
 for(uint16_t i=0;i<iterations;i++) {
 x=x*1664525UL+1013904223UL; x^=x>>13; x^=x<<7;
 }
 result=x;
}
int main(void) {
 hardware_init();
 PORTD &= ~(_BV(PORTD7)|_BV(PORTD4));
 for(uint16_t i=0;i<64;i++){PINB=_BV(PINB0);workload(64);}
 PORTD |= _BV(PORTD7);
 for(uint8_t block=0;block<16;block++){
 for(uint8_t i=0;i<16;i++){PINB=_BV(PINB0);workload(16);}
 for(uint8_t i=0;i<16;i++){PINB=_BV(PINB0);workload(128);}
 }
 PORTB &= ~_BV(PORTB0);
 PORTD &= ~_BV(PORTD7); PORTD |= _BV(PORTD4);
 cli(); set_sleep_mode(SLEEP_MODE_IDLE); sleep_enable();
 for(;;) sleep_cpu();
}
