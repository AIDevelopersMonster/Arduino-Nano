/* KONTAKTS | NANO-04.4H | AVRTIRQ/1 v0.1.0 CANDIDATE
 * ATmega328PB, 16 MHz, USART0 polling 38400 8N1.
 * D3..7 = ISR source code 1..18; D9 = ISR strobe; D10 = MARK.
 * D11 optional capture stimulus; never drive ICP pins themselves.
 * Disconnect all previous loopbacks. Normal mode; bounded internal-clock runs.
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
#include <stdlib.h>
#include <string.h>
#define SETBIT(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CLRBIT(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define N 18u
#define LIMIT 32u
#define TRACE_CAP 128u
_Static_assert(_SFR_MEM_ADDR(TIMSK0)==0x6e && _SFR_MEM_ADDR(TIFR0)==0x35,"timer 0 IRQ registers");
_Static_assert(_SFR_MEM_ADDR(TIMSK1)==0x6f && _SFR_MEM_ADDR(TIFR1)==0x36,"timer 1 IRQ registers");
_Static_assert(_SFR_MEM_ADDR(TIMSK2)==0x70 && _SFR_MEM_ADDR(TIFR2)==0x37,"timer 2 IRQ registers");
_Static_assert(_SFR_MEM_ADDR(TIMSK3)==0x71 && _SFR_MEM_ADDR(TIFR3)==0x38,"timer 3 IRQ registers");
_Static_assert(_SFR_MEM_ADDR(TIMSK4)==0x72 && _SFR_MEM_ADDR(TIFR4)==0x39,"timer 4 IRQ registers");
_Static_assert(TIMER2_COMPA_vect_num==7,"vector 7");
_Static_assert(TIMER2_COMPB_vect_num==8,"vector 8");
_Static_assert(TIMER2_OVF_vect_num==9,"vector 9");
_Static_assert(TIMER1_CAPT_vect_num==10,"vector 10");
_Static_assert(TIMER1_COMPA_vect_num==11,"vector 11");
_Static_assert(TIMER1_COMPB_vect_num==12,"vector 12");
_Static_assert(TIMER1_OVF_vect_num==13,"vector 13");
_Static_assert(TIMER0_COMPA_vect_num==14,"vector 14");
_Static_assert(TIMER0_COMPB_vect_num==15,"vector 15");
_Static_assert(TIMER0_OVF_vect_num==16,"vector 16");
_Static_assert(TIMER3_CAPT_vect_num==32,"vector 32");
_Static_assert(TIMER3_COMPA_vect_num==33,"vector 33");
_Static_assert(TIMER3_COMPB_vect_num==34,"vector 34");
_Static_assert(TIMER3_OVF_vect_num==35,"vector 35");
_Static_assert(TIMER4_CAPT_vect_num==41,"vector 41");
_Static_assert(TIMER4_COMPA_vect_num==42,"vector 42");
_Static_assert(TIMER4_COMPB_vect_num==43,"vector 43");
_Static_assert(TIMER4_OVF_vect_num==44,"vector 44");
static const uint8_t timers[N]={2,2,2,1,1,1,1,0,0,0,3,3,3,3,4,4,4,4};
static const uint8_t bits[N]={2,4,1,32,2,4,1,2,4,1,32,2,4,1,32,2,4,1};
static const uint8_t valid[5]={7,39,7,39,39};
static volatile uint16_t counts[N];
static volatile uint8_t order[TRACE_CAP],order_len,overflow;
static uint8_t configured;
static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void puts0(const char *s){while(*s)tx(*s++);}
static void num(uint16_t n){char b[6];utoa((unsigned)n,b,10);puts0(b);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');puts0(s);tx('\n');}
static void value(uint16_t n){tx(' ');num(n);}
static uint8_t getmask(uint8_t n){
    switch(n){case 0:return TIMSK0;case 1:return TIMSK1;case 2:return TIMSK2;case 3:return TIMSK3;default:return TIMSK4;}
}
static void setmask(uint8_t n,uint8_t v){
    switch(n){case 0:TIMSK0=v;break;case 1:TIMSK1=v;break;case 2:TIMSK2=v;break;case 3:TIMSK3=v;break;default:TIMSK4=v;}
}
static uint8_t getflag(uint8_t n){
    switch(n){case 0:return TIFR0;case 1:return TIFR1;case 2:return TIFR2;case 3:return TIFR3;default:return TIFR4;}
}
static void clearflag(uint8_t n,uint8_t v){
    switch(n){case 0:TIFR0=v;break;case 1:TIFR1=v;break;case 2:TIFR2=v;break;case 3:TIFR3=v;break;default:TIFR4=v;}
}
static void stop_clocks(void){TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;}
static void mask_all_off(void){TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;}
static void service(uint8_t k){
    PORTD=(PORTD&7u)|(uint8_t)((k+1u)<<3);
    SETBIT(PORTB,PB1);
    ++counts[k];
    if(counts[k]>=LIMIT)setmask(timers[k],getmask(timers[k])&(uint8_t)~bits[k]);
    if(order_len<TRACE_CAP)order[order_len++]=(uint8_t)(k+1u);
    else{overflow=1;mask_all_off();}
    _delay_loop_2(32u);
    CLRBIT(PORTB,PB1);
    PORTD&=7u;
}
ISR(TIMER2_COMPA_vect){service(0);}
ISR(TIMER2_COMPB_vect){service(1);}
ISR(TIMER2_OVF_vect){service(2);}
ISR(TIMER1_CAPT_vect){service(3);}
ISR(TIMER1_COMPA_vect){service(4);}
ISR(TIMER1_COMPB_vect){service(5);}
ISR(TIMER1_OVF_vect){service(6);}
ISR(TIMER0_COMPA_vect){service(7);}
ISR(TIMER0_COMPB_vect){service(8);}
ISR(TIMER0_OVF_vect){service(9);}
ISR(TIMER3_CAPT_vect){service(10);}
ISR(TIMER3_COMPA_vect){service(11);}
ISR(TIMER3_COMPB_vect){service(12);}
ISR(TIMER3_OVF_vect){service(13);}
ISR(TIMER4_CAPT_vect){service(14);}
ISR(TIMER4_COMPA_vect){service(15);}
ISR(TIMER4_COMPB_vect){service(16);}
ISR(TIMER4_OVF_vect){service(17);}
static void release_gen(void){CLRBIT(DDRB,DDB3);CLRBIT(PORTB,PB3);}
static void stop_all(void){
    cli();EIMSK=0;PCICR=0;mask_all_off();stop_clocks();
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;GTCCR=0;
    PORTD&=7u;CLRBIT(PORTB,PB1);CLRBIT(PORTB,PB2);release_gen();
    _delay_loop_2(400u);
    for(uint8_t n=0;n<5;++n){clearflag(n,valid[n]);}
    EIFR=3;PCIFR=15;configured=0;
}
static void reset_counts(void){
    for(uint8_t k=0;k<N;++k)counts[k]=0;
    order_len=0;overflow=0;
}
static void init(void){
    cli();MCUSR=0;wdt_disable();clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;DIDR0=0;DIDR1=0;ACSR=_BV(ACD);ASSR=0;
    CLRBIT(DDRB,DDB0);SETBIT(PORTB,PB0);
    DDRE&=(uint8_t)~5u;PORTE|=5u; /* weak pull-ups only; ICP always inputs */
    stop_all();DDRD|=0xf8u;SETBIT(DDRB,DDB1);SETBIT(DDRB,DDB2);
    reset_counts();
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}
static uint16_t readcnt(uint8_t n){
    switch(n){case 0:return TCNT0;case 1:return TCNT1;case 2:return TCNT2;case 3:return TCNT3;default:return TCNT4;}
}
static uint16_t reada(uint8_t n){
    switch(n){case 0:return OCR0A;case 1:return OCR1A;case 2:return OCR2A;case 3:return OCR3A;default:return OCR4A;}
}
static uint16_t readb(uint8_t n){
    switch(n){case 0:return OCR0B;case 1:return OCR1B;case 2:return OCR2B;case 3:return OCR3B;default:return OCR4B;}
}
static uint16_t readicr(uint8_t n){switch(n){case 1:return ICR1;case 3:return ICR3;case 4:return ICR4;default:return 0;}}
static void cfg(uint8_t n,uint16_t start,uint16_t a,uint16_t b){
    switch(n){
    case 0:TCCR0A=0;TCCR0B=0;OCR0A=(uint8_t)a;OCR0B=(uint8_t)b;TCNT0=(uint8_t)start;break;
    case 1:TCCR1A=0;TCCR1B=_BV(ICES1);OCR1A=a;OCR1B=b;TCNT1=start;break;
    case 2:TCCR2A=0;TCCR2B=0;OCR2A=(uint8_t)a;OCR2B=(uint8_t)b;TCNT2=(uint8_t)start;break;
    case 3:TCCR3A=0;TCCR3B=_BV(ICES3);OCR3A=a;OCR3B=b;TCNT3=start;break;
    default:TCCR4A=0;TCCR4B=_BV(ICES4);OCR4A=a;OCR4B=b;TCNT4=start;break;
    }
    _delay_loop_2(16u); /* settle input selection before W1C */
    clearflag(n,valid[n]);configured|=(uint8_t)(1u<<n);
}
static void clock(uint8_t n,uint8_t on){
    switch(n){
    case 0:TCCR0B=on?5:0;break;
    case 1:TCCR1B=_BV(ICES1)|(on?5:0);break;
    case 2:TCCR2B=on?7:0;break;
    case 3:TCCR3B=_BV(ICES3)|(on?5:0);break;
    default:TCCR4B=_BV(ICES4)|(on?5:0);break;
    }
}
static void run_ms(uint8_t n,uint16_t ms){
    clock(n,1);for(uint16_t j=0;j<ms;++j)_delay_loop_2(4000u);clock(n,0);
}
static uint8_t cap_pin(uint8_t n){
    if(n==1)return !!(PINB&1u);
    return !!(PINE&(n==3?4u:1u));
}
static uint8_t capture_edge(uint8_t n){
    CLRBIT(PORTB,PB3);SETBIT(DDRB,DDB3);_delay_loop_2(400u);
    if(cap_pin(n)){release_gen();return 0;}
    clock(n,1);_delay_loop_2(4000u);
    SETBIT(PORTB,PB3);_delay_loop_2(4000u);
    uint8_t ok=cap_pin(n);
    clock(n,0);release_gen();return ok; /* input pull-up holds HIGH after release */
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
    uint8_t sr=SREG,k=0;uint16_t out[52];
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
        out[k++]=(sr>>7)&1u;out[k++]=configured;out[k++]=overflow;out[k++]=order_len;
        for(uint8_t n=0;n<5;++n){
            out[k++]=getmask(n);out[k++]=getflag(n);out[k++]=readcnt(n);
            out[k++]=reada(n);out[k++]=readb(n);out[k++]=readicr(n);
        }
        for(uint8_t j=0;j<N;++j)out[k++]=counts[j];
    }
    num(seq);puts0(" OK");for(uint8_t j=0;j<k;++j){value(out[j]);}tx('\n');
}
static void trace_order(uint16_t seq){
    uint8_t n,copy[TRACE_CAP],ov;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE){n=order_len;ov=overflow;for(uint8_t k=0;k<n;++k)copy[k]=order[k];}
    num(seq);puts0(" OK");value(n);value(ov);for(uint8_t k=0;k<n;++k){value(copy[k]);}tx('\n');
}
static void execute(char *line){
    char *t[7],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<7){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,a=0,b=0,c=0,d=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>6)goto syntax;
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRTIRQ/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
        if(!strcmp(t[1],"ORDER")){trace_order(s);return;}
        if(!strcmp(t[1],"RESET")){
            if((SREG&0x80u)||TIMSK0||TIMSK1||TIMSK2||TIMSK3||TIMSK4){reply(s,"ERR STOP_FIRST");return;}
            reset_counts();reply(s,"OK");return;
        }
    }
    if(k>=3&&!number(t[2],&a))goto syntax;
    if(k>=4&&!number(t[3],&b))goto syntax;
    if(k>=5&&!number(t[4],&c))goto syntax;
    if(k>=6&&!number(t[5],&d))goto syntax;
    if(k==3&&!strcmp(t[1],"GLOBAL")){
        if(a>1)goto range;
        if(a&&(MCUCR&_BV(IVSEL))){reply(s,"ERR IVSEL");return;}
        if(a)sei();else cli();reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"MARK")){
        if(a>1)goto range;
        if(a){SETBIT(PORTB,PB2);}else{CLRBIT(PORTB,PB2);}reply(s,"OK");return;
    }
    if(k==6&&!strcmp(t[1],"CFG")){
        if(a>4||((a==0||a==2)&&(b>255||c>255||d>255)))goto range;
        if((SREG&0x80u)||getmask((uint8_t)a)){reply(s,"ERR CLI_AND_MASK0_FIRST");return;}
        cfg((uint8_t)a,b,c,d);reply(s,"OK");return;
    }
    if(k==4&&!strcmp(t[1],"CLEAR")){
        if(a>4||b>255||(b&~valid[a]))goto range;
        clearflag((uint8_t)a,(uint8_t)b);reply(s,"OK");return;
    }
    if(k==4&&!strcmp(t[1],"MASK")){
        if(a>4||b>255||(b&~valid[a]))goto range;
        uint8_t ok=1;
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE){
            if(b&&(!(configured&(1u<<a))||overflow))ok=0;
            for(uint8_t j=0;j<N;++j)if(timers[j]==a&&(b&bits[j])&&counts[j]>=LIMIT)ok=0;
            if(ok)setmask((uint8_t)a,(uint8_t)b);
        }
        reply(s,ok?"OK":"ERR CFG_OR_BUDGET");return;
    }
    if(k==4&&!strcmp(t[1],"RUN")){
        if(a>4||b<1||b>100)goto range;
        if(!(configured&(1u<<a))){reply(s,"ERR CFG_FIRST");return;}
        run_ms((uint8_t)a,b);reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"CAP")){
        if(a!=1&&a!=3&&a!=4)goto range;
        if(!(configured&(1u<<a))){reply(s,"ERR CFG_FIRST");return;}
        reply(s,capture_edge((uint8_t)a)?"OK":"ERR ICP_LOOPBACK");return;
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
