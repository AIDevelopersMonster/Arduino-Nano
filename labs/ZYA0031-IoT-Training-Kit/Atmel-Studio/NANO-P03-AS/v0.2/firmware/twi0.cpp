#include "twi0.hpp"
#if defined(P03_HOST_TEST) && !defined(P03_TWI_REGISTER_TEST)
void twi0Init() {}
bool twi0Write(uint8_t a,const uint8_t *d,uint8_t n) { return host_twi_write(a,d,n); }
bool twi0ReadRegisters(uint8_t a,uint8_t r,uint8_t *d,uint8_t n) { return host_twi_read(a,r,d,n); }
#else
// Polling master, 100 kHz. A bounded budget covers the entire transaction;
// no interrupt handler or busy wait can indefinitely block the controller.
static constexpr uint16_t BUDGET=2500; // 2500 * 10 us + loop overhead
void twi0Init() {
    DDRC &= (uint8_t)~(_BV(PC4)|_BV(PC5));
    PORTC |= _BV(PC4)|_BV(PC5); // external pull-ups recommended
    TWSR0=0;
    TWBR0=72; // F_CPU/(16+2*72)=100 kHz
    TWCR0=_BV(TWEN);
}
static bool waitMask(uint8_t mask,bool set,uint16_t &budget) {
    while (((TWCR0&mask)!=0)!=set) {
        if (!budget) return false;
        --budget;
        _delay_us(10);
    }
    return true;
}
static bool step(uint8_t control,uint8_t expected,uint16_t &budget) {
    TWCR0=_BV(TWINT)|_BV(TWEN)|control;
    return waitMask(_BV(TWINT),true,budget) && (TWSR0&0xF8)==expected;
}
static bool start(uint16_t &budget,bool repeated) {
    return step(_BV(TWSTA),repeated?0x10:0x08,budget);
}
static bool send(uint8_t value,uint8_t status,uint16_t &budget) {
    TWDR0=value;
    return step(0,status,budget);
}
static bool finish(bool ok,uint16_t &budget) {
    TWCR0=_BV(TWINT)|_BV(TWEN)|_BV(TWSTO);
    const bool stopped=waitMask(_BV(TWSTO),false,budget);
    if (!stopped) { TWCR0=0; TWCR0=_BV(TWEN); }
    return ok&&stopped;
}
bool twi0Write(uint8_t addr,const uint8_t *data,uint8_t len) {
    uint16_t b=BUDGET;
    bool ok=addr<128 && start(b,false) && send(addr<<1,0x18,b);
    for(uint8_t i=0;ok&&i<len;++i) ok=send(data[i],0x28,b);
    return finish(ok,b);
}
bool twi0ReadRegisters(uint8_t addr,uint8_t reg,uint8_t *data,uint8_t len) {
    if(!len || addr>=128) return false;
    uint16_t b=BUDGET;
    bool ok=start(b,false)&&send(addr<<1,0x18,b)&&send(reg,0x28,b)
       && start(b,true)&&send((addr<<1)|1,0x40,b);
    for(uint8_t i=0;ok&&i<len;++i) {
        const bool last=i==len-1;
        ok=step(last?0:_BV(TWEA),last?0x58:0x50,b);
        if(ok) data[i]=TWDR0;
    }
    return finish(ok,b);
}
#endif
