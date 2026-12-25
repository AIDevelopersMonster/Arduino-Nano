"""Host regression of exact firmware functions; requires Python 3 and a C++17 compiler.
No AVR, Arduino core, serial port or hardware is emulated.
"""
import os
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] /
          "NANO_P03_ThermostatPID/NANO_P03_ThermostatPID.ino").read_text(encoding="utf-8-sig")

def section(start, end):
    return source[source.index(start):source.index(end, source.index(start))]

types = section("enum Topology", "// ===================== Глобальное состояние")
functions = (
    section("static void applyHardwareOutputs(", "// Timer2: ровно") +
    section("static bool guardChannel(", "// ===================== Жёлтый индикатор") +
    section("static void stepProgramMode(", "// ===================== Главный шаг контура")
)
preamble = r'''
#include <cstdint>
#include <cmath>
#include <cassert>
#include <iostream>
#define F(x) x
#define _BV(x) (1U << (x))
enum { COM1A1=7, COM1A0=6, COM1B1=5, COM1B0=4 };
constexpr uint8_t MASK_OUT1=2, MASK_OUT2=4;
uint8_t SREG=0, TCCR1A=0, PORTB=0;
uint16_t OCR1A=0, OCR1B=0;
uint32_t clockMs=0;
void cli() {}
uint32_t readMsAtomic() { return clockMs; }
uint16_t readSlowTickAtomic() { return 0; }
float clampf(float x,float lo,float hi) { return x<lo?lo:x>hi?hi:x; }
struct SerialStub { template<class... T> void print(T...) {}
  template<class... T> void println(T...) {} } Serial;
void chirpOptional(int) {}
void readRtcReal() {}
'''
globals_ = r'''
ConfigData g_cfg{};
bool g_runEn;
FaultCode g_fault;
uint32_t g_runStartMs;
float g_cmdOut1,g_cmdOut2,g_activeSp,g_tempC;
uint16_t g_physOut1,g_physOut2;
ChannelGuard g_ch1,g_ch2;
uint8_t g_lastActiveCh;
uint32_t g_lastAnyOffMs;
bool g_soakInBand;
uint32_t g_soakRemainMs,g_soakLastMs;
bool g_rampDone,g_rampHolding;
uint8_t g_rampIdx;
uint32_t g_rampHoldRemMs,g_lastRtcPollMs;
RtcStatus g_rtcStatus;
RtcTime g_rtcTime;
'''
checks = r'''
void reset(uint8_t kind=OUT_RELAY, uint16_t wait=2, uint16_t minOn=0) {
  g_cfg={}; g_cfg.topology=TOP_2HC; g_cfg.outType=kind;
  g_cfg.interlockS=wait; g_cfg.minOnS=minOn;
  g_cfg.slowWinS=4; g_cfg.minPulseMs=100;
  g_runEn=true; g_fault=FLT_NONE; g_runStartMs=0;
  g_cmdOut1=g_cmdOut2=0; g_physOut1=g_physOut2=0;
  g_ch1={false,0,false}; g_ch2={false,0,false};
  g_lastActiveCh=0; g_lastAnyOffMs=0; TCCR1A=PORTB=0;
  g_soakInBand=false; g_soakRemainMs=g_soakLastMs=0;
}
void drive(uint32_t t, float a, float b, uint16_t ea, uint16_t eb) {
  clockMs=t; g_cmdOut1=a; g_cmdOut2=b; driveOutputsFromCmd(t);
  assert(g_physOut1==ea && g_physOut2==eb);
  assert(g_ch1.physOn==(ea!=0) && g_ch2.physOn==(eb!=0));
  if(g_cfg.topology==TOP_2HC) assert(!(ea&&eb));
}
void soak(uint32_t t,float temp) {
  clockMs=t; g_tempC=temp; stepProgramMode(g_cfg.tsMs,t);
}
int main() {
  for (auto k : {OUT_RELAY,OUT_PWM,OUT_SLOW}) {
    reset(k); drive(100,100,0,1000,0);
    drive(5000,0,100,0,0); assert(g_ch2.blocked);
    drive(6999,0,100,0,0); drive(7000,0,100,0,1000);
    drive(10000,100,0,0,0); assert(g_ch1.blocked);
    drive(11999,100,0,0,0); drive(12000,100,0,1000,0);
    reset(k,0); drive(100,0,100,0,1000);
    drive(200,100,0,0,0); drive(201,100,0,1000,0);
    drive(300,0,100,0,0); drive(301,0,100,0,1000);
    reset(k,0); drive(100,100,100,1000,0);
    drive(200,100,100,1000,0);
    reset(k,0); drive(100,0,100,0,1000);
    drive(200,100,100,0,1000);
    reset(k,2,3); drive(100,100,0,1000,0);
    drive(1000,0,100,1000,0); drive(3100,0,100,0,0);
    drive(5099,0,100,0,0); drive(5100,0,100,0,1000);
    g_fault=FLT_OPEN; drive(5101,0,100,0,0);
  }
  reset(OUT_PWM,0,3); drive(100,40,0,400,0);
  drive(101,0,40,400,0); g_runEn=false; drive(102,0,0,0,0);
  reset(OUT_RELAY,2); g_cfg.topology=TOP_2ST;
  drive(100,100,100,1000,1000); g_cfg.topology=TOP_2HC;
  clockMs=200; applyHardwareOutputs(0,0);
  drive(2199,100,0,0,0); drive(2200,100,0,1000,0);
  reset(); g_cfg.progMode=PROG_SOAK; g_cfg.soakSp=45;
  g_cfg.soakBand=1; g_cfg.soakSec=1; g_cfg.tsMs=200;
  soak(100,45); soak(300,45); soak(500,47);
  assert(!g_soakInBand && g_runEn);
  soak(700,45); soak(900,45); soak(1100,45); soak(1300,45);
  soak(1500,45); assert(g_runEn);
  soak(1700,45); assert(!g_runEn && g_cfg.progMode==PROG_OFF);
  reset(); g_cfg.progMode=PROG_SOAK; g_cfg.soakSp=45;
  g_cfg.soakBand=1; g_cfg.soakSec=1; g_cfg.tsMs=200;
  soak(100,45); soak(300,45); soak(1000,45);
  assert(g_soakRemainMs==1000 && g_runEn);
  soak(1200,45); g_runEn=false; drive(1201,0,0,0,0);
  g_runEn=true; soak(1400,45); assert(g_soakRemainMs==1000);
  std::cout << "PASS: 3 output types, both transition directions, zero/nonzero interlock, simultaneous requests, MIN_ON/STOP/FAULT, topology change, SOAK reset/gap/STOP\n";
}
'''
with tempfile.TemporaryDirectory() as temp:
    cpp = Path(temp) / "control.cpp"
    exe = Path(temp) / ("control.exe" if os.name == "nt" else "control")
    cpp.write_text(preamble + types + globals_ + functions + checks, encoding="utf-8")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra",
                    str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
