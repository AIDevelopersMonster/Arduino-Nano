/* KONTAKTS NANO-04.7H / AVRPRIO/1 v0.1.0
 * A.A. Malachevsky, ORCID 0009-0008-6009-3196.
 * ATmega328PB 16 MHz, USART0 polling, D9=A, D10=B. Source candidate.
 * Only one-shot sources, bounded window and watchdog. No fuse/EEPROM writes.
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#if F_CPU != 16000000UL || !defined(__AVR_ATmega328PB__)
#error ATmega328PB 16 MHz required
#endif
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <avr/wdt.h>
#include <util/delay_basic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define SBI(reg,bit) __asm__ __volatile__("sbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define CBI(reg,bit) __asm__ __volatile__("cbi %0,%1"::"I"(_SFR_IO_ADDR(reg)),"I"(bit):"memory")
#define ALWAYS static inline __attribute__((always_inline))
_Static_assert(TIMER2_COMPA_vect_num==7 && TIMER1_COMPA_vect_num==11 && TIMER0_COMPA_vect_num==14,"IRQ vector map");
_Static_assert(_SFR_IO_ADDR(PORTB)==5 && _SFR_IO_ADDR(GPIOR0)==0x1e,"I/O map");
enum {A=1,B=2,C=3,ENTER=1,LEAVE=2,MAX_LOG=8};
typedef struct {uint8_t source,phase,depth,flags,gpior;uint16_t sp;} item_t;
static volatile item_t journal[MAX_LOG];
static volatile uint8_t used,depth,peak,fault,outer,allow_nested;
extern void h7_probe(void);

ALWAYS uint8_t flags(void){
    return (uint8_t)((!!(TIFR2&_BV(OCF2A))) |
       ((!!(TIFR1&_BV(OCF1A)))<<1) | ((!!(TIFR0&_BV(OCF0A)))<<2));
}
ALWAYS uint8_t masks(void){
    return (uint8_t)((!!(TIMSK2&_BV(OCIE2A))) |
       ((!!(TIMSK1&_BV(OCIE1A)))<<1) | ((!!(TIMSK0&_BV(OCIE0A)))<<2));
}
ALWAYS void record(uint8_t id,uint8_t phase){
    uint8_t n=used;
    if(n>=MAX_LOG){fault|=2;return;}
    journal[n].source=id;journal[n].phase=phase;
    journal[n].depth=depth;journal[n].flags=flags();journal[n].gpior=GPIOR0;
    journal[n].sp=SP; /* interrupts disabled at both recording points */
    used=(uint8_t)(n+1);
}
ALWAYS void handler(uint8_t id){
    /* GCC normal ISR prologue completed, I=0. Mask own IRQ before SEI. */
    if(id==A){TIMSK2=0;TCCR2B=0;SBI(PORTB,PB1);}
    else if(id==B){TIMSK1=0;TCCR1B=0;SBI(PORTB,PB2);}
    else{TIMSK0=0;TCCR0B=0;}
    ++depth;
    if(depth>peak)peak=depth;
    if(depth>3)fault|=4;
    record(id,ENTER);
    if(id==outer){
        if(allow_nested && id!=C)sei();
        /* 2048 iterations; nominal loop ~8191 cycles, not a measured ISR duration. */
        _delay_loop_2(2048);
    }else{
        _delay_loop_2(256);
    }
    cli(); /* before exit trace, marker and compiler epilogue */
    record(id,LEAVE);
    --depth;
    if(id==A)CBI(PORTB,PB1);
    else if(id==B)CBI(PORTB,PB2);
}
ISR(TIMER2_COMPA_vect){handler(A);}
ISR(TIMER1_COMPA_vect){handler(B);}
ISR(TIMER0_COMPA_vect){handler(C);}

