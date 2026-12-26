#include "protocol.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    assert(therm::normalizePort("4") == "COM4");
    assert(therm::normalizePort("com11") == "COM11");
    assert(therm::normalizePort("/dev/ttyUSB0") == "/dev/ttyUSB0");

    therm::ThermState st;
    assert(therm::parseState(
        "STATE RUN PID 1H PWM SRC=PLANT PROG=OFF FLT=NONE TEMP=34.77 SP=40.00 OUT1=66.0 OUT2=0.0 P1=660 P2=0 ACT=1 BLK=0 P=78.5 I=1.9 D=-14.4 ADC=512 T=6410",
        st));
    assert(st.running && st.ctrl == "PID" && st.topology == "1H" && st.act && !st.blk);
    assert(std::fabs(st.tempC - 34.77) < 1e-3 && std::fabs(st.dTerm + 14.4) < 1e-3);

    assert(therm::parseDiag(
        "DIAG VCC=5012mV MCUT=27.4C ADC8=294 ADC1=531 B=3950 R0=10000 KP=12.00 KI=0.400 KD=4.00 TS=200 WIN=4 DEL=0/0/0/2 RTC=16:30:01 STEPS=12",
        st));
    assert(st.vccMv == 5012 && st.adc8 == 294 && st.adc1 == 531 && std::fabs(st.mcuTempC - 27.4) < 1e-3);

    std::cout << "PASS: C++ THERM/1 protocol unit tests" << std::endl;
    return 0;
}
