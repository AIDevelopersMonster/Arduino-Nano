/* KONTAKTS NANO-05.2H · ATmega328PB · AVRPWM/2
 * UART0 only, 38400 8N1. Exactly one PWM channel enabled. No IRQ, EEPROM,
 * arbitrary register writes or bootloader/fuse operations.
 * Timer0 OC0A PD6; Timer1 OC1A PB1; Timer2 OC2A PB3;
 * Timer3/4 OCnB PD2 (one at a time; no OCM); marker PD7.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error ATmega328PB at 16MHz required
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
_Static_assert(_SFR_MEM_ADDR(TCCR0A)==0x44 && _SFR_MEM_ADDR(TCCR0B)==0x45 &&
               _SFR_MEM_ADDR(OCR0A)==0x47 && _SFR_MEM_ADDR(TCCR1A)==0x80 &&
               _SFR_MEM_ADDR(TCCR2A)==0xb0 && _SFR_MEM_ADDR(DDRD)==0x2a,"Timer map");
#define DP (_BV(PORTD2)|_BV(PORTD6)|_BV(PORTD7))
#define BP (_BV(PORTB1)|_BV(PORTB3))
static uint8_t selected=255, updated=0;
static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void out(const char *s){while(*s)tx(*s++);}
static void num(uint16_t v){char b[6];utoa((unsigned)v,b,10);out(b);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');out(s);tx('\n');}
static void val(uint16_t n){tx(' ');num(n);}
static void stop_all(void){
    /* Disconnect only the lab output drivers; preserve UART0 and PE. */
    DDRD&=(uint8_t)~DP; DDRB&=(uint8_t)~BP;
    PORTD&=(uint8_t)~DP; PORTB&=(uint8_t)~BP;
    TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    TCNT0=0;TCNT1=0;TCNT2=0;TCNT3=0;TCNT4=0;
    TIFR0=7;TIFR1=0x27;TIFR2=7;TIFR3=0x27;TIFR4=0x27;
    selected=255;updated=0;
}
static void init(void){
    cli();MCUSR=0;wdt_disable();clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;ACSR=_BV(ACD);ASSR=0;
    EIMSK=0;PCICR=0;GTCCR=0;
    stop_all();
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}
static uint8_t number(const char *p,uint16_t *outv){
    if(!p||!*p)return 0;
    uint32_t v=0;
    for(;*p;++p){if(*p<'0'||*p>'9')return 0;v=v*10u+(uint8_t)(*p-'0');if(v>65535UL)return 0;}
    *outv=(uint16_t)v;return 1;
}
static uint8_t cs_bits(uint8_t timer,uint16_t n){
    if(timer==2){switch(n){case 1:return 1;case 8:return 2;case 32:return 3;case 64:return 4;case 128:return 5;case 256:return 6;case 1024:return 7;default:return 0;}}
    switch(n){case 1:return 1;case 8:return 2;case 64:return 3;case 256:return 4;case 1024:return 5;default:return 0;}
}
static uint8_t eight(uint8_t timer){return timer==0||timer==2;}
static uint8_t valid(uint16_t t,uint16_t w,uint16_t n,uint16_t top,uint16_t ocr,uint16_t com){
    if(t>4||!cs_bits((uint8_t)t,n)||(com!=2&&com!=3)||ocr>top)return 0;
    if(eight((uint8_t)t))return top==255&&(w==1||w==3);
    return top>=3&&top<=1023&&(w==8||w==10||w==14);
}
/* Configure in stopped Normal mode: OCR write is immediate.
 * ICR is legal as TOP only after WGM is set. Start clock LAST.
 * Timer3/4 use COMnB; COMnA remains zero, protecting UART0.
 */
