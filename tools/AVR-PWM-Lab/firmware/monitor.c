/* KONTAKTS · NANO-05.1H · ATmega328PB · AVRPWM/1
 * Dedicated source candidate; not an update to AVRPL 0.1.1/0.1.2.
 * One output D6 (PD6/OC0A), WGM=3 only. UART0 38400 8N1.
 * No interrupt enable, arbitrary register access, EEPROM or flash operations.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error ATmega328PB 16MHz required
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
_Static_assert(_SFR_MEM_ADDR(TCCR0A)==0x44 && _SFR_MEM_ADDR(TCCR0B)==0x45 &&
               _SFR_MEM_ADDR(OCR0A)==0x47 && _SFR_MEM_ADDR(DDRD)==0x2a,"Timer0 map");
#define D6 _BV(DDD6)
static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void out(const char *s){while(*s)tx(*s++);}
static void num(uint16_t v){char b[6];utoa((unsigned)v,b,10);out(b);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');out(s);tx('\n');}
static void val(uint16_t n){tx(' ');num(n);}
static void stop_pwm(void){
    /* Disconnect driver first. No output transitions attributed to the next test. */
    DDRD&=(uint8_t)~D6; PORTD&=(uint8_t)~_BV(PD6);
    TCCR0B=0; TCCR0A=0; TIMSK0=0; TCNT0=0; TIFR0=7;
}
static void init(void){
    cli(); MCUSR=0; wdt_disable(); clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;ACSR=_BV(ACD);ASSR=0;
    EIMSK=0; PCICR=0; TIMSK1=0; TIMSK2=0; TIMSK3=0; TIMSK4=0;
    TCCR1A=0;TCCR1B=0;TCCR2A=0;TCCR2B=0;TCCR3A=0;TCCR3B=0;TCCR4A=0;TCCR4B=0;
    GTCCR=0;
    DDRD&=3u;PORTD&=3u;DDRB=0;PORTB=0;DDRC=0;PORTC=0;
    /* Do not alter board-specific PE wiring; boot reset state applies. */
    stop_pwm();
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}
static uint8_t number(const char *p,uint16_t *outv){
    if(!p||!*p)return 0;
    uint32_t v=0;
    for(;*p;++p){if(*p<'0'||*p>'9')return 0;v=v*10u+(uint8_t)(*p-'0');if(v>65535UL)return 0;}
    *outv=(uint16_t)v;return 1;
}
static uint8_t cs_bits(uint16_t n){
    switch(n){case 1:return 1;case 8:return 2;case 64:return 3;case 256:return 4;case 1024:return 5;default:return 0;}
}
static void apply(uint8_t cs,uint8_t ocr,uint8_t com,uint8_t ddr){
    stop_pwm();
    /* OCR is written in Normal, stopped mode so the write is not deferred
       by PWM buffering. Steady-state capture excludes all startup cycles. */
    OCR0A=ocr;TCNT0=0;
    TCCR0A=(uint8_t)((com<<6)|_BV(WGM01)|_BV(WGM00));
    if(ddr)DDRD|=D6;
    TCCR0B=cs;
}
static void snapshot(uint16_t seq){
    uint8_t a=TCCR0A,b=TCCR0B,o=OCR0A,d=(DDRD&D6)!=0,p=(PORTD&_BV(PD6))!=0,
        m=TIMSK0,c=TCNT0;
    num(seq);out(" OK");val(a);val(b);val(o);val(d);val(p);val(m);val(c);tx('\n');
}
static void execute(char *line){
    char *t[8],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<8){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,n,o,com,d;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRPWM/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.2.0-PWM");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
        if(!strcmp(t[1],"STOP")){stop_pwm();reply(s,"OK");return;}
    }
    if(k==7&&!strcmp(t[1],"PWM0")&&!strcmp(t[2],"APPLY")&&
       number(t[3],&n)&&number(t[4],&o)&&number(t[5],&com)&&number(t[6],&d)&&
       cs_bits(n)&&o<=255&&(com==2||com==3)&&d<=1){
        apply(cs_bits(n),(uint8_t)o,(uint8_t)com,(uint8_t)d);snapshot(s);return;
    }
    reply(s,"ERR SYNTAX_OR_RANGE");
}
int main(void){
    init();char line[96];uint8_t len=0,bad=0;
    for(;;){
        if(!(UCSR0A&_BV(RXC0)))continue;
        uint8_t st=UCSR0A,c=UDR0;
        if(st&(_BV(FE0)|_BV(DOR0)|_BV(UPE0)))bad=1;
        if(c=='\n'){
            if(bad)reply(0,"ERR FRAME");else{line[len]=0;execute(line);}
            len=0;bad=0;continue;
        }
        if(bad)continue;
        if((c<32&&c!='\r'&&c!='\t')||c>126||len>=sizeof(line)-1)bad=1;
        else line[len++]=(char)c;
    }
}