static void tx(char c){while(!(UCSR0A&_BV(UDRE0))){} UDR0=(uint8_t)c;}
static void puts0(const char *s){while(*s)tx(*s++);}
static void num(uint16_t n){char b[6];utoa((unsigned)n,b,10);puts0(b);}
static void val(uint16_t n){tx(' ');num(n);}
static void reply(uint16_t seq,const char *s){num(seq);tx(' ');puts0(s);tx('\n');}
static void clocks_off(void){TCCR0B=0;TCCR1B=0;TCCR2B=0;}
static void stop_all(void){
    cli();EIMSK=0;PCICR=0;
    TIMSK0=0;TIMSK1=0;TIMSK2=0;TIMSK3=0;TIMSK4=0;
    clocks_off();TCCR3B=0;TCCR4B=0;
    TCCR0A=0;TCCR1A=0;TCCR2A=0;TCCR3A=0;TCCR4A=0;GTCCR=0;
    TIFR0=7;TIFR1=39;TIFR2=7;TIFR3=39;TIFR4=39;EIFR=3;PCIFR=15;
    CBI(PORTB,PB1);CBI(PORTB,PB2);
}
static void init(void){
    cli();MCUSR=0;wdt_disable();clock_prescale_set(clock_div_1);
    PRR0&=(uint8_t)~(_BV(PRUSART0)|_BV(PRTIM0)|_BV(PRTIM1)|_BV(PRTIM2));
    PRR1&=(uint8_t)~(_BV(PRTIM3)|_BV(PRTIM4));
    UCSR0B=0;UCSR1B=0;SPCR0=0;SPCR1=0;TWCR0=0;TWCR1=0;
    ADCSRA=0;ADCSRB=0;DIDR0=0;DIDR1=0;ACSR=_BV(ACD);ASSR=0;
    stop_all();DDRB|=_BV(DDB1)|_BV(DDB2);
    UCSR0A=0;UBRR0=25;UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);UCSR0B=_BV(RXEN0)|_BV(TXEN0);
}
static void start_sources(uint8_t wanted){
    if(wanted&1)TCCR2B=_BV(CS22); /* Timer2 /64, synchronous normal */
    if(wanted&2)TCCR1B=_BV(CS10); /* Timer1 /1, normal */
    if(wanted&4)TCCR0B=_BV(CS01)|_BV(CS00); /* Timer0 /64 */
}
static void arm(uint8_t wanted){
    TIMSK2=(wanted&1)?_BV(OCIE2A):0;
    TIMSK1=(wanted&2)?_BV(OCIE1A):0;
    TIMSK0=(wanted&4)?_BV(OCIE0A):0;
}
static uint8_t run_case(uint16_t seq,uint8_t mode){
    stop_all();
    if((MCUCR&_BV(IVSEL)) || (ASSR&(_BV(AS2)|_BV(EXCLK))))return 0;
    used=0;depth=0;peak=0;fault=0;GPIOR0=0;
    outer=(mode==1 || mode==2)?B:(mode==3?A:0);
    allow_nested=(mode==2 || mode==3);
    /* Normal mode, no OC override. First compare nominally ~1k or ~5k CPU clocks.
       Sequential starting and prescaler phase are not treated as exact simultaneity. */
    TCNT2=0;OCR2A=(mode==1||mode==2)?79:15;
    TCNT1=0;OCR1A=mode==3?5119:1023;
    TCNT0=0;OCR0A=15;
    TCNT3=0;TIFR0=7;TIFR1=39;TIFR2=7;TIFR3=39;
    uint8_t pre=0,pre_mask=0,armed=0;
    uint8_t wanted=mode==0?7:(mode==4||mode==5?1:(mode==6?3:0));
    wdt_reset();wdt_enable(WDTO_250MS);
    TCCR3B=_BV(CS30); /* independent 65536-cycle ceiling */
    if(wanted){
        /* All masks and global I clear: create actual peripheral flags first. */
        start_sources(wanted);
        while((flags()&wanted)!=wanted && !(TIFR3&_BV(TOV3))){}
        clocks_off();
        pre=flags();pre_mask=masks();
        if(pre!=wanted || pre_mask!=0 || (TIFR3&_BV(TOV3)))fault|=1;
        if(mode==5)TIFR2=_BV(OCF2A); /* direct W1C, not read-modify-write */
        arm(wanted);armed=flags();
        if(!fault){
            if(mode==6)h7_probe(); /* fixed instruction sequence; returns with I=0 */
            else sei();
        }
    }else{
        /* Dynamic H2/H3/H4. A and B have different first-compare delays. */
        pre=flags();pre_mask=masks();arm(3);armed=flags();
        if(pre||pre_mask||armed)fault|=1;
        if(!fault){start_sources(3);sei();}
    }
    while(!(TIFR3&_BV(TOV3))){__asm__ __volatile__("nop" ::: "memory");}
    cli();TCCR3B=0;clocks_off();wdt_disable();
    uint16_t tail=TCNT3;
    uint8_t end_flags=flags(),end_masks=masks(),end_i=(uint8_t)!!(SREG&_BV(SREG_I)),
            end_pins=(uint8_t)(PINB&6u),end_gpior=GPIOR0,tov=(uint8_t)!!(TIFR3&_BV(TOV3));
    if(depth)fault|=8;
    stop_all();
    /* Bounded UART output only after the experiment and clocks are stopped.
       Header fields (11+): mode pre pre_mask armed end_flags end_masks n peak
       fault tail end_i end_pins end_gpior tov. Then n*6 trace fields. */
    num(seq);puts0(" OK");val(mode);val(pre);val(pre_mask);val(armed);val(end_flags);val(end_masks);
    val(used);val(peak);val(fault);val(tail);val(end_i);val(end_pins);val(end_gpior);val(tov);
    for(uint8_t i=0;i<used && i<MAX_LOG;i++){
        val(journal[i].source);val(journal[i].phase);val(journal[i].depth);
        val(journal[i].sp);val(journal[i].flags);val(journal[i].gpior);
    }
    tx('\n');return 1;
}
static uint8_t number(const char *p,uint16_t *out){
    if(!p||!*p)return 0;
    uint32_t v=0;
    for(;*p;++p){if(*p<'0'||*p>'9')return 0;v=v*10u+(uint8_t)(*p-'0');if(v>65535UL)return 0;}
    *out=(uint16_t)v;return 1;
}
static void execute(char *line){
    char *t[4],*p=strtok(line," \r\t");uint8_t k=0;
    while(p&&k<4){t[k++]=p;p=strtok(NULL," \r\t");}
    uint16_t s=0,m=0;
    if(!k||!number(t[0],&s)||!s){reply(0,"ERR FRAME");return;}
    if(p||k<2||k>3){reply(s,"ERR SYNTAX");return;}
    if(k==2){
        if(!strcmp(t[1],"INFO")){reply(s,"OK AVRPRIO/1 ATmega328PB 16000000");return;}
        if(!strcmp(t[1],"VERSION")){reply(s,"OK 0.1.0");return;}
        if(!strcmp(t[1],"STOP")){stop_all();reply(s,"OK");return;}
    }
    if(k==3&&!strcmp(t[1],"PROBE")&&number(t[2],&m)&&m<=6){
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
