/* KONTAKTS | NANO-03.4H | Timer1 A-I | v1.0 candidate
 * ATmega328PB, 16 MHz, bare metal; no IRQ, no PWM.
 * One flash, one Logic 2 capture, 13 numbered phases, then stop.
 * D6 (OC0A/GPIO) -> 1k -> D8 (ICP1)
 * D6 (OC0A/GPIO) -> 1k -> D5 (T1)
 * D5 and D8 remain INPUT throughout; fit resistors AFTER ISP.
 * D9 OC1A, D10 OC1B, optional 10k D9 to GND for DDR test.
 * Phase bits 0..3: D7, D4, D11, D2; UART0 TX D1 9600 8N1.
 * Logic: CH0 D10, CH1 D9, CH2 D11, CH3 D2, CH4 D1,
 *        CH5 D8, CH6 D7, CH7 D4. Common GND.
 * Internal checks are NOT proof of physical OC waveforms.
 * Failed checks log FAIL and continue. No indefinite capture waits.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error "Use ATmega328PB and F_CPU=16000000UL"
#endif
#include <stdint.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <util/delay.h>

#define DIV8  _BV(CS11)
#define DIV64 (_BV(CS11)|_BV(CS10))
#define CTC4  _BV(WGM12)
#define CTC12 (_BV(WGM13)|_BV(WGM12))
#define AB    (_BV(COM1A0)|_BV(COM1B0))
#define CMP   (_BV(OCF1A)|_BV(OCF1B))
#define FLG   (CMP|_BV(TOV1)|_BV(ICF1))
#define PD_PHASE (_BV(PD7)|_BV(PD4)|_BV(PD2))
#define PB_PHASE _BV(PB3)
static uint8_t failures, icp_wire, t1_wire;

static void wait_ms(uint16_t ms) { while(ms--) _delay_ms(1); }
static void tx(char c) {
    while(!(UCSR0A & _BV(UDRE0))) {}
    UDR0 = (uint8_t)c;
}
static void str(const char *s) { while(*s) tx(*s++); }
static void num(uint16_t n) {
    char b[5]; uint8_t i=0;
    do { b[i++]=(char)('0'+n%10); n/=10; } while(n);
    while(i) tx(b[--i]);
}
static void phase(uint8_t p) {
    PORTD=(PORTD & ~PD_PHASE) | ((p&1)?_BV(PD7):0)
          | ((p&2)?_BV(PD4):0) | ((p&8)?_BV(PD2):0);
    PORTB=(PORTB & ~PB_PHASE) | ((p&4)?_BV(PB3):0);
}
static void result(uint8_t p, uint8_t ok, uint16_t a, uint16_t b, uint16_t c) {
    str("P"); if(p<10) tx('0'); num(p);
    str(ok?" OK a=":" FAIL a="); num(a);
    str(" b="); num(b); str(" c="); num(c); str("\r\n");
    if(!ok) ++failures;
    wait_ms(300);
}
static void source_low(void) {
    TCCR0B=0; TCCR0A=0;
    PORTD &= ~_BV(PD6);
    DDRD |= _BV(PD6);
}
/* Hardware stimulus: OC0A, CTC /64 TOP=124 -> 1 kHz, 50%. */
static void source_1khz(void) {
    source_low();
    TCCR0A=_BV(COM0A1);
    TCCR0B=_BV(FOC0A); /* force OC0A low in non-PWM mode */
    TCCR0A=_BV(WGM01)|_BV(COM0A0);
    TCNT0=0; OCR0A=124;
    TIFR0=_BV(OCF0A)|_BV(OCF0B)|_BV(TOV0);
    TCCR0B=_BV(CS01)|_BV(CS00);
}
static void t1_reset(void) {
    TCCR1B=0;
    TCCR1A=_BV(COM1A1)|_BV(COM1B1);
    TCCR1C=_BV(FOC1A)|_BV(FOC1B); /* clear OC latches */
    TCCR1A=0;
    PORTB &= ~(_BV(PB1)|_BV(PB2));
    DDRB |= _BV(PB1)|_BV(PB2);
    TCNT1=0; OCR1A=65535; OCR1B=65535;
    TIFR1=FLG;
}
static void begin(uint8_t p) {
    t1_reset(); source_low(); phase(0); wait_ms(10);
    TIFR1=FLG; phase(p);
}
static void init(void) {
    cli(); clock_prescale_set(clock_div_1);
    UCSR0B=0; UCSR1B=0;
    PRR0 &= ~(_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRUSART0));
    TIMSK0=0; TIMSK1=0;
    TCCR0A=0; TCCR0B=0; TCCR1A=0; TCCR1B=0;
    TCCR2A=0; TCCR2B=0; TCCR3A=0; TCCR3B=0; TCCR4A=0; TCCR4B=0;
    ACSR=_BV(ACD); /* ACIC=0; physical ICP1 input */
    /* Set input direction before enabling the common stimulus.
       Pull-ups make missing wires detectable, not floating. */
    DDRB &= ~_BV(PB0); DDRD &= ~_BV(PD5);
    PORTB |= _BV(PB0); PORTD |= _BV(PD5);
    PORTB &= ~(_BV(PB1)|_BV(PB2)|PB_PHASE);
    PORTD &= ~(PD_PHASE|_BV(PD6));
    DDRB |= _BV(PB1)|_BV(PB2)|PB_PHASE;
    DDRD |= PD_PHASE|_BV(PD6);
    source_low(); phase(0);
    UCSR0A=0; UBRR0=103; /* 9600 8N1 at nominal 16 MHz */
    UCSR0C=_BV(UCSZ01)|_BV(UCSZ00); UCSR0B=_BV(TXEN0);
}
static void check_wires(void) {
    source_low(); wait_ms(2);
    uint8_t lo_icp=!(PINB&_BV(PB0)), lo_t1=!(PIND&_BV(PD5));
    PORTD|=_BV(PD6); wait_ms(2);
    icp_wire=lo_icp && (PINB&_BV(PB0));
    t1_wire=lo_t1 && (PIND&_BV(PD5));
    source_low(); wait_ms(2);
    str("LOOP ICP="); num(icp_wire); str(" T1="); num(t1_wire); str("\r\n");
}
/* CTC 4, dual outputs, selectable COM/DDR on A. */
static void ctc(uint8_t p, uint16_t a, uint16_t b, uint8_t com, uint8_t drive_a) {
    begin(p); OCR1A=a; OCR1B=b;
    if(!drive_a) DDRB &= ~_BV(PB1);
    TCCR1A=com; TCCR1B=CTC4|DIV8;
    wait_ms(4);
    uint8_t f=TIFR1&FLG;
    result(p,(f&(CMP|_BV(TOV1)))==CMP,OCR1A,OCR1B,f);
}
/* Read ICR1 only after ICF1; timeout prevents stalling on missing wire. */
static uint8_t capture(uint16_t *value) {
    for(uint16_t k=0;k<6000;k++) {
        if(TIFR1&_BV(ICF1)) { *value=ICR1; return 1; }
        _delay_us(1);
    }
    return 0;
}
/* E: two rising edges; F: rising/falling; I: across wrap.
   Use actual ICR1 values; delta calculated modulo 65536. */
