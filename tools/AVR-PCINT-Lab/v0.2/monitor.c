/* KONTAKTS | NANO-04.3H | AVRPCINT/2 | 0.2.0 CANDIDATE
 * A. A. Malachevsky | ORCID 0009-0008-6009-3196
 * New wiring only. Remove old INT/PCINT2 loopbacks before active tests.
 * D4 -> 1k -> D8/PB0; D5 -> 1k -> A0/PC0; D6 -> 1k -> D2/PD2;
 * D11 -> 1k -> A6/PE2; D3 -> 1k -> A7/PE3.
 * D7 group bit0; D10 group bit1; D9 ISR strobe.
 * PE0/PE1 are never driven. No boot/fuse/EEPROM writes.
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

_Static_assert(_SFR_MEM_ADDR(PCICR)==0x68 && _SFR_MEM_ADDR(PCIFR)==0x3b,"PCICR/PCIFR");
_Static_assert(_SFR_MEM_ADDR(PCMSK0)==0x6b && _SFR_MEM_ADDR(PCMSK1)==0x6c &&
               _SFR_MEM_ADDR(PCMSK2)==0x6d && _SFR_MEM_ADDR(PCMSK3)==0x73,"PCMSK addresses");
_Static_assert(_SFR_MEM_ADDR(SREG)==0x5f,"SREG");
_Static_assert(PCINT0_vect_num==3 && PCINT1_vect_num==4 &&
               PCINT2_vect_num==5 && PCINT3_vect_num==27,"Vector indices");
_Static_assert(PCINT0==0 && PCINT8==0 && PCINT18==2 &&
               PCINT26==2 && PCINT27==3,"Input mask bits");
_Static_assert(PCIE0==0 && PCIE1==1 && PCIE2==2 && PCIE3==3,"PCIE bits");
_Static_assert(PCIF0==0 && PCIF1==1 && PCIF2==2 && PCIF3==3,"PCIF bits");

#define SETBIT(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CLRBIT(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define TRACE_CAP 64u
#define GEN_D 0x78u
#define GEN_B 0x08u
#define GEN_ALL 0x1fu
typedef struct {
    uint8_t previous, changed, rising, falling, capped;
    uint16_t count, remaining;
} Group;
static volatile Group state[4];
static volatile uint8_t order[TRACE_CAP], order_len, order_overflow;
static uint8_t prepared;
static const uint8_t allowed[4]={1,1,4,12};

static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void puts0(const char *s){while(*s)tx(*s++);}
static void num(uint16_t n){char b[6]; utoa((unsigned)n,b,10); puts0(b);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');puts0(s);tx('\n');}
static void begin_values(uint16_t seq){num(seq);puts0(" OK");}
static void value(uint16_t n){tx(' ');num(n);}

static uint8_t mask_of(uint8_t g){
    switch(g){case 0:return PCMSK0;case 1:return PCMSK1;case 2:return PCMSK2;default:return PCMSK3;}
}
static void set_mask(uint8_t g,uint8_t m){
    switch(g){case 0:PCMSK0=m;break;case 1:PCMSK1=m;break;case 2:PCMSK2=m;break;default:PCMSK3=m;break;}
}
static uint8_t pin_of(uint8_t g){
    switch(g){case 0:return PINB;case 1:return PINC;case 2:return PIND;default:return PINE;}
}
static void clear_group(uint8_t g){
    state[g].previous=0;state[g].changed=0;state[g].rising=0;state[g].falling=0;
    state[g].capped=0;state[g].count=0;state[g].remaining=0;
}
static void reset_state(void){
    for(uint8_t g=0;g<4;++g)clear_group(g);
    order_len=0;order_overflow=0;
}
static void service(uint8_t g){
    /* Group code valid before and throughout strobe; no nested ISR. */
    if(g&1u){SETBIT(PORTD,PD7);}else{CLRBIT(PORTD,PD7);}
    if(g&2u){SETBIT(PORTB,PB2);}else{CLRBIT(PORTB,PB2);}
    SETBIT(PORTB,PB1);
    uint8_t now=pin_of(g)&allowed[g];
    uint8_t delta=(now^state[g].previous)&mask_of(g);
    state[g].changed=delta;state[g].rising=delta&now;
    state[g].falling=delta&(uint8_t)~now;state[g].previous=now;
    ++state[g].count;
    if(state[g].remaining)--state[g].remaining;
    if(!state[g].remaining){PCICR&=(uint8_t)~(1u<<g);state[g].capped=1;}
    if(order_len<TRACE_CAP)order[order_len++]=g;
    else{order_overflow=1;PCICR=0;}
    _delay_loop_2(32u);
    CLRBIT(PORTB,PB1);
    CLRBIT(PORTD,PD7);CLRBIT(PORTB,PB2);
}
ISR(PCINT0_vect){service(0);}
ISR(PCINT1_vect){service(1);}
ISR(PCINT2_vect){service(2);}
ISR(PCINT3_vect){service(3);}

