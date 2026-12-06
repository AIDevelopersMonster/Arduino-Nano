/* KONTAKTS | NANO-03.3H | Timer0 hardware validation | v1.0 candidate
 * ATmega328PB, external 16 MHz, bare metal, no interrupts.
 * D6 OC0A, D5 OC0B, D1 OC4A reference, D4 T0 (input only).
 * Phase code: bit0 D7, bit1 D8, bit2 D11, bit3 D2.
 * Optional external loop: D1 -- 1k resistor -- D4, after ISP removal.
 * Optional 10k pulldown D6 -> GND for stage 9.
 * RUN_EXTERNAL=0 omits phases 14/15. All other phases run once after reset.
 * Completion: phase=0, Timer0 stopped; Timer4 keeps running.
 * Self-check failure: Timer0 stopped, current phase held, no later phases.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL
#error "This lab requires F_CPU=16000000UL"
#endif
#include <stdint.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <util/delay.h>
#if !defined(__AVR_ATmega328PB__)
#error "ATmega328PB required"
#endif
#ifndef RUN_EXTERNAL
#define RUN_EXTERNAL 1
#endif
#define ALL_FLAGS (_BV(TOV0)|_BV(OCF0A)|_BV(OCF0B))
#define CS_DIV64 (_BV(CS01)|_BV(CS00))
#define CS_DIV8 (_BV(CS01))
#define WGM_CTC _BV(WGM01)
#define TOGGLE_A _BV(COM0A0)
#define TOGGLE_B _BV(COM0B0)
#define COM_A_MASK (_BV(COM0A1)|_BV(COM0A0))
#define PHASE_D_MASK (_BV(PORTD7)|_BV(PORTD2))
#define PHASE_B_MASK (_BV(PORTB0)|_BV(PORTB3))

static void wait_ms(uint16_t ms) { while(ms--) _delay_ms(1); }
static void phase(uint8_t v) {
    PORTD = (PORTD & ~PHASE_D_MASK) |
        ((v & 1) ? _BV(PORTD7) : 0) | ((v & 8) ? _BV(PORTD2) : 0);
    PORTB = (PORTB & ~PHASE_B_MASK) |
        ((v & 2) ? _BV(PORTB0) : 0) | ((v & 4) ? _BV(PORTB3) : 0);
}
static void fail(void) {
    TCCR0B = 0;
    for(;;) { }
}
static void expect(uint8_t ok) { if(!ok) fail(); }
static void hardware_init(void) {
    cli();
    clock_prescale_set(clock_div_1);
    UCSR0B=0; UCSR1B=0;
    PRR0 &= ~_BV(PRTIM0); PRR1 &= ~_BV(PRTIM4);
    TIMSK0=0; TIMSK4=0;
    TCCR0B=0; TCCR0A=0; TCCR4B=0; TCCR4A=0;
    TCCR1A=0; TCCR1B=0; TCCR2A=0; TCCR2B=0;
    TCCR3A=0; TCCR3B=0;
    /* Keep D4 an input before enabling any signal on D1. */
    DDRD &= ~_BV(DDD4);
    PORTD &= ~(_BV(PORTD4)|_BV(PORTD5)|_BV(PORTD6)|PHASE_D_MASK|_BV(PORTD1));
    PORTB &= ~PHASE_B_MASK;
    DDRD |= _BV(DDD1)|_BV(DDD2)|_BV(DDD5)|_BV(DDD6)|_BV(DDD7);
    DDRB |= _BV(DDB0)|_BV(DDB3);
    TCNT4=0; OCR4A=999; TCCR4A=_BV(COM4A0);
    TCCR4B=_BV(WGM42)|_BV(CS40); /* 16MHz / (2 * 1000) = 8 kHz */
    phase(0);
}
/* Reinitialize only Timer0. Force both OC latches low in non-PWM mode;
 * FOC is a hardware strobe, not a feature of the HTML model. */
