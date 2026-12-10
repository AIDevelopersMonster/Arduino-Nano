/* KONTAKTS AVR Interrupt Lab | 0.1.0 CANDIDATE
 * A. A. Malachevsky | ORCID 0009-0008-6009-3196 | NANO-04
 * ATmega328PB, nominal 16 MHz, USART0 polling 38400 8N1.
 * D6 -> 1k -> D2 (INT0), D11 -> 1k -> D3 (INT1).
 * D9 ISR0, D10 ISR1, D7 MARK. No boot/fuse writes.
 * A bounded ISR budget is an explicit software safety mechanism.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error Build for ATmega328PB, F_CPU=16000000UL
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <util/delay_basic.h>
#include <util/atomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

_Static_assert(_SFR_MEM_ADDR(EICRA)==0x69,"EICRA");
_Static_assert(_SFR_MEM_ADDR(EIFR)==0x3c,"EIFR");
_Static_assert(_SFR_MEM_ADDR(EIMSK)==0x3d,"EIMSK");
_Static_assert(_SFR_MEM_ADDR(SREG)==0x5f,"SREG");
_Static_assert(INT0_vect_num==1 && INT1_vect_num==2,"INT vectors");

#define SETBIT(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CLRBIT(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")

static volatile uint16_t count[2], remaining[2];
static volatile uint8_t capped;
static void tx(char c) {
    while(!(UCSR0A&_BV(UDRE0))) {}
    UDR0=(uint8_t)c;
}
static void puts0(const char *s){while(*s)tx(*s++);}
static void reply(uint16_t seq,const char *s){
    char b[8]; snprintf(b,sizeof b,"%u ",(unsigned)seq); puts0(b); puts0(s); tx('\n');
}
static void pause_us(uint16_t us){if(us)_delay_loop_2((uint16_t)(us*4u));}
static inline __attribute__((always_inline)) void record(uint8_t n){
    ++count[n];
    if(remaining[n]) --remaining[n];
    if(!remaining[n]){
        EIMSK &= (uint8_t)~_BV(n);
        capped |= _BV(n);
    }
}
ISR(INT0_vect){
    SETBIT(PORTB,PB1);
    record(0);
    pause_us(8);
    CLRBIT(PORTB,PB1);
}
ISR(INT1_vect){
    SETBIT(PORTB,PB2);
    record(1);
    pause_us(8);
    CLRBIT(PORTB,PB2);
}
static void level(uint8_t n,uint8_t high){
    if(n==0){if(high){SETBIT(PORTD,PD6);}else{CLRBIT(PORTD,PD6);} SETBIT(DDRD,DDD6);}
    else {if(high){SETBIT(PORTB,PB3);}else{CLRBIT(PORTB,PB3);} SETBIT(DDRB,DDB3);}
}
static void stop_all(void){
    cli();
    EIMSK=0; PCICR=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;
    GTCCR=0;
    CLRBIT(DDRD,DDD6); CLRBIT(DDRB,DDB3);
    CLRBIT(PORTD,PD6); CLRBIT(PORTB,PB3);
    CLRBIT(DDRD,DDD2);CLRBIT(DDRD,DDD3);
    SETBIT(PORTD,PD2);SETBIT(PORTD,PD3);
    CLRBIT(PORTD,PD7);CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);
    EICRA=0x0f; /* rising, both masked */
    EIFR=3; PCIFR=15;
    remaining[0]=0;remaining[1]=0;
}
static void init(void){
    cli(); MCUSR=0; wdt_disable(); clock_prescale_set(clock_div_1);
    PRR0 &= (uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1 &= (uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;ACSR=_BV(ACD);
    ASSR=0;
    CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);CLRBIT(PORTD,PD7);
    SETBIT(DDRB,DDB1);SETBIT(DDRB,DDB2);SETBIT(DDRD,DDD7);
    stop_all();
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);
    UCSR0B=_BV(RXEN0)|_BV(TXEN0);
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
static void snapshot(uint16_t seq){
    uint8_t sr=SREG, ec, em, ef, pin, cap, pd, pb, iv;
    uint16_t c0,c1,r0,r1;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
        ec=EICRA;em=EIMSK;ef=EIFR;pin=PIND;cap=capped;
        pd=DDRD;pb=DDRB;iv=MCUCR&_BV(IVSEL);
        c0=count[0];c1=count[1];r0=remaining[0];r1=remaining[1];
    }
    char b[128];
    snprintf(b,sizeof b,"OK %u %u %u %u %u %u %u %u %u %u %u %u",
        (unsigned)((sr>>7)&1),(unsigned)ec,(unsigned)em,(unsigned)ef,(unsigned)pin,
        (unsigned)c0,(unsigned)c1,(unsigned)r0,(unsigned)r1,(unsigned)cap,
        (unsigned)pd,(unsigned)pb);
    if(iv){reply(seq,"ERR IVSEL");return;}reply(seq,b);
}
static void execute(char *line){
    char *t[7],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<7){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,a=0,b=0,c=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>5)goto syntax;
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRIRQ/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
        if(!strcmp(t[1],"RESETCOUNTS")){
            if(EIMSK){reply(s,"ERR MASK_FIRST");return;}
            ATOMIC_BLOCK(ATOMIC_RESTORESTATE){count[0]=0;count[1]=0;capped=0;}
            reply(s,"OK");return;
        }
    }
    if(k>=3&&!number(t[2],&a))goto syntax;
    if(k>=4&&!number(t[3],&b))goto syntax;
    if(k>=5&&!number(t[4],&c))goto syntax;
    if(k==3&&!strcmp(t[1],"GLOBAL")){
        if(a>1)goto range;
        if(a&&(MCUCR&_BV(IVSEL))){reply(s,"ERR IVSEL");return;}
        if(a)sei();else cli();
        reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"CLEAR")){
        if(!a||a>3)goto range;
        EIFR=(uint8_t)a;reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"MARK")){
        if(a>1)goto range;
        if(a){SETBIT(PORTD,PD7);}else{CLRBIT(PORTD,PD7);}
        reply(s,"OK");return;
    }
    if(k==5&&!strcmp(t[1],"CFG")){
        if(a>1||b>3||!c||c>1000)goto range;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
            EIMSK&=(uint8_t)~_BV(a);
            uint8_t shift=(uint8_t)(2u*a);
            EICRA=(EICRA&(uint8_t)~(3u<<shift))|(uint8_t)(b<<shift);
            EIFR=(uint8_t)_BV(a);
            remaining[a]=c;count[a]=0;capped&=(uint8_t)~_BV(a);
        }
        reply(s,"OK");return;
    }
    if(k==4&&!strcmp(t[1],"MASK")){
        if(a>1||b>1)goto range;
        uint8_t ok=1;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
            if(b&&!remaining[a])ok=0;
            else if(b)EIMSK|=_BV(a);
            else EIMSK&=(uint8_t)~_BV(a);
        }
        reply(s,ok?"OK":"ERR BUDGET");return;
    }
    if(k==4&&!strcmp(t[1],"LEVEL")){
        if(a>1||b>1)goto range;
        level((uint8_t)a,(uint8_t)b);reply(s,"OK");return;
    }
    if(k==5&&!strcmp(t[1],"BURST")){
        if(a>1||!b||b>100||c<50||c>2000)goto range;
        level((uint8_t)a,1);pause_us(c);
        for(uint16_t i=0;i<b;++i){level((uint8_t)a,0);pause_us(c);level((uint8_t)a,1);pause_us(c);}
        reply(s,"OK");return;
    }
syntax: reply(s,"ERR SYNTAX");return;
range: reply(s,"ERR RANGE");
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