static void capture_pair(uint8_t p, uint8_t width, uint8_t wrap) {
    begin(p);
    uint16_t a=65535,b=65535,d=65535;
    uint8_t ok=0;
    TCNT1=wrap?65350:0;
    TCCR1B=_BV(ICES1)|DIV64; TIFR1=FLG;
    source_1khz();
    if(icp_wire && capture(&a)) {
        if(width) TCCR1B=DIV64; /* falling edge, same clock */
        TIFR1=_BV(ICF1);
        if(capture(&b)) {
            d=(uint16_t)(b-a);
            uint16_t target=width?125:250;
            ok=(d>=target-1 && d<=target+1);
            if(wrap) ok=ok && (b<a) && (TIFR1&_BV(TOV1));
        }
    }
    TCCR1B=0;
    result(p,ok,a,b,d);
    source_low();
}
int main(void) {
    init(); wait_ms(500); str("NANO-03.4H v1.0 A-I\r\n");
    check_wires();

    /* A: direct counter read after a nominal 1 ms CPU delay. */
    begin(1); TCCR1B=DIV64; _delay_ms(1); TCCR1B=0;
    uint16_t n=TCNT1;
    result(1,n>=248 && n<=252,n,250,TIFR1&FLG);

    /* B: 1 kHz and 500 Hz; C: phase control and output routing. */
    ctc(2,999,499,AB,1);
    ctc(3,1999,999,AB,1);
    ctc(4,999,249,AB,1);
    ctc(5,999,749,AB,1);
    ctc(6,999,749,_BV(COM1B0),1); /* A GPIO low, B continues */
    ctc(7,999,749,AB,0);         /* A DDR off; B continues */

    /* D: preload near MAX, selective W1C; counter must not change. */
    begin(8); TCNT1=65530; TCCR1B=DIV64;
    _delay_us(40); TCCR1B=0; _delay_us(2);
    uint16_t before_n=TCNT1;
    uint8_t before_f=TIFR1&FLG;
    TIFR1=_BV(TOV1);
    uint8_t after_f=TIFR1&FLG;
    result(8,before_n>=3 && before_n<=6 &&
           (before_f&(CMP|_BV(TOV1)))==(CMP|_BV(TOV1)) &&
           (after_f&(CMP|_BV(TOV1)))==CMP &&
           TCNT1==before_n,before_n,before_f,after_f);

    capture_pair(9,0,0); /* E: period ~250 ticks */
    capture_pair(10,1,0); /* F: high width ~125 ticks */

    /* G: exactly five rising T1 edges from independent GPIO source. */
    begin(11); TCCR1B=7;
    for(uint8_t i=0;i<5;i++) {
        PORTD|=_BV(PD6); wait_ms(5);
        PORTD&=~_BV(PD6); wait_ms(5);
    }
    n=TCNT1; wait_ms(5); uint16_t held=TCNT1; TCCR1B=0;
    result(11,t1_wire && n==5 && held==5,n,held,5);

    /* H: mode 12: ICR1 is TOP; input capture is disconnected.
       Set WGM before writing ICR1. Drive ICP1 with real 1 kHz pulses. */
    begin(12); TCCR1B=CTC12; ICR1=999; OCR1A=249; OCR1B=749;
    TCCR1A=AB; TIFR1=FLG;
    TCCR1B=CTC12|DIV8; source_1khz(); wait_ms(4);
    uint16_t top=ICR1, count=TCNT1; uint8_t f=TIFR1&FLG;
    result(12,icp_wire && top==999 && count<=999 &&
           (f&(CMP|_BV(ICF1)|_BV(TOV1)))==(CMP|_BV(ICF1)),top,count,f);

    capture_pair(13,0,1); /* I: same period, crosses 65535->0 */
    t1_reset(); source_low(); phase(0);
    str("END failures="); num(failures); str("\r\n");
    for(;;) {}
}
