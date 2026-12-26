#include "uart0.hpp"
#include <math.h>
Uart0 uart0;
static constexpr uint8_t RX_MASK=127;
static volatile uint8_t rxHead=0, rxTail=0, rxFault=0;
static volatile uint8_t rxData[128];

void Uart0::begin() {
    // U2X=1, UBRR=16 => 117647 baud (+2.12% at 16 MHz), same as MiniCore.
    UCSR0B=0;
    rxHead=rxTail=rxFault=0;
    UCSR0A=_BV(U2X0);
    UBRR0=16;
    UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);
    UCSR0B=_BV(RXEN0)|_BV(TXEN0)|_BV(RXCIE0);
}
ISR(USART0_RX_vect) {
    const uint8_t status=UCSR0A;
    const uint8_t b=UDR0; // read status before data
    const uint8_t next=(rxHead+1)&RX_MASK;
    if ((status&(_BV(FE0)|_BV(DOR0)|_BV(UPE0))) || next==rxTail) {
        rxFault=1;
        return;
    }
    rxData[rxHead]=b;
    rxHead=next;
}
int Uart0::read() {
    if (rxTail==rxHead) return -1;
    const uint8_t b=rxData[rxTail];
    rxTail=(rxTail+1)&RX_MASK;
    return b;
}
bool Uart0::takeRxFault() {
    const uint8_t s=SREG; cli();
    const bool lost=rxFault!=0;
    if (lost) { rxTail=rxHead; rxFault=0; }
    SREG=s;
    return lost;
}
void Uart0::write(uint8_t c) {
#ifdef P03_HOST_TEST
    host_uart_put(c);
#else
    while (!(UCSR0A&_BV(UDRE0))) {} // WDT remains active
    UDR0=c;
#endif
}
void Uart0::print(const FlashText *s) {
    const char *p=reinterpret_cast<const char *>(s);
    for (;;) {
        const uint8_t c=pgm_read_byte(p++);
        if (!c) return;
        write(c);
    }
}
void Uart0::print(uint32_t n,uint8_t base) {
    if (base!=16) base=10;
    char buf[10];
    uint8_t i=0;
    do {
        const uint8_t d=(uint8_t)(n%base);
        buf[i++]=(char)(d<10?'0'+d:'A'+d-10);
        n/=base;
    } while (n);
    while(i) write(buf[--i]);
}
void Uart0::print(int n,uint8_t base) {
    if (n<0 && base==10) { write('-'); print((uint32_t)(0U-(uint32_t)n),base); }
    else print((uint32_t)n,base);
}
void Uart0::print(float n,uint8_t digits) {
    if (isnan(n)) { print(TXT("nan")); return; }
    if (isinf(n)) { print(TXT("inf")); return; }
    if (n<0) { write('-'); n=-n; }
    if (n>=4294967040.0f) { print(TXT("ovf")); return; }
    if (digits>4) digits=4;
    float rounding=0.5f;
    for(uint8_t i=0;i<digits;++i) rounding*=0.1f;
    n+=rounding;
    const uint32_t whole=(uint32_t)n;
    print(whole);
    if (!digits) return;
    write('.');
    float fraction=n-(float)whole;
    while(digits--) {
        fraction*=10;
        uint8_t d=(uint8_t)fraction;
        if(d>9) d=9;
        write('0'+d);
        fraction-=d;
    }
}