static void level(uint8_t n,uint8_t high){
    /* Only these five generator pins can be driven by protocol. */
    switch(n){
    case 0:if(high){SETBIT(PORTD,PD4);}else{CLRBIT(PORTD,PD4);} SETBIT(DDRD,DDD4);break;
    case 1:if(high){SETBIT(PORTD,PD5);}else{CLRBIT(PORTD,PD5);} SETBIT(DDRD,DDD5);break;
    case 2:if(high){SETBIT(PORTD,PD6);}else{CLRBIT(PORTD,PD6);} SETBIT(DDRD,DDD6);break;
    case 3:if(high){SETBIT(PORTB,PB3);}else{CLRBIT(PORTB,PB3);} SETBIT(DDRB,DDB3);break;
    default:if(high){SETBIT(PORTD,PD3);}else{CLRBIT(PORTD,PD3);} SETBIT(DDRD,DDD3);break;
    }
    prepared|=(uint8_t)(1u<<n);
}
static uint8_t directions_ok(void){
    return (DDRD&GEN_D)==GEN_D && (DDRB&GEN_B)==GEN_B &&
        !(DDRB&1u) && !(DDRC&1u) && !(DDRD&4u) && !(DDRE&12u);
}
static void stop_all(void){
    cli(); EIMSK=0;PCICR=0;
    PCMSK0=0;PCMSK1=0;PCMSK2=0;PCMSK3=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;GTCCR=0;
    /* Release generators before changing pull-ups; do not touch PE0/1. */
    DDRD&=(uint8_t)~GEN_D;DDRB&=(uint8_t)~GEN_B;
    PORTD&=(uint8_t)~GEN_D;PORTB&=(uint8_t)~GEN_B;
    CLRBIT(DDRB,DDB0);CLRBIT(DDRC,DDC0);CLRBIT(DDRD,DDD2);
    DDRE&=(uint8_t)~12u;
    SETBIT(PORTB,PB0);SETBIT(PORTC,PC0);SETBIT(PORTD,PD2);
    PORTE|=12u;
    CLRBIT(PORTD,PD7);CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);
    EIFR=3;PCIFR=15;
    for(uint8_t g=0;g<4;++g)state[g].remaining=0;
    prepared=0;
}
static void init(void){
    cli(); MCUSR=0;wdt_disable();clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;DIDR0=0;DIDR1=0;ACSR=_BV(ACD);ASSR=0;
    MCUCR&=(uint8_t)~_BV(PUD);
    CLRBIT(PORTD,PD7);CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);
    stop_all();
    SETBIT(DDRD,DDD7);SETBIT(DDRB,DDB1);SETBIT(DDRB,DDB2);
    reset_state();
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


