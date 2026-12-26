#include "protocol.h"
#include <cassert>
#include <iostream>

int main() {
    assert(traffic::normalizePort("4") == "COM4");
    assert(traffic::normalizePort("com12") == "COM12");
    assert(traffic::normalizePort("/dev/ttyUSB0") == "/dev/ttyUSB0");

    traffic::DeviceState st;
    assert(traffic::parseState(
        "STATE TICK AUTO GREEN 001 CNT=0/4 OCR1A=62499 BASE=1000 R=4:2:2:1 BLINK=3x400 IRQ RAW=7 IGN=1 ACC=6 DROP=0 T=1234",
        st));
    assert(st.engine == "TICK");
    assert(st.bits == "001");
    assert(st.ocr1a == 62499);
    assert(st.rG == 4 && st.rY == 2 && st.rR == 2 && st.rRY == 1);
    assert(st.raw == 7 && st.ign == 1 && st.acc == 6 && st.tMs == 1234);

    assert(traffic::parseEv("EV GREEN_BLINK 001 STEP=1/6 OCR1A=24999 T=4400", st));
    assert(st.phase == "GREEN_BLINK" && st.cntCur == 1 && st.cntTgt == 6 && st.ocr1a == 24999);

    assert(traffic::parseBounce("BOUNCE RAW=9 IGN=3 DT=12MS T=5000", st));
    assert(st.raw == 9 && st.ign == 3);

    std::string msg;
    assert(traffic::calcPreview("TICK", 1000, 4, 2, 2, 1, msg));
    assert(!traffic::calcPreview("DIRECT", 1000, 8, 4, 4, 2, msg));
    assert(traffic::calcPreview("DIRECT", 250, 2, 1, 4, 1, msg));

    std::cout << "PASS: C++ TRAFFIC/2 protocol unit tests" << std::endl;
    return 0;
}
