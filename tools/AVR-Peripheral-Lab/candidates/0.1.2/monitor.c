/* KONTAKTS AVR Peripheral Lab | 0.1.2 OCM CANDIDATE
 * ATmega328PB, 16 MHz, USART0 38400 8N1, no Arduino Core, no timer IRQ.
 * Initial supported modes: Normal and CTC. Never program fuses/Flash.
 * D0/D1 reserved for UART, D7 marker, D2 shared OC3B/OC4B.
 * Register address allowlist generated from devices/ATmega328PB.json.
 * Caution: STOP is a command, not a hardware emergency stop.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error "Build for ATmega328PB and nominal F_CPU=16000000UL"
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>

static void tx(char c) {
    while (!(UCSR0A & _BV(UDRE0))) {}
    UDR0=(uint8_t)c;
}
static void puts0(const char *s) { while(*s) tx(*s++); }
static void dec(uint16_t n) {
    char b[5]; uint8_t i=0;
    do { b[i++]=(char)('0'+n%10); n/=10; } while(n);
    while(i) tx(b[--i]);
}
static void hex16(uint16_t n) {
    puts0("0x");
    for(int8_t i=12;i>=0;i-=4) {
        uint8_t d=(n>>i)&15;
        tx((char)(d<10?'0'+d:'A'+d-10));
    }
}
static void reply(uint16_t seq,const char *s) {
    dec(seq); tx(' '); puts0(s); tx('\n');
}
static void value(uint16_t seq,uint16_t v) {
    dec(seq); puts0(" OK "); hex16(v); tx('\n');
}
/* Strict unsigned decimal or 0x hex. No sign, octal or overflow. */
static uint8_t number(const char *s,uint16_t *out) {
    if(!s || !*s) return 0;
    uint8_t base=10;
    if(s[0]=='0'&&(s[1]=='x'||s[1]=='X')) { base=16; s+=2; }
    if(!*s) return 0;
    uint32_t v=0;
    while(*s) {
        uint8_t d;
        char c=*s++;
        if(c>='0'&&c<='9') d=c-'0';
        else if(c>='a'&&c<='f') d=c-'a'+10;
        else if(c>='A'&&c<='F') d=c-'A'+10;
        else return 0;
        if(d>=base) return 0;
        v=v*base+d;
        if(v>65535UL) return 0;
    }
    *out=(uint16_t)v; return 1;
}
static uint8_t readreg(uint16_t a,uint16_t *v) {
    switch(a) {
    case 0x44: *v=TCCR0A; return 1;
    case 0x45: *v=TCCR0B; return 1;
    case 0x46: *v=TCNT0; return 1;
    case 0x47: *v=OCR0A; return 1;
    case 0x48: *v=OCR0B; return 1;
    case 0x35: *v=TIFR0; return 1;
    case 0x6e: *v=TIMSK0; return 1;
    case 0x80: *v=TCCR1A; return 1;
    case 0x81: *v=TCCR1B; return 1;
    case 0x82: *v=0; return 1;
    case 0x84: *v=TCNT1; return 1;
    case 0x86: *v=ICR1; return 1;
    case 0x88: *v=OCR1A; return 1;
    case 0x8a: *v=OCR1B; return 1;
    case 0x36: *v=TIFR1; return 1;
    case 0x6f: *v=TIMSK1; return 1;
    case 0xb0: *v=TCCR2A; return 1;
    case 0xb1: *v=TCCR2B; return 1;
    case 0xb2: *v=TCNT2; return 1;
    case 0xb3: *v=OCR2A; return 1;
    case 0xb4: *v=OCR2B; return 1;
    case 0x37: *v=TIFR2; return 1;
    case 0x70: *v=TIMSK2; return 1;
    case 0x90: *v=TCCR3A; return 1;
    case 0x91: *v=TCCR3B; return 1;
    case 0x92: *v=0; return 1;
    case 0x94: *v=TCNT3; return 1;
    case 0x96: *v=ICR3; return 1;
    case 0x98: *v=OCR3A; return 1;
    case 0x9a: *v=OCR3B; return 1;
    case 0x38: *v=TIFR3; return 1;
    case 0x71: *v=TIMSK3; return 1;
    case 0xa0: *v=TCCR4A; return 1;
    case 0xa1: *v=TCCR4B; return 1;
    case 0xa2: *v=0; return 1;
    case 0xa4: *v=TCNT4; return 1;
    case 0xa6: *v=ICR4; return 1;
    case 0xa8: *v=OCR4A; return 1;
    case 0xaa: *v=OCR4B; return 1;
    case 0x39: *v=TIFR4; return 1;
    case 0x72: *v=TIMSK4; return 1;
    case 0xb6: *v=ASSR; return 1;
    case 0x43: *v=GTCCR; return 1;
    case 0x64: *v=PRR0; return 1;
    case 0x65: *v=PRR1; return 1;
    case 0x23: *v=PINB; return 1;
    case 0x24: *v=DDRB; return 1;
    case 0x25: *v=PORTB; return 1;
    case 0x29: *v=PIND; return 1;
    case 0x2a: *v=DDRD; return 1;
    case 0x2b: *v=PORTD; return 1;
    case 0x2c: *v=PINE; return 1;
    case 0x2d: *v=DDRE; return 1;
    case 0x2e: *v=PORTE; return 1;
    default:return 0;
    }
}
/* 1=configuration R/W; 2=W1C; 3=ICR; 4=counter/compare value. */
static uint8_t access(uint16_t a,uint16_t *mask) {
    switch(a) {
    case 0x44: *mask=0xf3; return 1;
    case 0x45: *mask=0xf; return 1;
    case 0x46: *mask=0xff; return 4;
    case 0x47: *mask=0xff; return 4;
    case 0x48: *mask=0xff; return 4;
    case 0x35: *mask=0x7; return 2;
    case 0x80: *mask=0xf3; return 1;
    case 0x81: *mask=0xdf; return 1;
    case 0x84: *mask=0xffff; return 4;
    case 0x86: *mask=0xffff; return 3;
    case 0x88: *mask=0xffff; return 4;
    case 0x8a: *mask=0xffff; return 4;
    case 0x36: *mask=0x27; return 2;
    case 0xb0: *mask=0xf3; return 1;
    case 0xb1: *mask=0xf; return 1;
    case 0xb2: *mask=0xff; return 4;
    case 0xb3: *mask=0xff; return 4;
    case 0xb4: *mask=0xff; return 4;
    case 0x37: *mask=0x7; return 2;
    case 0x90: *mask=0x33; return 1;
    case 0x91: *mask=0xdf; return 1;
    case 0x94: *mask=0xffff; return 4;
    case 0x96: *mask=0xffff; return 3;
    case 0x98: *mask=0xffff; return 4;
    case 0x9a: *mask=0xffff; return 4;
    case 0x38: *mask=0x27; return 2;
    case 0xa0: *mask=0x33; return 1;
    case 0xa1: *mask=0xdf; return 1;
    case 0xa4: *mask=0xffff; return 4;
    case 0xa6: *mask=0xffff; return 3;
    case 0xa8: *mask=0xffff; return 4;
    case 0xaa: *mask=0xffff; return 4;
    case 0x39: *mask=0x27; return 2;
    case 0x24: *mask=0xe; return 1;
    case 0x25: *mask=0xe; return 1;
    case 0x2a: *mask=0x7c; return 1;
    case 0x2b: *mask=0x7c; return 1;
    default:*mask=0;return 0;
    }
}
static void writereg(uint16_t a,uint16_t v) {
    switch(a) {
    case 0x44: TCCR0A=(uint8_t)v; break;
    case 0x45: TCCR0B=(uint8_t)v; break;
    case 0x46: TCNT0=(uint8_t)v; break;
    case 0x47: OCR0A=(uint8_t)v; break;
    case 0x48: OCR0B=(uint8_t)v; break;
    case 0x35: TIFR0=(uint8_t)v; break;
    case 0x80: TCCR1A=(uint8_t)v; break;
    case 0x81: TCCR1B=(uint8_t)v; break;
    case 0x84: TCNT1=(uint16_t)v; break;
    case 0x86: ICR1=(uint16_t)v; break;
    case 0x88: OCR1A=(uint16_t)v; break;
    case 0x8a: OCR1B=(uint16_t)v; break;
    case 0x36: TIFR1=(uint8_t)v; break;
    case 0xb0: TCCR2A=(uint8_t)v; break;
    case 0xb1: TCCR2B=(uint8_t)v; break;
    case 0xb2: TCNT2=(uint8_t)v; break;
    case 0xb3: OCR2A=(uint8_t)v; break;
    case 0xb4: OCR2B=(uint8_t)v; break;
    case 0x37: TIFR2=(uint8_t)v; break;
    case 0x90: TCCR3A=(uint8_t)v; break;
    case 0x91: TCCR3B=(uint8_t)v; break;
    case 0x94: TCNT3=(uint16_t)v; break;
    case 0x96: ICR3=(uint16_t)v; break;
    case 0x98: OCR3A=(uint16_t)v; break;
    case 0x9a: OCR3B=(uint16_t)v; break;
    case 0x38: TIFR3=(uint8_t)v; break;
    case 0xa0: TCCR4A=(uint8_t)v; break;
    case 0xa1: TCCR4B=(uint8_t)v; break;
    case 0xa4: TCNT4=(uint16_t)v; break;
    case 0xa6: ICR4=(uint16_t)v; break;
    case 0xa8: OCR4A=(uint16_t)v; break;
    case 0xaa: OCR4B=(uint16_t)v; break;
    case 0x39: TIFR4=(uint8_t)v; break;
    case 0x24: DDRB=(uint8_t)v; break;
    case 0x25: PORTB=(uint8_t)v; break;
    case 0x2a: DDRD=(uint8_t)v; break;
    case 0x2b: PORTD=(uint8_t)v; break;
    default:break;
    }
}
static const uint8_t ctrlA[5]={0x44,0x80,0xB0,0x90,0xA0};
static uint8_t mode(uint8_t n,uint16_t changed,uint16_t v) {
    uint16_t a=0,b=0;
    readreg(ctrlA[n],&a); readreg((uint16_t)(ctrlA[n]+1u),&b);
    if(changed==ctrlA[n]) a=v;
    if(changed==(uint16_t)(ctrlA[n]+1u)) b=v;
    return (uint8_t)((a&3)|((b&(n==0||n==2?8:24))>>1));
}
/* Validate candidate before touching hardware. No PWM, unsafe UART
 * output A for Timer3/4, unverified PE external clock or unarmed double OCM.
 * Normal/CTC register changes can still cause intentional transients. */
