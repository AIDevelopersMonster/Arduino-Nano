/* KONTAKTS NANO-04.5H AVRCXT/1 v0.1.0; separate from 04.4H.
 * Instrumented snapshots, not arbitrary CPU halt. UART polling, 16MHz.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error Target ATmega328PB 16MHz required
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <util/delay_basic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "probe.h"
#define SETBIT(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CLRBIT(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
_Static_assert(TIMER2_COMPA_vect_num==7 && TIMER2_COMPB_vect_num==8,"IRQ vectors");
_Static_assert(_SFR_MEM_ADDR(TIMSK2)==0x70 && _SFR_MEM_ADDR(TIFR2)==0x37,"Timer2 IRQ map");
_Static_assert(_SFR_IO_ADDR(SREG)==0x3f && _SFR_IO_ADDR(SPL)==0x3d && _SFR_IO_ADDR(SPH)==0x3e && _SFR_IO_ADDR(PORTB)==5,"ASM I/O map");
volatile uint8_t rec[REC_SIZE];
extern void probe_run(uint8_t mode);

/* Ordinary compiler-generated handler. Entry registers and PC frame are
 * intentionally not captured here: C begins after its generated prologue. */
ISR(TIMER2_COMPB_vect){
    rec[SR_BODY]=SREG;
    rec[SP_BODY]=SPL;
    rec[SP_BODY+1]=SPH;
    SETBIT(PORTB,PB1);
    ++rec[COUNT];
    _delay_loop_2(40u);
    CLRBIT(PORTB,PB1);
}
static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void puts0(const char *s){while(*s)tx(*s++);}
static void num(uint16_t n){char b[6];utoa((unsigned)n,b,10);puts0(b);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');puts0(s);tx('\n');}
static void value(uint16_t n){tx(' ');num(n);}

static void stop_all(void){
    cli();EIMSK=0;PCICR=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;GTCCR=0;
    TIFR0=7;TIFR1=39;TIFR2=7;TIFR3=39;TIFR4=39;
    EIFR=3;PCIFR=15;
    CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);CLRBIT(DDRB,DDB3);CLRBIT(PORTB,PB3);
}
static void init(void){
    cli();MCUSR=0;wdt_disable();clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;DIDR0=0;DIDR1=0;ACSR=_BV(ACD);ASSR=0;
    CLRBIT(DDRB,DDB0);SETBIT(PORTB,PB0);
    DDRE&=(uint8_t)~5u;PORTE|=5u; /* weak pull-ups only; ICP always inputs */
    stop_all();DDRD&=3u;PORTD&=3u;SETBIT(DDRB,DDB1);SETBIT(DDRB,DDB2);
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}
static uint8_t number(const char *p,uint16_t *out){
    if(!p||!*p)return 0;
    uint8_t base=10;
    if(p[0]=='0'&&(p[1]=='x'||p[1]=='X')){base=16;p+=2;}
    if(!*p)return 0;
    uint32_t v=0;
    for(;*p;++p){
        uint8_t d;
        if(*p>='0'&&*p<='9')d=(uint8_t)(*p-'0');
        else if(*p>='a'&&*p<='f')d=(uint8_t)(*p-'a'+10);
        else if(*p>='A'&&*p<='F')d=(uint8_t)(*p-'A'+10);
        else return 0;
        if(d>=base)return 0;
        v=v*base+d;if(v>65535UL)return 0;
    }
    *out=(uint16_t)v;return 1;
}


static void send_record(uint16_t s){
    num(s);puts0(" OK");
    for(uint8_t i=0;i<REC_SIZE;++i){value(rec[i]);}
    tx('\n');
}
static uint8_t run_probe(uint8_t mode){
    stop_all();
    if(MCUCR&_BV(IVSEL))return 0;
    for(uint8_t i=0;i<REC_SIZE;++i){rec[i]=255;}
    rec[MODE]=mode;rec[COUNT]=0;
    /* Timer2 real compare, generated with CLI and mask off. Timer stopped
       before enabling exactly one source; no new interrupts during probe. */
    TCNT2=235;OCR2A=240;OCR2B=245;TIFR2=7;
    TCCR2B=7;_delay_loop_2(12000u);TCCR2B=0;
    uint8_t mask=mode==2?_BV(OCIE2B):_BV(OCIE2A);
    rec[FLAG_BEFORE]=TIFR2;rec[CNT_BEFORE]=TCNT2;
    if((rec[FLAG_BEFORE]&7u)!=7u){stop_all();return 0;}
    TIMSK2=mask;rec[MASK_BEFORE]=TIMSK2;
    SETBIT(PORTB,PB2);
    probe_run(mode);
    CLRBIT(PORTB,PB2);
    rec[FLAG_AFTER]=TIFR2;rec[MASK_AFTER]=TIMSK2;rec[CNT_AFTER]=TCNT2;
    stop_all();return 1;
}
static void execute(char *line){
    char *t[4],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<4){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,m=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>3){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRCXT/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
    }
    if(k==3&&!strcmp(t[1],"PROBE")&&number(t[2],&m)&&m<=2){
        if(run_probe((uint8_t)m)){send_record(s);}else{reply(s,"ERR PRECONDITION");}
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
