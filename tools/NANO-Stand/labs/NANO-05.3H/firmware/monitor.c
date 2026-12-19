/* KONTAKTS NANO-05.3H · ATmega328PB · AVRPWM/3
 * UART0 only, 38400 8N1. Exactly one PWM channel enabled. No IRQ, EEPROM,
 * arbitrary register writes or bootloader/fuse operations.
 * OC0A/B, OC1A/B, OC2A/B and OC3B or OC4B.
 * Fixed TOP, OCRnA as TOP or ICRn as TOP, steady-state only.
 * D0/D1 (UART), D7 and non-lab pins preserved.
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
#define DP (_BV(PORTD2)|_BV(PORTD3)|_BV(PORTD5)|_BV(PORTD6))
#define BP (_BV(PORTB1)|_BV(PORTB2)|_BV(PORTB3))
static uint8_t selected=255, channel=255;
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
    selected=255;channel=255;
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
/* Validate the WGM, TOP source, representable compare and output route. */
static uint8_t source(uint8_t t,uint8_t w){
    if(eight(t)){
        if(w==1||w==3)return 1; /* fixed 255 */
        if(w==5||w==7)return 4; /* OCRnA */
    }else{
        if(w==1||w==5)return 1;
        if(w==2||w==6)return 2;
        if(w==3||w==7)return 3;
        if(w==8||w==10||w==14)return 5; /* ICRn */
        if(w==9||w==11||w==15)return 4;
    }
    return 0;
}
static uint8_t valid(uint16_t t,uint16_t w,uint16_t n,uint16_t top,uint16_t ocr,uint16_t com,uint16_t ch){
    if(t>4||w>15||ch>1||(t>=3&&ch!=1)||!cs_bits((uint8_t)t,n)||(com!=2&&com!=3)||ocr>top||top<3)return 0;
    uint8_t s=source((uint8_t)t,(uint8_t)w);
    if(!s||(s==4&&ch==0)||(eight((uint8_t)t)&&top>255))return 0;
    if(s<=3&&top!=((uint16_t)256u<<(s-1))-1u)return 0;
    return 1;
}
/* Write OCR while stopped in Normal (unbuffered), ICR after setting WGM.
 * Start the clock only after compare, TOP, direction and shared pin are set.
 * Initial output latch transients are outside the stationary measurement.
 */
#define SET8(t,abit,aport,bbit,bport) do { \
    if(s==4)OCR##t##A=(uint8_t)top; \
    if(ch)OCR##t##B=(uint8_t)ocr;else OCR##t##A=(uint8_t)ocr; \
    TCCR##t##A=a;TCCR##t##B=b; \
    if(ch)DDR##bport|=_BV(bbit);else DDR##aport|=_BV(abit); \
    TCCR##t##B=(uint8_t)(b|cs); \
} while(0)
#define SET16(t,abit,aport,bbit,bport) do { \
    if(s==4)OCR##t##A=top; \
    if(ch)OCR##t##B=ocr;else OCR##t##A=ocr; \
    TCCR##t##A=a;TCCR##t##B=b; \
    if(s==5)ICR##t=top; \
    if(ch)DDR##bport|=_BV(bbit);else DDR##aport|=_BV(abit); \
    TCCR##t##B=(uint8_t)(b|cs); \
} while(0)
static void apply(uint8_t t,uint8_t w,uint8_t cs,uint16_t top,uint16_t ocr,uint8_t com,uint8_t ch){
    stop_all();
    uint8_t s=source(t,w);
    uint8_t a=(uint8_t)((com<<(ch?4:6))|(w&3u)),b=(uint8_t)((w&12u)<<1);
    /* Datasheet 19.11.8: PORTD2 must be set for a single OC3B/OC4B without OCM. */
    if(t>=3)PORTD|=_BV(PORTD2);
    switch(t){
        case 0:SET8(0,DDD6,D,DDD5,D);break;
        case 2:SET8(2,DDB3,B,DDD3,D);break;
        case 1:SET16(1,DDB1,B,DDB2,B);break;
        case 3:SET16(3,DDD0,D,DDD2,D);break; /* valid() prohibits A */
        case 4:SET16(4,DDD1,D,DDD2,D);break; /* valid() prohibits A */
    }
    selected=t;channel=ch;
}
static uint8_t running_mask(void){
    return (uint8_t)(((TCCR0B&7u)!=0u)|(((TCCR1B&7u)!=0u)<<1)|
    (((TCCR2B&7u)!=0u)<<2)|(((TCCR3B&7u)!=0u)<<3)|(((TCCR4B&7u)!=0u)<<4));
}
static uint8_t output_mask(void){
    return (uint8_t)(((TCCR0A&0xf0u)!=0u)|(((TCCR1A&0xf0u)!=0u)<<1)|
    (((TCCR2A&0xf0u)!=0u)<<2)|(((TCCR3A&0xf0u)!=0u)<<3)|(((TCCR4A&0xf0u)!=0u)<<4));
}
/* Status includes actual TOP source register value and actual OCR channel.
 * Reads reflect register values; active buffered OCR is not separately visible.
 */