static void snapshot(uint16_t seq){
    uint16_t out[47];uint8_t k=0,iv;
    uint8_t sr=SREG;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
        iv=MCUCR&_BV(IVSEL);
        out[k++]=(sr>>7)&1u;out[k++]=PCICR;out[k++]=PCIFR;out[k++]=EIMSK;
        out[k++]=prepared;out[k++]=order_len;out[k++]=order_overflow;
        for(uint8_t g=0;g<4;++g)out[k++]=mask_of(g);
        for(uint8_t g=0;g<4;++g)out[k++]=pin_of(g);
        out[k++]=DDRB;out[k++]=DDRC;out[k++]=DDRD;out[k++]=DDRE;
        for(uint8_t g=0;g<4;++g){
            out[k++]=state[g].previous;out[k++]=state[g].changed;
            out[k++]=state[g].rising;out[k++]=state[g].falling;
            out[k++]=state[g].count;out[k++]=state[g].remaining;out[k++]=state[g].capped;
        }
    }
    if(iv||k!=47){reply(seq,"ERR SNAP");return;}
    begin_values(seq);for(uint8_t j=0;j<k;++j)value(out[j]);tx('\n');
}
static void trace(uint16_t seq){
    uint8_t copy[TRACE_CAP],n,overflow;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
        n=order_len;overflow=order_overflow;
        for(uint8_t j=0;j<n;++j)copy[j]=order[j];
    }
    begin_values(seq);value(n);value(overflow);
    for(uint8_t j=0;j<n;++j)value(copy[j]);tx('\n');
}
static void execute(char *line){
    char *t[6],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<6){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,a=0,b=0,c=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>5)goto syntax;
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRPCINT/2 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.2.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
        if(!strcmp(t[1],"ORDER")){trace(s);return;}
        if(!strcmp(t[1],"RESET")){
            if((SREG&0x80u)||PCICR||PCMSK0||PCMSK1||PCMSK2||PCMSK3){
                reply(s,"ERR STOP_FIRST");return;
            }
            reset_state();reply(s,"OK");return;
        }
    }
    if(k>=3&&!number(t[2],&a))goto syntax;
    if(k>=4&&!number(t[3],&b))goto syntax;
    if(k>=5&&!number(t[4],&c))goto syntax;
    if(k==3&&!strcmp(t[1],"GLOBAL")){
        if(a>1)goto range;
        if(a&&(MCUCR&_BV(IVSEL))){reply(s,"ERR IVSEL");return;}
        if(a)sei();else cli();reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"CLEAR")){
        if(a<1||a>15)goto range;
        if(SREG&0x80u){reply(s,"ERR CLI_FIRST");return;}
        PCIFR=(uint8_t)a; /* Direct W1C, not read-modify-write. */
        reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"PCIE")){
        if(a>15)goto range;
        uint8_t ok=1;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
            if(a&&(prepared!=GEN_ALL||!directions_ok()||order_overflow))ok=0;
            for(uint8_t g=0;g<4;++g)
                if((a&(1u<<g))&&(!mask_of(g)||!state[g].remaining||state[g].capped))ok=0;
            if(ok)PCICR=(uint8_t)a;
        }
        reply(s,ok?"OK":"ERR CFG_OR_BUDGET");return;
    }
    if(k==4&&!strcmp(t[1],"LEVEL")){
        if(a>4||b>1)goto range;
        if(!(prepared&(1u<<a))&&((SREG&0x80u)||PCICR)){
            reply(s,"ERR PREPARE_WITH_CLI");return;
        }
        level((uint8_t)a,(uint8_t)b);reply(s,"OK");return;
    }
    if(k==5&&!strcmp(t[1],"CFG")){
        if(a>3||!b||b>255||!c||c>1000)goto range;
        uint8_t g=(uint8_t)a,m=(uint8_t)b;
        if(m&(uint8_t)~allowed[g])goto range;
        if((SREG&0x80u)||PCICR){reply(s,"ERR CLI_AND_PCIE0_FIRST");return;}
        if(prepared!=GEN_ALL||!directions_ok()){reply(s,"ERR PREPARE_LEVELS");return;}
        set_mask(g,m);clear_group(g);state[g].previous=pin_of(g)&allowed[g];
        state[g].remaining=c;PCIFR=(uint8_t)(1u<<g);
        reply(s,"OK");return;
    }
syntax:reply(s,"ERR SYNTAX");return;
range:reply(s,"ERR RANGE");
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