#define SET16(t,reg,bit,port) do { \
    OCR##t##reg=ocr;TCNT##t=0; \
    TCCR##t##A=a;TCCR##t##B=b;ICR##t=top; \
    DDR##port|=_BV(bit);TCCR##t##B=(uint8_t)(b|cs); \
} while(0)
static void apply(uint8_t t,uint8_t w,uint8_t cs,uint16_t top,uint16_t ocr,uint8_t com){
    stop_all();
    uint8_t a=(uint8_t)((com<<(t>=3?4:6))|(w&3u)),b=(uint8_t)((w&12u)<<1);
    DDRD|=_BV(DDD7); /* low reference for marker channel */
    switch(t){
        case 0:OCR0A=(uint8_t)ocr;TCNT0=0;TCCR0A=a;DDRD|=_BV(DDD6);TCCR0B=(uint8_t)(b|cs);break;
        case 2:OCR2A=(uint8_t)ocr;TCNT2=0;TCCR2A=a;DDRB|=_BV(DDB3);TCCR2B=(uint8_t)(b|cs);break;
        case 1:SET16(1,A,DDB1,B);break;
        case 3:SET16(3,B,DDD2,D);break;
        case 4:SET16(4,B,DDD2,D);break;
    }
    selected=t;
}
static uint8_t running_mask(void){
    return (uint8_t)(((TCCR0B&7u)!=0u)|(((TCCR1B&7u)!=0u)<<1)|
    (((TCCR2B&7u)!=0u)<<2)|(((TCCR3B&7u)!=0u)<<3)|(((TCCR4B&7u)!=0u)<<4));
}
static uint8_t output_mask(void){
    return (uint8_t)(((TCCR0A&0xf0u)!=0u)|(((TCCR1A&0xf0u)!=0u)<<1)|
    (((TCCR2A&0xf0u)!=0u)<<2)|(((TCCR3A&0xf0u)!=0u)<<3)|(((TCCR4A&0xf0u)!=0u)<<4));
}
static void snapshot(uint16_t seq){
    uint8_t a=0,b=0,d=0,p=0,m=0;
    uint16_t top=0,ocr=0,count=0;
    switch(selected){
        case 0:a=TCCR0A;b=TCCR0B;top=255;ocr=OCR0A;count=TCNT0;d=(DDRD&_BV(DDD6))!=0;p=(PORTD&_BV(PORTD6))!=0;m=TIMSK0;break;
        case 2:a=TCCR2A;b=TCCR2B;top=255;ocr=OCR2A;count=TCNT2;d=(DDRB&_BV(DDB3))!=0;p=(PORTB&_BV(PORTB3))!=0;m=TIMSK2;break;
        case 1:a=TCCR1A;b=TCCR1B;top=ICR1;ocr=OCR1A;count=TCNT1;d=(DDRB&_BV(DDB1))!=0;p=(PORTB&_BV(PORTB1))!=0;m=TIMSK1;break;
        case 3:a=TCCR3A;b=TCCR3B;top=ICR3;ocr=OCR3B;count=TCNT3;d=(DDRD&_BV(DDD2))!=0;p=(PORTD&_BV(PORTD2))!=0;m=TIMSK3;break;
        case 4:a=TCCR4A;b=TCCR4B;top=ICR4;ocr=OCR4B;count=TCNT4;d=(DDRD&_BV(DDD2))!=0;p=(PORTD&_BV(PORTD2))!=0;m=TIMSK4;break;
    }
    if(selected==255){d=((DDRD&DP)||(DDRB&BP))!=0;p=((PORTD&DP)||(PORTB&BP))!=0;m=(TIMSK0|TIMSK1|TIMSK2|TIMSK3|TIMSK4);}
    num(seq);out(" OK");val(selected);val(a);val(b);val(top);val(ocr);val(d);val(p);val(m);val(count);
    val(running_mask());val(output_mask());val((PORTD&_BV(PORTD7))!=0);tx('\n');
}
/* P6 only. Wait for BOTTOM, then TCNT1=96 on the upward slope.
 * Bounded polling (no interrupts). Mark rises just before OCR1A write,
 * remains high until STOP. Register readback is BUFFER, not active OCR.
 */
static uint8_t wait_count(uint16_t n){
    for(uint32_t limit=0;limit<200000UL;++limit){if(TCNT1==n)return 1;}
    return 0;
}
static void update(uint16_t seq){
    if(selected!=1||updated||ICR1!=255||OCR1A!=63||(TCCR1B&7u)!=3u||(TCCR1A&0xf0u)!=0x80u){
        reply(seq,"ERR UPDATE_SCOPE");return;
    }
    if(!wait_count(0)||!wait_count(96)){stop_all();reply(seq,"ERR UPDATE_TIMEOUT");return;}
    uint16_t before=TCNT1;
    PORTD|=_BV(PORTD7);
    OCR1A=191;
    uint16_t after=TCNT1;updated=1;
    num(seq);out(" OK");val(before);val(after);val(OCR1A);tx('\n');
}
static void execute(char *line){
    char *t[9],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<9){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,n,w,top,o,com,timer;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRPWM/2 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.3.0-PWM-MODES");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
        if(!strcmp(t[1],"UPDATE")){update(s);return;}
    }
    if(k==8&&!strcmp(t[1],"APPLY")&&number(t[2],&timer)&&number(t[3],&w)&&
       number(t[4],&n)&&number(t[5],&top)&&number(t[6],&o)&&number(t[7],&com)&&
       valid(timer,w,n,top,o,com)){
        apply((uint8_t)timer,(uint8_t)w,cs_bits((uint8_t)timer,n),top,o,(uint8_t)com);snapshot(s);return;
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
