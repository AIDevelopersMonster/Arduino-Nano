#include "../firmware/twi0.hpp"
#include <iostream>
#include <cassert>
static void samples(std::initializer_list<TwiSample> s) {
    host_twi_samples=s; host_twi_index=0; host_twi_stop_stuck=false;
}
int main() {
    twi0Init();
    assert(TWBR0==72 && TWSR0==0);
    uint8_t d[2]={0,45};
    samples({{0x08,0},{0x18,0},{0x28,0},{0x28,0}});
    assert(twi0Write(0x68,d,2) && host_twi_index==4);
    samples({{0x08,0},{0x18,0},{0x28,0},{0x10,0},{0x40,0},{0x50,12},{0x58,34}});
    assert(twi0ReadRegisters(0x68,0,d,2)&&d[0]==12&&d[1]==34&&host_twi_index==7);
    samples({{0x08,0},{0x20,0}});
    assert(!twi0Write(0x68,d,2)); // address NACK
    samples({});
    assert(!twi0ReadRegisters(0x68,0,d,2)); // no TWINT
    samples({{0x08,0},{0x18,0},{0x28,0},{0x28,0}});
    host_twi_stop_stuck=true;
    assert(!twi0Write(0x68,d,2) && TWCR0==_BV(TWEN)); // failed STOP -> reinit
    assert(host_twi_stops==5);
    std::cout<<"TWI REGISTER HOST PASS: initialization, write, repeated-start read, NACK, timeout, stuck STOP\n";
}
