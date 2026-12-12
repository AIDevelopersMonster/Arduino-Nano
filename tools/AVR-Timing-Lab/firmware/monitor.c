/* KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196
 * NANO-04.6H / AVRTIME/1 v0.1.0, hardware candidate, ATmega328PB 16 MHz.
 * Timer1 OC1A on PB1 (D9), ISR marker PB2 (D10), Timer3 bounded window.
 * No Arduino core, nested ISR, fuse/EEPROM writes, or arbitrary memory commands.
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
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define SETBIT(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CLRBIT(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
_Static_assert(TIMER1_COMPA_vect_num==11 && TIMER1_COMPB_vect_num==12,"IRQ vectors");
_Static_assert(_SFR_IO_ADDR(PORTB)==5 && _SFR_IO_ADDR(SREG)==0x3f,"ASM I/O map");
volatile uint16_t irq_count;

/* Same observable operation as ASM: raise D10, increment 16-bit count,
   execute 128 NOP, lower D10. Compare actual linked listings, not C text. */
ISR(TIMER1_COMPB_vect){
    SETBIT(PORTB,PB2);
    ++irq_count;
    __asm__ __volatile__(".rept 128\n\tnop\n\t.endr" ::: "memory");
    CLRBIT(PORTB,PB2);
}
static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void puts0(const char *s){while(*s)tx(*s++);}
static void num(uint16_t n){char b[6];utoa((unsigned)n,b,10);puts0(b);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');puts0(s);tx('\n');}
static void value(uint16_t n){tx(' ');num(n);}


static void stop_all(void){
    cli(); EIMSK=0; PCICR=0;
    TIMSK0=0; TIMSK1=0; TIMSK2=0; TIMSK3=0; TIMSK4=0;
    TCCR0B=0; TCCR1B=0; TCCR2B=0; TCCR3B=0; TCCR4B=0;
    TCCR0A=0; TCCR1A=0; TCCR2A=0; TCCR3A=0; TCCR4A=0; GTCCR=0;
    TIFR0=7; TIFR1=39; TIFR2=7; TIFR3=39; TIFR4=39; EIFR=3; PCIFR=15;
    CLRBIT(PORTB,PB1); CLRBIT(PORTB,PB2);
    CLRBIT(DDRB,DDB3); CLRBIT(PORTB,PB3);
    /* Force the OC1A latch low with clocks stopped, BEFORE capture.
       FOC1A changes OC1A but does not generate an IRQ. */
    TCCR1B=_BV(WGM12);
    TCCR1A=_BV(COM1A1);
    TCCR1C=_BV(FOC1A);
    TCCR1A=_BV(COM1A0);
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



/* Modes 0..5: one bounded hardware experiment per request. */
static const uint16_t periods[]={1024,1024,1001,512,256,64};
static uint8_t run_case(uint16_t seq,uint8_t mode){
    stop_all();
    if(MCUCR&_BV(IVSEL))return 0;
    const uint16_t period=periods[mode];
    const uint8_t mask=mode==1?_BV(OCIE1B):_BV(OCIE1A);
    irq_count=0; TCNT1=0; OCR1A=period-1; OCR1B=period-1;
    TCCR3A=0; TCNT3=0; TIFR3=39; TIFR1=39;
    TIMSK1=mask;
    /* Timer3 counts independently for one 16-bit overflow (~4.096 ms).
       No UART during acquisition. Even under overload RETI permits a main
       instruction; the foreground loop eventually sees TOV3 and executes CLI.
       The fixed ISR cannot hang, and its maximum rate is bounded. */
    TCCR3B=_BV(CS30);
    TCCR1B=_BV(WGM12)|_BV(CS10);
    sei();
    while(!(TIFR3&_BV(TOV3))){
        __asm__ __volatile__("nop\n\tnop" ::: "memory");
    }
    cli();
    TCCR1B=_BV(WGM12); /* keep CTC and OC1A output connected; freeze last level */
    TCCR3B=0;
    const uint16_t tail=TCNT3, count=irq_count, cnt=TCNT1, oa=OCR1A, ob=OCR1B;
    const uint8_t f1=TIFR1, f3=TIFR3, m=TIMSK1, pins=PINB&6u,
                  a=TCCR1A,b=TCCR1B,c=TCCR3B;
    TIMSK1=0;
    /* No STOP here! Do not add a false falling edge to the reference trace. */
    num(seq); puts0(" OK");
    value(mode); value(period); value(count); value(tail);
    value(f1); value(f3); value(m); value(cnt); value(oa); value(ob);
    value(pins); value(a); value(b); value(c); tx('\n');
    return 1;
}
static void execute(char *line){
    char *t[4],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<4){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,m=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>3){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRTIME/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
    }
    if(k==3&&!strcmp(t[1],"PROBE")&&number(t[2],&m)&&m<=5){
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
