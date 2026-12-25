#include "protocol.h"
#include <cassert>
#include <iostream>

int main() {
    assert(night::normalizePort("4") == "COM4");
    assert(night::normalizePort("com12") == "COM12");
    assert(night::normalizePort("/dev/ttyUSB0") == "/dev/ttyUSB0");

    night::NightState st;
    assert(night::parseState(
        "STATE SMART DAY_AUTO GREEN 001 SLP=PWRDOWN POL=AND NIGHT=0 DARK=0 RTCN=1 LDR=864 TH=300/450 RTC=22:52:52 WIN=22-6 CYC=0/2 BASE=1000 BEEP=0 WDT=0 WAKES=0 T=1",
        st));
    assert(st.opMode == "SMART" && st.policy == "AND" && st.ldrVal == 864 && st.thDark == 300 && st.thLight == 450 && st.rtcNight && !st.isNight);

    assert(night::parseSensor(
        "SENSOR RAW=865 LDR=150 SIMLDR=150 DARK=1 TH=300/450 RTC=OK 2026-12-25 05:30:00 SIMH=-1 RTCN=1 WIN=22-6 POL=AND NIGHT=1 T=4200",
        st));
    assert(st.rawLdr == 865 && st.ldrVal == 150 && st.simLdr == 150 && st.rtcStatus == "OK" && st.isNight);

    assert(night::parseSleepEnter("EV SLEEP_ENTER PWRDOWN LDR=150 NIGHT=1 T=2593", st));
    assert(st.sleeping && st.sleepType == "PWRDOWN" && st.bits == "010");

    assert(night::parseEvPhase("EV RED 100 STEP=0/2 T=3100", st));
    assert(!st.sleeping && st.phase == "RED" && st.bits == "100");

    int td = 0, tl = 0;
    std::string msg;
    assert(night::calcLdrThresholds(200, 860, td, tl, msg));
    assert(td == 431 && tl == 629);
    assert(!night::calcLdrThresholds(500, 510, td, tl, msg));

    std::cout << "PASS: C++ NIGHT/1 protocol unit tests" << std::endl;
    return 0;
}
