/* KONTAKTS NANO-04.8H / AVRATOM/1 v0.1.0.
 * A.A. Malachevsky, ORCID 0009-0008-6009-3196.
 * SRAM races with real one-shot Timer2 COMPA, Timer1 COMPA for hardware merging.
 * D9 observation window (H6: hardware OC1A); D10 ISR body marker.
 * Timer3 timeout, watchdog backstop. UART only outside experimental window.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error ATmega328PB 16 MHz required
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <util/delay_basic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define SBI(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CBI(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define ALWAYS static inline __attribute__((always_inline))

_Static_assert(TIMER2_COMPA_vect_num==7 && TIMER1_COMPA_vect_num==11,"IRQ vector map");
_Static_assert(_SFR_IO_ADDR(PORTB)==5 && _SFR_IO_ADDR(SREG)==0x3f,"I/O map");
_Static_assert(_SFR_IO_ADDR(TIFR2)==0x17 && _SFR_IO_ADDR(TIFR3)==0x18,"Flag map");
_Static_assert(OCF2A==1 && OCIE2A==1 && CS22==2,"Timer2 bit map");
volatile uint16_t lab_x,lab_copy;
volatile uint8_t lab_irq,lab_loss,lab_fault,lab_close_irq,lab_close_flag,lab_after_i;
static volatile uint8_t policy; /* 0 increment, 1 boolean flag, 2 saturating count */
extern void race_read(uint8_t protect);
extern void race_rmw(uint8_t protect);
extern void race_exchange(uint8_t protect);
extern void restore_probe(uint8_t force_on);
ALWAYS void body(void){
    SBI(PORTB,PB2);
    ++lab_irq;
    if(policy==1){
        if(lab_x)++lab_loss;
        lab_x=1;
    }else if(policy==2){
        if(lab_x>=255u)++lab_loss;
        else ++lab_x;
    }else ++lab_x;
    _delay_loop_2(128);
    CBI(PORTB,PB2);
}
ISR(TIMER2_COMPA_vect){TIMSK2=0;TCCR2B=0;body();}
ISR(TIMER1_COMPA_vect){TIMSK1=0;TCCR1B=0;body();}
static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void puts0(const char *s){while(*s)tx(*s++);}
static void num(uint16_t n){char b[6];utoa((unsigned)n,b,10);puts0(b);}
static void val(uint16_t n){tx(' ');num(n);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');puts0(s);tx('\n');}
static void clocks_off(void){TCCR0B=0;TCCR1B=0;TCCR2B=0;}
static void stop_all(void){
    cli();EIMSK=0;PCICR=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    clocks_off();TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;GTCCR=0;
    TIFR0=7;TIFR1=39;TIFR2=7;TIFR3=39;TIFR4=39;EIFR=3;PCIFR=15;
    CBI(PORTB,PB1);CBI(PORTB,PB2);
}
static void init(void){
    cli();MCUSR=0;wdt_disable();clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;DIDR0=0;DIDR1=0;ACSR=_BV(ACD);ASSR=0;
    stop_all();DDRB|=_BV(DDB1)|_BV(DDB2);
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}

static uint8_t expired(void){return !!(TIFR3&_BV(TOV3));}
static void wait_irq(uint8_t n){
    while(lab_irq<n&&!expired()){}
    if(lab_irq!=n||expired())lab_fault|=2;
}
static void prepare2(void){
    TCCR2B=0;TCNT2=0;OCR2A=15;
    TIFR2=_BV(OCF2A);TIMSK2=_BV(OCIE2A);
}
static void snapshot2(void){
    lab_close_irq=lab_irq;
    lab_close_flag=(uint8_t)(TIFR2&_BV(OCF2A));
}
static uint8_t run_case(uint16_t seq,uint8_t mode){
    stop_all();
    if((MCUCR&_BV(IVSEL))||(ASSR&(_BV(AS2)|_BV(EXCLK))))return 0;
    lab_x=mode<=1?255u:mode<=3?7u:mode<=5?2u:mode==11?254u:0u;
    lab_copy=65535u;lab_irq=0;lab_loss=0;lab_fault=0;
    lab_close_irq=0;lab_close_flag=0;lab_after_i=0;
    policy=mode==6?1:((mode==4||mode==5||mode==7||mode==11)?2:0);
    uint16_t window=0,tcnt1_end=0;
    uint8_t oc1a_low=1;
    TCNT3=0;TIFR3=39;
    wdt_reset();wdt_enable(WDTO_250MS);
    TCCR3B=_BV(CS30); /* one-overflow timeout */
    if(mode<=5){
        prepare2();sei();
        if(mode<=1)race_read(mode&1u);
        else if(mode<=3)race_rmw(mode&1u);
        else race_exchange(mode&1u);
        wait_irq(1);
    }else if(mode==6||mode==7||mode==11){
        /* Same three independently armed requests; no event inferred from a single flag. */
        sei();SBI(PORTB,PB1);
        for(uint8_t i=1;i<=3&&!lab_fault;i++){
            prepare2();TCCR2B=_BV(CS22);wait_irq(i);
        }
        cli();snapshot2();lab_copy=lab_x;lab_x=0;
        CBI(PORTB,PB1);sei();
    }else if(mode==8){
        /* I=0, Timer1 mode 4 /1. Force OC1A low while stopped, then toggle.
           4 compare transitions at nominal period 1024 cycles, independently
           observed on D9; Timer3 bounds the window. No inference from OCF alone. */
        TCNT1=0;OCR1A=1023;
        TCCR1A=_BV(COM1A1);TCCR1C=_BV(FOC1A);
        TCCR1A=_BV(COM1A0);
        TIFR1=_BV(OCF1A);TIMSK1=_BV(OCIE1A);
        TCNT3=0;TIFR3=_BV(TOV3);
        TCCR1B=_BV(WGM12)|_BV(CS10);
        while(TCNT3<4608u&&!expired()){}
        TCCR1B=0;window=TCNT3;tcnt1_end=TCNT1;
        lab_close_irq=lab_irq;lab_close_flag=(uint8_t)(TIFR1&_BV(OCF1A));
        oc1a_low=(uint8_t)!(PINB&_BV(PB1));
        TCCR1A=0;
        if(!oc1a_low||window<4352u||window>4864u||!lab_close_flag||expired())lab_fault|=4;
        if(!lab_fault){sei();wait_irq(1);}
    }else{
        /* I=0 at entry. Actual OUT SREG or SEI in assembly, not simulated. */
        prepare2();restore_probe(mode==10);
        if(mode==10)wait_irq(1);
    }
    if(mode!=9&&mode!=10)lab_after_i=(uint8_t)(SREG&_BV(SREG_I));
    cli();TCCR3B=0;clocks_off();wdt_disable();
    uint16_t tail=TCNT3;
    uint8_t end_flag=(uint8_t)((mode==8?TIFR1:TIFR2)&_BV(OCF2A));
    uint8_t end_mask=(uint8_t)((mode==8?TIMSK1:TIMSK2)&_BV(OCIE2A));
    uint8_t end_pins=(uint8_t)(PINB&6u);
    if(expired())lab_fault|=8;
    stop_all();
    /* mode, copy, x, irq, loss, fault, close_irq, close_flag, I,
       end_flag, end_mask, end_pins, tail, compare_window, TCNT1, OC1A low */
    num(seq);puts0(" OK");val(mode);val(lab_copy);val(lab_x);val(lab_irq);
    val(lab_loss);val(lab_fault);val(lab_close_irq);val(lab_close_flag);
    val(lab_after_i);val(end_flag);val(end_mask);val(end_pins);val(tail);
    val(window);val(tcnt1_end);val(oc1a_low);tx('\n');return 1;
}
static uint8_t number(const char *p,uint16_t *out){
    if(!p||!*p)return 0;
    uint32_t v=0;
    for(;*p;++p){if(*p<'0'||*p>'9')return 0;v=v*10u+(uint8_t)(*p-'0');if(v>65535UL)return 0;}
    *out=(uint16_t)v;return 1;
}
static void execute(char *line){
    char *t[4],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<4){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,m=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>3){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRATOM/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
    }
    if(k==3&&!strcmp(t[1],"PROBE")&&number(t[2],&m)&&m<=11){
        if(!run_case(s,(uint8_t)m))reply(s,"ERR PRECONDITION");
        return;
    }
    reply(s,"ERR SYNTAX_OR_RANGE");
}
int main(void){
    init();char line[96];uint8_t len=0,bad=0;
    for(;;){
        if(!(UCSR0A&_BV(RXC0)))continue;
        uint8_t status=UCSR0A,c=UDR0;
        if(status&(_BV(FE0)|_BV(DOR0)|_BV(UPE0)))bad=1;
        if(c=='\n'){
            if(bad)reply(0,"ERR FRAME");else{line[len]=0;execute(line);}
            len=0;bad=0;continue;
        }
        if(bad)continue;
        if((c<32&&c!='\r'&&c!='\t')||c>126||len>=sizeof(line)-1)bad=1;
        else line[len++]=(char)c;
    }
}
