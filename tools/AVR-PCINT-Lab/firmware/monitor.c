/* KONTAKTS | NANO-04.3H | AVRPCINT/1 | 0.1.0 CANDIDATE
 * A. A. Malachevsky | ORCID 0009-0008-6009-3196
 * First stage: only PCINT2, inputs PD2/PD3.
 * D6 -> 1k -> D2; D11 -> 1k -> D3; D9 ISR marker; D7 phase.
 * Derived from the accepted INT0/INT1 monitor. No boot/fuse writes.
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

_Static_assert(_SFR_MEM_ADDR(PCICR)==0x68,"PCICR");
_Static_assert(_SFR_MEM_ADDR(PCIFR)==0x3b,"PCIFR");
_Static_assert(_SFR_MEM_ADDR(PCMSK2)==0x6d,"PCMSK2");
_Static_assert(_SFR_MEM_ADDR(SREG)==0x5f,"SREG");
_Static_assert(PCINT2_vect_num==5 && PCIE2==2 && PCIF2==2,"PCINT2");
_Static_assert(PCINT18==2 && PCINT19==3,"PCMSK2 bits");
#define INPUT_MASK 0x0cu
#define GROUP_MASK _BV(PCIE2)
#define SETBIT(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CLRBIT(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")

static volatile uint16_t count, remaining;
static volatile uint8_t capped, previous, changed, rising, falling;
static void tx(char c) {
    while(!(UCSR0A&_BV(UDRE0))) {}
    UDR0=(uint8_t)c;
}
static void puts0(const char *s){while(*s)tx(*s++);}
static void reply(uint16_t seq,const char *s){
    char b[8]; snprintf(b,sizeof b,"%u ",(unsigned)seq); puts0(b); puts0(s); tx('\n');
}
static void pause_us(uint16_t us){if(us)_delay_loop_2((uint16_t)(us*4u));}

ISR(PCINT2_vect){
    SETBIT(PORTB,PB1);
    uint8_t now=PIND & INPUT_MASK;
    uint8_t delta=(now ^ previous) & PCMSK2;
    changed=delta;
    rising=delta & now;
    falling=delta & (uint8_t)~now;
    previous=now;
    ++count;
    if(remaining) --remaining;
    if(!remaining){
        PCICR=0;
        capped=1;
    }
    pause_us(8);
    CLRBIT(PORTB,PB1);
}

static void level(uint8_t n,uint8_t high){
    if(n==0){if(high){SETBIT(PORTD,PD6);}else{CLRBIT(PORTD,PD6);} SETBIT(DDRD,DDD6);}
    else {if(high){SETBIT(PORTB,PB3);}else{CLRBIT(PORTB,PB3);} SETBIT(DDRB,DDB3);}
}
static void stop_all(void){
    cli();
    EIMSK=0; PCICR=0;
    PCMSK0=0; PCMSK1=0; PCMSK2=0; PCMSK3=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;
    GTCCR=0;
    CLRBIT(DDRD,DDD6);CLRBIT(DDRB,DDB3);
    CLRBIT(PORTD,PD6);CLRBIT(PORTB,PB3);
    CLRBIT(DDRD,DDD2);CLRBIT(DDRD,DDD3);
    SETBIT(PORTD,PD2);SETBIT(PORTD,PD3);
    CLRBIT(PORTD,PD7);CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);
    EIFR=3;PCIFR=15;
    remaining=0;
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
    uint8_t sr=SREG,pc,flag,mask,pin,prev,delta,up,down,cap,em,dd,db,iv;
    uint16_t n,rem;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
        pc=PCICR;flag=PCIFR;mask=PCMSK2;pin=PIND;
        prev=previous;delta=changed;up=rising;down=falling;
        n=count;rem=remaining;cap=capped;
        em=EIMSK;dd=DDRD;db=DDRB;iv=MCUCR&_BV(IVSEL);
    }
    if(iv){reply(seq,"ERR IVSEL");return;}
    char b[144];
    snprintf(b,sizeof b,"OK %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u",
        (unsigned)((sr>>7)&1),(unsigned)pc,(unsigned)flag,(unsigned)mask,
        (unsigned)pin,(unsigned)(pin&INPUT_MASK),(unsigned)prev,
        (unsigned)delta,(unsigned)up,(unsigned)down,(unsigned)n,(unsigned)rem,
        (unsigned)cap,(unsigned)em,(unsigned)dd,(unsigned)db);
    reply(seq,b);
}

static void execute(char *line){
    char *t[6],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<6){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,a=0,b=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>4)goto syntax;
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRPCINT/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
    }
    if(k>=3&&!number(t[2],&a))goto syntax;
    if(k>=4&&!number(t[3],&b))goto syntax;
    if(k==3&&!strcmp(t[1],"GLOBAL")){
        if(a>1)goto range;
        if(a&&(MCUCR&_BV(IVSEL))){reply(s,"ERR IVSEL");return;}
        if(a)sei();else cli();
        reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"PCIE")){
        if(a>1)goto range;
        uint8_t ok=1;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
            if(a&&(!remaining||!PCMSK2||capped))ok=0;
            else PCICR=a?GROUP_MASK:0;
        }
        reply(s,ok?"OK":"ERR CFG_OR_BUDGET");return;
    }
    if(k==3&&!strcmp(t[1],"CLEAR")){
        if(a!=4)goto range;
        PCIFR=(uint8_t)a; /* W1C direct write; do not use |= */
        reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"MARK")){
        if(a>1)goto range;
        if(a){SETBIT(PORTD,PD7);}else{CLRBIT(PORTD,PD7);}
        reply(s,"OK");return;
    }
    if(k==4&&!strcmp(t[1],"CFG")){
        if((a!=4&&a!=8&&a!=12)||!b||b>1000)goto range;
        if((SREG&0x80u)||PCICR){reply(s,"ERR CLI_AND_PCIE0_FIRST");return;}
        if(!(DDRD&_BV(DDD6))||!(DDRB&_BV(DDB3))||(DDRD&INPUT_MASK)){
            reply(s,"ERR PREPARE_LEVELS");return;
        }
        PCMSK2=(uint8_t)a;
        previous=PIND & INPUT_MASK;
        changed=0;rising=0;falling=0;count=0;remaining=b;capped=0;
        PCIFR=_BV(PCIF2);
        reply(s,"OK");return;
    }
    if(k==4&&!strcmp(t[1],"LEVEL")){
        if(a>1||b>1)goto range;
        level((uint8_t)a,(uint8_t)b);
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
