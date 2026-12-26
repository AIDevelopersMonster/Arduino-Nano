#include <cassert>
#include <iostream>
#include <cmath>
#include <string>
#include "../firmware/main.cpp"

static unsigned checks=0;
static void check(bool x,const char *label) {
    if(!x) { std::cerr<<"FAIL "<<label<<"\n"<<host_tx<<"\n"; std::exit(1); }
    ++checks; std::cout<<"PASS "<<label<<"\n";
}
static void rx(const std::string &line) {
    for(unsigned char c:line) { UDR0=c; host_usart_rx(); }
}
static std::string command(const std::string &line) {
    host_tx.clear(); rx(line+"\n"); firmwarePoll(); return host_tx;
}
static bool has(const std::string &s,const std::string &sub) { return s.find(sub)!=std::string::npos; }
static void timeStep(unsigned ms) {
    const unsigned start=g_ms;
    for(unsigned i=0;i<ms;++i) {
        host_timer2();
        if(g_ms%10==0) host_timer4();
        if(g_ms%g_cfg.tsMs==0) host_timer3();
        firmwarePoll();
    }
    assert(g_ms-start==ms);
}
static void defaults() {
    command("RUN 0"); command("EEPROM DEFAULTS"); command("ACK");
    command("SENSOR SIM"); command("DELAY 0 0 0 0");
}
int main() {
    g_rawMcusr=8;
    firmwareInit();
    check(has(host_tx,"THERM/1\r\nSTATE STOP")&&has(host_tx,"T3:0x0D/")&&has(host_tx,"T4:0x0B/"),"boot banner, STOP, Timer3/4 registers");
    check(has(command("ID"),"ID NANO-P03-AS 0.2 THERM/1 ATmega328PB 16000000"),"firmware identity");
    check(ICR1==999 && OCR2A==249 && OCR3A==3124 && OCR4A==2499,"timer register values");
    check(has(command("DIAG"),"MCUT=20.3C") && g_rtcStatus==RTC_ABSENT,"DIAG synthetic ADC, absent RTC");
    defaults(); command("CTRL ONOFF"); command("TOPOLOGY 2HC"); command("SP 35"); command("RUN 1");
    command("SIM TEMP 30"); timeStep(300); check(g_physOut1==1000&&!g_physOut2,"ONOFF heating");
    command("SIM TEMP 40"); timeStep(400); check(!g_physOut1&&g_physOut2==1000,"ONOFF cooling direct transition");
    command("SIM TEMP 35"); timeStep(300); check(!g_physOut1&&!g_physOut2,"ONOFF deadband");
    for(const auto &mode: {"PWM","RELAY","SLOW"}) {
        defaults(); command("TOPOLOGY 2HC"); command(std::string("OUTTYPE ")+mode); command("CTRL MANUAL");
        command("DELAY 0 0 0 2"); command("RUN 1"); command("MAN 100 0");
        timeStep(2200); check(g_physOut1==1000&&!g_physOut2,"manual heating");
        command("MAN 0 100"); check(!g_physOut1&&!g_physOut2,"break before make");
        timeStep(1900); check(!g_physOut1&&!g_physOut2,"interlock holds");
        timeStep(400); check(!g_physOut1&&g_physOut2==1000,"interlock expires");
        command("RUN 0"); check(!g_physOut1&&!g_physOut2,"STOP overrides output");
    }
    defaults(); command("TOPOLOGY 1H"); command("OUTTYPE PWM"); command("CTRL PID");
    command("PLANT 24 6 0.9 0.45"); command("SENSOR PLANT"); command("PID 15 0.8 2"); command("SP 40"); command("RUN 1");
    timeStep(2000); check(g_tempC>26 && g_physOut1>0,"PID on plant");
    command("PLANT 24 2.5 1.2 0.5"); command("SENSOR PLANT"); command("SP 35");
    command("AUTOTUNE START 80 0.5"); host_tx.clear(); timeStep(20000);
    check(g_atHasResult && has(host_tx,"EV ATUNE_DONE Ku="),"autotune completes");
    check(has(command("AUTOTUNE APPLY TL"),"OK ATUNE_APPLY"),"autotune apply");
    defaults(); command("SENSOR SIM"); command("SIM TEMP 45"); command("PROG SOAK 45 2 1");
    timeStep(1000); command("SIM TEMP 48"); host_tx.clear(); timeStep(400);
    check(has(host_tx,"EV SOAK_RESET")&&g_runEn,"SOAK resets out of band");
    command("SIM TEMP 45"); timeStep(1200); check(g_runEn,"SOAK no premature done");
    host_tx.clear(); timeStep(1400); check(!g_runEn&&has(host_tx,"EV SOAK_DONE"),"SOAK completes");
    command("RUN 1"); command("SIM FAULT OPEN"); host_tx.clear(); timeStep(300);
    check(g_fault==FLT_OPEN&&!g_physOut1&&!g_physOut2&&has(host_tx,"EV FAULT OPEN"),"fault OFF");
    command("RUN 0"); command("ACK"); check(g_fault==FLT_NONE,"ACK");
    command("SP 38.5"); check(has(command("EEPROM SAVE"),"OK EEPROM_SAVE"),"EEPROM save");
    command("SP 20"); check(has(command("EEPROM LOAD"),"OK EEPROM_LOAD")&&fabs(g_cfg.spC-38.5)<0.001,"EEPROM load");
    host_eeprom[5]^=1; check(has(command("EEPROM LOAD"),"ERR EEPROM_CRC"),"EEPROM CRC negative");
    check(has(command("RUN 4294967296"),"ERR RANGE_0_1"),"integer overflow rejected");
    check(has(command("SP 999"),"ERR RANGE")&&has(command("BADCMD"),"ERR COMMAND"),"parser negatives");
    check(has(command(std::string(80,'X')),"ERR LONG_LINE"),"long line rejected");
    // TX formatter handles whole, decimal, negative, and hexadecimal fields.
    host_tx.clear(); uart0.print((uint32_t)4294967295U); uart0.write(' '); uart0.print(-2.25f,2); uart0.write(' '); uart0.print((uint16_t)0xAF,HEX);
    check(host_tx=="4294967295 -2.25 AF","UART decimal/hex formatting");
    host_rtc_present=true;
    check(has(command("RTC SET 2026 12 26 13 4 5"),"OK RTC_SET"),"RTC write mock");
    check(has(command("RTC GET"),"2026-12-26 13:04:05"),"RTC read mock");
    defaults(); command("TOPOLOGY 2HC"); command("OUTTYPE PWM"); command("CTRL MANUAL");
    command("DELAY 0 0 3 2"); command("RUN 1"); command("MAN 0 60"); timeStep(2500);
    check(g_physOut2==600, "reverse channel active");
    command("MAN 40 0"); check(g_physOut2==600 && !g_physOut1, "PWM MIN_ON retains previous duty");
    timeStep(1000); check(!g_physOut1 && !g_physOut2, "reverse interlock after MIN_ON");
    timeStep(2200); check(g_physOut1==400 && !g_physOut2, "reverse interlock expires");
    defaults(); command("CTRL ONOFF"); command("SIM TEMP 40");
    command("RAMPSTEP 0 45 0 1"); command("RAMPSTEP 1 0 0 0");
    command("PROG RAMP"); host_tx.clear(); timeStep(1800);
    check(has(host_tx,"EV RAMP_HOLD")&&has(host_tx,"EV RAMP_DONE")&&!g_runEn,"RAMP hold and done");
    host_rtc_present=true;
    command("RTC SET 2026 12 26 13 4 5"); command("PROG SCHED 7 22 32 19"); command("RUN 1");
    timeStep(2500); check(fabs(g_activeSp-32)<0.001,"SCHED daytime");
    command("RTC SET 2026 12 26 23 4 5"); timeStep(2500);
    check(fabs(g_activeSp-19)<0.001,"SCHED nighttime");
    defaults(); command("SIM TEMP 45"); command("PROG SOAK 45 2 1"); timeStep(1000);
    host_timer3(); host_timer3(); host_tx.clear(); firmwarePoll();
    check(has(host_tx,"EV CONTROL_GAP") && g_soakRemainMs==2000,"missed control ticks reset SOAK");
    command("RUN 0"); timeStep(60); PIND|=MASK_BTN; timeStep(60); PIND&=(uint8_t)~MASK_BTN;
    host_int0(); host_tx.clear(); firmwarePoll();
    check(has(host_tx,"EV BTN_RUN 1"),"INT0 button toggles RUN");
    command("RUN 0"); command("STREAM 100"); host_tx.clear(); timeStep(300);
    check(has(host_tx,"STATE STOP"),"stream");
    command("STREAM 0");
    // Test corrupted RX ring: no surviving partial command may run.
    command("RUN 0"); rx(std::string(200,'X')); firmwarePoll();
    check(has(host_tx,"ERR RX_OVERFLOW")&&!g_runEn,"RX overflow");
    rx("\n"); firmwarePoll(); check(has(command("GET"),"STATE STOP"),"RX resync");
    // v0.2: exact wire bytes, independent golden vector, scheduler and mode transitions.
    check(has(command("HELP"),"DVSTREAM"),"HELP lists binary stream");
    check(g_dvStreamMs==0,"binary off by default");
    g_tempC=25.5f; g_activeSp=35.0f; g_cmdOut1=75.0f; g_cmdOut2=0.0f;
    g_physOut1=500; g_physOut2=0; g_pidP=30.0f; g_pidI=2.0f; g_pidD=-3.0f;
    g_adcRaw=512; g_runEn=false; g_ch1.blocked=true; g_ch2.blocked=false;
    g_fault=FLT_OPEN; g_cfg.sensorSrc=SRC_SIM;
    const unsigned char expected[]={
      0x03,
      0x00,0x00,0xCC,0x41, 0x00,0x00,0x0C,0x42,
      0x00,0x00,0x96,0x42, 0x00,0x00,0x00,0x00,
      0x00,0x00,0x48,0x42, 0x00,0x00,0x00,0x00,
      0x00,0x00,0xF0,0x41, 0x00,0x00,0x00,0x40, 0x00,0x00,0x40,0xC0,
      0x78,0x56,0x34,0x12, 0x00,0x02, 0,1,1,2, 0xFC
    };
    host_tx.clear(); reportDvFrame(0x12345678);
    check(sizeof(expected)==48 && host_tx==std::string((const char*)expected,sizeof(expected)),
          "DV exact 48-byte little-endian frame including signed float and physical output");
    defaults();
    command("STREAM 100");
    check(has(command("DVSTREAM 99"),"ERR DVSTREAM")&&g_streamMs==100&&!g_dvStreamMs,"DV invalid period leaves text mode unchanged");
    check(has(command("DVSTREAM 5001"),"ERR DVSTREAM")&&g_streamMs==100,"DV upper bound");
    check(has(command("DVSTREAM 100 extra"),"ERR DVSTREAM")&&g_streamMs==100,"DV extra token rejected");
    check(has(command("DVSTREAM 100"),"OK DVSTREAM 100")&&g_streamMs==0&&g_dvStreamMs==100,"DV selects exclusive periodic format");
    host_tx.clear(); timeStep(99);
    check(host_tx.empty(),"DV no early sample");
    timeStep(1);
    check(host_tx.size()==48&&(unsigned char)host_tx.front()==3&&(unsigned char)host_tx.back()==252,"DV scheduled frame");
    host_tx.clear(); timeStep(200);
    check(host_tx.size()==96&&(unsigned char)host_tx[48]==3&&(unsigned char)host_tx[95]==252,"DV successive complete frames");
    check(has(command("GET"),"STATE STOP"),"ASCII command replies preserved while DV active");
    check(has(command("DVSTREAM 0"),"OK DVSTREAM 0")&&!g_dvStreamMs,"DV stop");
    host_tx.clear(); timeStep(300); check(host_tx.empty(),"DV no frames after stop");
    command("DVSTREAM 100"); command("STREAM 100");
    check(!g_dvStreamMs&&g_streamMs==100,"text STREAM switches off binary");
    host_tx.clear(); timeStep(200); check(has(host_tx,"STATE STOP")&&host_tx.find(char(3))==std::string::npos,"THERM/1 stream after DV");
    command("STREAM 0");
    command("DVSTREAM 100"); command("STREAM 0");
    check(g_dvStreamMs==100,"STREAM 0 affects text only");
    command("DVSTREAM 0");
    // Millisecond wrap-around of the scheduler (no mocked timer interrupts needed).
    g_ms=0xFFFFFFD0u; command("DVSTREAM 100");
    host_tx.clear(); g_ms+=99; firmwarePoll(); check(host_tx.empty(),"DV wrap no early frame");
    ++g_ms; firmwarePoll(); check(host_tx.size()==48,"DV wrap frame");
    command("DVSTREAM 0");
    std::cout<<"HOST PASS "<<checks<<" checks; ConfigData="<<sizeof(ConfigData)<<" bytes\n";
}