#define READ8(t,abit,aport,bbit,bport) do { \
    a=TCCR##t##A;b=TCCR##t##B;w=(uint8_t)((a&3u)|((b>>1)&4u)); \
    s=source(t,w);top=s==4?OCR##t##A:255; \
    ocr=channel?OCR##t##B:OCR##t##A;count=TCNT##t;m=TIMSK##t; \
    d=channel?((DDR##bport&_BV(bbit))!=0):((DDR##aport&_BV(abit))!=0); \
    p=channel?((PORT##bport&_BV(bbit))!=0):((PORT##aport&_BV(abit))!=0); \
} while(0)
#define READ16(t,abit,aport,bbit,bport) do { \
    a=TCCR##t##A;b=TCCR##t##B;w=(uint8_t)((a&3u)|((b>>1)&12u)); \
    s=source(t,w);top=s==4?OCR##t##A:s==5?ICR##t:s?((uint16_t)256u<<(s-1))-1u:0; \
    ocr=channel?OCR##t##B:OCR##t##A;count=TCNT##t;m=TIMSK##t; \
    d=channel?((DDR##bport&_BV(bbit))!=0):((DDR##aport&_BV(abit))!=0); \
    p=channel?((PORT##bport&_BV(bbit))!=0):((PORT##aport&_BV(abit))!=0); \
} while(0)
static void snapshot(uint16_t seq){
    uint8_t a=0,b=0,d=0,p=0,m=0,w=0,s=0;
    uint16_t top=0,ocr=0,count=0;
    switch(selected){
        case 0:READ8(0,DDD6,D,DDD5,D);break;
        case 2:READ8(2,DDB3,B,DDD3,D);break;
        case 1:READ16(1,DDB1,B,DDB2,B);break;
        case 3:READ16(3,DDD0,D,DDD2,D);break;
        case 4:READ16(4,DDD1,D,DDD2,D);break;
    }
    if(selected==255){d=((DDRD&DP)||(DDRB&BP))!=0;p=((PORTD&DP)||(PORTB&BP))!=0;m=(TIMSK0|TIMSK1|TIMSK2|TIMSK3|TIMSK4);}
    num(seq);out(" OK");val(selected);val(channel);val(a);val(b);val(top);val(ocr);val(d);val(p);val(m);val(count);
    val(running_mask());val(output_mask());val((DDRD&DP));val((DDRB&BP));tx('\n');
}
static void execute(char *line){
    char *t[10],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<10){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,n,w,top,o,com,timer,ch;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRPWM/3 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.4.0-PWM-TOP");return;}
        if(!strcmp(t[1],"SNAP")){snapshot(s);return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
    }
    if(k==9&&!strcmp(t[1],"APPLY")&&number(t[2],&timer)&&number(t[3],&w)&&
       number(t[4],&n)&&number(t[5],&top)&&number(t[6],&o)&&number(t[7],&com)&&
       number(t[8],&ch)&&valid(timer,w,n,top,o,com,ch)){
        apply((uint8_t)timer,(uint8_t)w,cs_bits((uint8_t)timer,n),top,o,(uint8_t)com,(uint8_t)ch);snapshot(s);return;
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