static void timer0(uint8_t wgm,uint8_t a,uint8_t b,uint8_t com,uint8_t cs) {
    TCCR0B=0;
    TCCR0A=wgm|_BV(COM0A1)|_BV(COM0B1);
    TCCR0B=_BV(FOC0A)|_BV(FOC0B);
    TCNT0=0; OCR0A=a; OCR0B=b;
    TIFR0=ALL_FLAGS; /* W1C */
    TCCR0A=wgm|com;
    TCCR0B=cs;
}
static void stage(uint8_t v) { phase(v); wait_ms(300); }
static void stop_then_check_flags(uint8_t expected) {
    TCCR0B=0; wait_ms(2);
    expect((TIFR0 & ALL_FLAGS)==expected);
}
int main(void) {
    hardware_init(); wait_ms(500);
    /* A: Normal; both compare flags set even though B is GPIO. */
    timer0(0,249,124,TOGGLE_A,CS_DIV64); stage(1);
    stop_then_check_flags(ALL_FLAGS);
    TIFR0=_BV(TOV0); /* selective clear: other flags must remain */
    expect((TIFR0 & ALL_FLAGS)==(_BV(OCF0A)|_BV(OCF0B)));
    TIFR0=_BV(OCF0A)|_BV(OCF0B); expect((TIFR0&ALL_FLAGS)==0);
    /* B/C/D: change TOP and clock division. */
    timer0(WGM_CTC,249,124,TOGGLE_A,CS_DIV64); stage(2);
    stop_then_check_flags(_BV(OCF0A)|_BV(OCF0B));
    timer0(WGM_CTC,124,124,TOGGLE_A,CS_DIV64); stage(3);
    timer0(WGM_CTC,124,124,TOGGLE_A,CS_DIV8); stage(4);
    /* E: one counter, two compare units; then unreachable B. */
    timer0(WGM_CTC,249,124,TOGGLE_A|TOGGLE_B,CS_DIV64); stage(5);
    timer0(WGM_CTC,249,255,TOGGLE_A|TOGGLE_B,CS_DIV64); stage(6);
    stop_then_check_flags(_BV(OCF0A));
    /* F: B keeps toggling; A changes between GPIO and OC. */
    timer0(WGM_CTC,249,124,TOGGLE_A|TOGGLE_B,CS_DIV64);
    TCCR0A &= ~COM_A_MASK; PORTD &= ~_BV(PORTD6); stage(7);
    PORTD |= _BV(PORTD6); phase(8); wait_ms(150);
    TCCR0A = (TCCR0A & ~COM_A_MASK)|_BV(COM0A1); wait_ms(150); /* clear */
    TCCR0A |= _BV(COM0A0); wait_ms(150); /* set */
    TCCR0A = (TCCR0A & ~COM_A_MASK)|TOGGLE_A;
    PORTD &= ~_BV(PORTD6); DDRD &= ~_BV(DDD6); stage(9);
    DDRD |= _BV(DDD6);
    /* G: CS=0 holds counter, then resume; PRR freezes peripheral clock. */
    TCCR0B=0; wait_ms(2); uint8_t held=TCNT0; stage(10);
    expect(TCNT0==held);
    TCCR0B=CS_DIV64; stage(11);
    PRR0 |= _BV(PRTIM0); stage(12); /* no Timer0 register access while gated */
    PRR0 &= ~_BV(PRTIM0); stage(13);
#if RUN_EXTERNAL
    /* H: external clock, TOP=3, OCRB=1; 8 kHz / (2*4) = 1 kHz.
       D4 stays input. Ignore switching transients at phase boundaries. */
    timer0(WGM_CTC,3,1,TOGGLE_A|TOGGLE_B,7); stage(14);
    timer0(WGM_CTC,3,1,TOGGLE_A|TOGGLE_B,6); stage(15);
#endif
    TCCR0B=0; phase(0);
    for(;;) { }
}
