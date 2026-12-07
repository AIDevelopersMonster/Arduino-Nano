/* KONTAKTS | NANO-03.5H | Timer2 v1.0 CANDIDATE
 * ATmega328PB, 16 MHz, bare metal, synchronous Timer2 only.
 * One flash, one capture, seven phases, no PWM/IRQ/fuse changes.
 * Logic CH0 D6 reset-window marker; CH1 D9 OC1A reference;
 * CH2 D11 OC2A; CH3 D3 OC2B; CH4 D1 UART TX 9600 8N1;
 * CH5 D8 phase bit1; CH6 D7 bit0; CH7 D4 bit2; common GND.
 * Remove all previous loopbacks. Optional 10k D11 -> GND for P06.
 * P07: repeated PSRASY writes inhibit Timer2 /1024 counting;
 * Timer1 /1024 shares the system clock but not this prescaler.
 * UART internal OK is not proof of physical output signals.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error "ATmega328PB and F_CPU=16000000UL required"
#endif
#include <stdint.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <util/delay.h>

#define FLAGS (_BV(TOV2)|_BV(OCF2A)|_BV(OCF2B))
#define CMP (_BV(OCF2A)|_BV(OCF2B))
#define CTC _BV(WGM21)
#define AB (_BV(COM2A0)|_BV(COM2B0))
#define DIV32 (_BV(CS21)|_BV(CS20))
#define DIV64 _BV(CS22)
#define DIV128 (_BV(CS22)|_BV(CS20))
#define DIV1024 (_BV(CS22)|_BV(CS21)|_BV(CS20))
#define PHASE_D (_BV(PD7)|_BV(PD4))
static uint8_t failures;

static void wait_ms(uint16_t ms) { while(ms--) _delay_ms(1); }
static void tx(char c) {
    while(!(UCSR0A&_BV(UDRE0))) {}
    UDR0=(uint8_t)c;
}
static void str(const char *s) { while(*s) tx(*s++); }
static void num(uint16_t n) {
    char b[5]; uint8_t i=0;
    do { b[i++]=(char)('0'+n%10); n/=10; } while(n);
    while(i) tx(b[--i]);
}
static void phase(uint8_t n) {
    PORTD=(PORTD&~PHASE_D)|((n&1)?_BV(PD7):0)|((n&4)?_BV(PD4):0);
    PORTB=(PORTB&~_BV(PB0))|((n&2)?_BV(PB0):0);
}
static void report(uint8_t p,uint8_t ok,uint16_t a,uint16_t b,uint16_t c) {
    str("P0"); num(p); str(ok?" OK a=":" FAIL a="); num(a);
    str(" b="); num(b); str(" c="); num(c); str("\r\n");
    if(!ok) ++failures;
}
static void t2_reset(void) {
    TCCR2B=0;
    TCCR2A=_BV(COM2A1)|_BV(COM2B1);
    TCCR2B=_BV(FOC2A)|_BV(FOC2B); /* clear OC latches, non-PWM */
    TCCR2A=0;
    PORTB &= ~_BV(PB3); PORTD &= ~(_BV(PD3)|_BV(PD6));
    DDRB |= _BV(PB3); DDRD |= _BV(PD3);
    TCNT2=0; OCR2A=255; OCR2B=255;
    GTCCR=_BV(PSRASY);
    TIFR2=FLAGS;
}
static void begin(uint8_t p) {
    phase(0); t2_reset(); wait_ms(10); phase(p);
}
static void init(void) {
    cli(); clock_prescale_set(clock_div_1);
    UCSR0B=0; UCSR1B=0;
    PRR0 &= ~(_BV(PRUSART0)|_BV(PRTIM1)|_BV(PRTIM2));
    TIMSK1=0; TIMSK2=0;
    TCCR0B=0; TCCR0A=0; TCCR1B=0; TCCR1A=0;
    TCCR2B=0; TCCR2A=0; TCCR3B=0; TCCR3A=0; TCCR4B=0; TCCR4A=0;
    ASSR=0; /* remain synchronous, never enable AS2/EXCLK */
    GTCCR=0;
    PORTD &= ~(_BV(PD1)|_BV(PD3)|_BV(PD6)|PHASE_D);
    PORTB &= ~(_BV(PB0)|_BV(PB1)|_BV(PB3));
    DDRD |= _BV(PD3)|_BV(PD6)|PHASE_D;
    DDRB |= _BV(PB0)|_BV(PB1)|_BV(PB3);
    TCNT1=0; OCR1A=7;
    TCCR1A=_BV(COM1A0);
    TCCR1B=_BV(WGM12)|_BV(CS12)|_BV(CS10);
    /* Reference OC1A: 16MHz/(2*1024*8) = 976.5625 Hz. */
    UCSR0A=0; UBRR0=103;
    UCSR0C=_BV(UCSZ01)|_BV(UCSZ00); UCSR0B=_BV(TXEN0);
    t2_reset(); phase(0);
}
static void ctc(uint8_t p,uint8_t cs,uint8_t com,uint8_t ddr_a,uint8_t gpio_a) {
    begin(p);
    OCR2A=249; OCR2B=124;
    if(gpio_a) PORTB|=_BV(PB3);
    if(!ddr_a) DDRB &= ~_BV(PB3);
    TCCR2A=CTC|com;
    GTCCR=_BV(PSRASY); TCCR2B=cs;
    wait_ms(15);
    uint8_t f=TIFR2&FLAGS;
    report(p,(f==CMP)&&((ASSR&0x7f)==0),OCR2A,OCR2B,f);
    wait_ms(280);
}
int main(void) {
    init(); wait_ms(500);
    str("NANO-03.5H v1.0 SYNC\r\n");
    str("ASSR="); num(ASSR); str("\r\n");
    /* A: actual Normal overflow and selective W1C. */
    begin(1); TCNT2=250; GTCCR=_BV(PSRASY); TCCR2B=DIV64;
    _delay_us(40); TCCR2B=0; _delay_us(2);
    uint8_t n=TCNT2, before=TIFR2&FLAGS;
    TIFR2=_BV(TOV2);
    uint8_t after=TIFR2&FLAGS;
    report(1,n>=3&&n<=6&&before==FLAGS&&after==CMP&&TCNT2==n,n,before,after);
    wait_ms(300);
    /* B: new divisors; C: dual compare and output routing. */
    ctc(2,DIV32,AB,1,0);
    ctc(3,DIV128,AB,1,0);
    ctc(4,DIV64,AB,1,0);
    ctc(5,DIV64,_BV(COM2B0),1,1);
    ctc(6,DIV64,AB,0,0);
    /* F: use /1024 so that 20 us reset cadence is shorter than one tick.
       No TSM or PSRSYNC writes; reference Timer1 remains running.
       Three subwindows: free -> repeated PSRASY -> free. */
    begin(7); OCR2A=7; OCR2B=3;
    TCCR2A=CTC|AB; GTCCR=_BV(PSRASY); TCCR2B=DIV1024;
    wait_ms(100);
    PORTD|=_BV(PD6);
    GTCCR=_BV(PSRASY); uint8_t held=TCNT2;
    for(uint16_t i=0;i<8000;i++) {
        GTCCR=_BV(PSRASY);
        _delay_us(20);
    }
    uint8_t end=TCNT2; PORTD&=~_BV(PD6);
    wait_ms(100);
    report(7,held==end&&((ASSR&0x7f)==0),held,end,ASSR);
    wait_ms(80);
    phase(0); t2_reset();
    str("END failures="); num(failures); str("\r\n");
    for(;;) {} /* reference remains active */
}