static uint8_t ocm_armed;
static uint8_t valid(uint16_t a,uint16_t v) {
    for(uint8_t n=0;n<5;n++) {
        if(a==ctrlA[n]||a==(uint16_t)(ctrlA[n]+1u)) {
            uint8_t m=mode(n,a,v);
            if(n==0||n==2) { if(m!=0&&m!=2) return 0; }
            else if(m!=0&&m!=4&&m!=12) return 0;
            if(n>=3&&a==(uint16_t)(ctrlA[n]+1u)&&(v&7)>=6) return 0;
        }
    }
    if(a==0x90&&(v&0x30)&&(TCCR4A&0x30)&&!ocm_armed) return 0;
    if(a==0xA0&&(v&0x30)&&(TCCR3A&0x30)&&!ocm_armed) return 0;
    if(ocm_armed) {
        /* Configure COM and selector only with the physical driver off. */
        if((DDRD&_BV(PD2)) &&
           ((a==0x90&&((v^TCCR3A)&0x33)) ||
            (a==0xA0&&((v^TCCR4A)&0x33)) ||
            (a==0x2B&&((v^PORTD)&_BV(PD2))))) return 0;
        if(a==0x2A&&(v&_BV(PD2)) &&
           (!(TCCR3A&0x30)||!(TCCR4A&0x30))) return 0;
    }
    if(a==0x45&&(v&7)>=6&&(DDRD&_BV(PD4))) return 0;
    if(a==0x81&&(v&7)>=6&&(DDRD&_BV(PD5))) return 0;
    if(a==0x2A) {
        if((v&_BV(PD4))&&(TCCR0B&7)>=6) return 0;
        if((v&_BV(PD5))&&(TCCR1B&7)>=6) return 0;
    }
    if(a==0x86||a==0x96||a==0xA6) {
        uint8_t n=a==0x86?1:a==0x96?3:4;
        uint16_t b=0; readreg((uint16_t)(ctrlA[n]+1u),&b);
        if(mode(n,0xffff,0)!=12||(b&7)) return 0;
    }
    return 1;
}
static void stop_all(void) {
    DDRD &= (uint8_t)~_BV(PD2);
    ocm_armed=0;
    TCCR0B=0;TCCR1B=0;TCCR2B=0;TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;
    GTCCR=0;
    DDRB &= (uint8_t)~0x0E; DDRD &= (uint8_t)~0x7C;
    PORTB &= (uint8_t)~0x0E; PORTD &= (uint8_t)~0xFC;
}
static uint8_t arm_ocm(void) {
    if(ocm_armed || (TCCR3B&7) || (TCCR4B&7) ||
       (TCCR3A&0x30) || (TCCR4A&0x30) ||
       (DDRD&_BV(PD2)) || (GTCCR&0x80)) return 0;
    PORTD &= (uint8_t)~_BV(PD2);
    ocm_armed=1;
    return 1;
}
static void init(void) {
    cli(); MCUSR=0; wdt_disable(); clock_prescale_set(clock_div_1);
    PRR0 &= (uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1 &= (uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0; UCSR1B=0;
    SPCR0=0; SPCR1=0; TWCR0=0; TWCR1=0;
    ACSR=_BV(ACD);
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    /* Application starts after hardware reset / verified loader. */
    ASSR=0;
    stop_all();
    DDRB &= (uint8_t)~_BV(PB0); PORTB &= (uint8_t)~_BV(PB0);
    DDRE=0; PORTE=0;
    DDRD=(DDRD&(uint8_t)~_BV(PD0))|_BV(PD7);
    PORTD&=(uint8_t)~_BV(PD7);
    TCNT0=0;TCNT1=0;TCNT2=0;TCNT3=0;TCNT4=0;
    TIFR0=7;TIFR1=0x27;TIFR2=7;TIFR3=0x27;TIFR4=0x27;
    UCSR0A=0; UBRR0=25; /* 38400 nominal, +0.16% */
    UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);
    UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}
static uint8_t force(uint16_t t,uint16_t m) {
    if(t>4||!m||(m&~0xC0)||(t>=3&&(m&0x80))) return 0;
    switch(t) {
    case 0:TCCR0B=(TCCR0B&0x0F)|(uint8_t)m;break;
    case 1:TCCR1C=(uint8_t)m;break;
    case 2:TCCR2B=(TCCR2B&0x0F)|(uint8_t)m;break;
    case 3:TCCR3C=(uint8_t)m;break;
    case 4:TCCR4C=(uint8_t)m;break;
    }
    return 1;
}
static void execute(char *line) {
    char *t[7],*p=strtok(line," \r\t"); uint8_t k=0;
    while(p&&k<7) {t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,a=0,b=0,c=0,v=0,m=0;
    if(!k||!number(t[0],&s)||!s) {reply(0,"ERR FRAME");return;}
    if(p||k<2||k>5) {reply(s,"ERR SYNTAX");return;}
    if(k==2) {
        if(!strcmp(t[1],"INFO")) {reply(s,"OK AVRPL/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")) {reply(s,"OK 0.1.2");return;}
        if(!strcmp(t[1],"STOP")) {stop_all();reply(s,"OK");return;}
        if(!strcmp(t[1],"L")) {GTCCR=0;reply(s,"OK");return;}
    }
    if(k==3&&!strcmp(t[1],"OCM")) {
        if(!strcmp(t[2],"STATUS")) {value(s,ocm_armed);return;}
        if(!strcmp(t[2],"DISARM")) {stop_all();reply(s,"OK");return;}
        if(!strcmp(t[2],"ARM")) {
            if(!arm_ocm()) goto denied;
            reply(s,"OK");return;
        }
        goto syntax;
    }
    if(k>=3&&!number(t[2],&a)) goto syntax;
    if(k>=4&&!number(t[3],&b)) goto syntax;
    if(k>=5&&!number(t[4],&c)) goto syntax;
    if(k==3&&!strcmp(t[1],"R")) {
        if(!readreg(a,&v)) goto denied;
        value(s,v);return;
    }
    if(k==3&&!strcmp(t[1],"H")) {
        if(!a||a>3||(GTCCR&0x80)) goto denied;
        GTCCR=(uint8_t)(0x80|a);value(s,GTCCR);return;
    }
    if(k==3&&!strcmp(t[1],"P")) {
        if(!a||a>3||(GTCCR&0x80)) goto denied;
        GTCCR=(uint8_t)a;reply(s,"OK");return;
    }
    if(k==3&&!strcmp(t[1],"MARK")) {
        if(a>1) goto denied;
        if(a)PORTD|=_BV(PD7);else PORTD&=(uint8_t)~_BV(PD7);
        reply(s,"OK");return;
    }
    if(k==4&&!strcmp(t[1],"F")) {
        if(!force(a,b)) goto denied;
        reply(s,"OK");return;
    }
    uint8_t kind=access(a,&m);
    if(k==4&&!strcmp(t[1],"C")) {
        if(kind!=2||!b||(b&~m)) goto denied;
        writereg(a,b);readreg(a,&v);value(s,v);return;
    }
    if(k==4&&!strcmp(t[1],"W")) {
        if(!kind||kind==2||(b&~m)) goto denied;
        readreg(a,&v);v=(v&~m)|b;
    } else if(k==5&&!strcmp(t[1],"M")) {
        /* Mask only stable configuration, not running counters or flags. */
        if(kind!=1||!b||(b&~m)||(c&~b)) goto denied;
        readreg(a,&v);v=(v&~b)|c;
    } else goto syntax;
    if(!valid(a,v)) goto denied;
    writereg(a,v);readreg(a,&v);value(s,v);return;
syntax:reply(s,"ERR SYNTAX");return;
denied:reply(s,"ERR PROTECTED_OR_MODE");
}
int main(void) {
    init();
    char line[96];uint8_t len=0,bad=0;
    for(;;) {
        if(!(UCSR0A&_BV(RXC0))) continue;
        uint8_t status=UCSR0A,c=UDR0;
        if(status&(_BV(FE0)|_BV(DOR0)|_BV(UPE0))) bad=1;
        if(c=='\n') {
            if(bad)reply(0,"ERR FRAME");
            else {line[len]=0;execute(line);}
            len=0;bad=0;continue;
        }
        if(bad)continue;
        if((c<32&&c!='\r'&&c!='\t')||c>126||len>=sizeof(line)-1) bad=1;
        else line[len++]=(char)c;
    }
}
