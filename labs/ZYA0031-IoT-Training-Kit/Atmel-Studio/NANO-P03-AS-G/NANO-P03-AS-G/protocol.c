#include "protocol.h"
#include "uart0.h"
#include "hal_328pb.h"
#include "adc_sensors.h"
#include "twi0_rtc.h"
#include "controller.h"
#include <string.h>
#include <math.h>

uint16_t g_streamMs = 0U;

static char    g_rxBuf[80];
static uint8_t g_rxLen      = 0U;
static bool    g_rxOverflow = false;

static const char *top_name_P(uint8_t t) {
    switch (t) {
        case TOP_1H:  return PSTR("1H");
        case TOP_1C:  return PSTR("1C");
        case TOP_2HC: return PSTR("2HC");
        case TOP_2ST: return PSTR("2ST");
    }
    return PSTR("?");
}

static const char *out_name_P(uint8_t o) {
    switch (o) {
        case OUT_PWM:   return PSTR("PWM");
        case OUT_SLOW:  return PSTR("SLOW");
        case OUT_RELAY: return PSTR("RELAY");
    }
    return PSTR("?");
}

static const char *ctrl_name_P(uint8_t c) {
    switch (c) {
        case CTRL_ONOFF:    return PSTR("ONOFF");
        case CTRL_PID:      return PSTR("PID");
        case CTRL_MANUAL:   return PSTR("MANUAL");
        case CTRL_AUTOTUNE: return PSTR("AUTOTUNE");
    }
    return PSTR("?");
}

static const char *src_name_P(uint8_t s) {
    switch (s) {
        case SRC_NTC:   return PSTR("NTC");
        case SRC_PLANT: return PSTR("PLANT");
        case SRC_SIM:   return PSTR("SIM");
    }
    return PSTR("?");
}

static const char *prog_name_P(uint8_t p) {
    switch (p) {
        case PROG_OFF:   return PSTR("OFF");
        case PROG_SOAK:  return PSTR("SOAK");
        case PROG_RAMP:  return PSTR("RAMP");
        case PROG_SCHED: return PSTR("SCHED");
    }
    return PSTR("?");
}

void proto_report_state(void) {
    uint32_t now = hal_millis();
    uart0_puts_P(PSTR("STATE "));
    uart0_puts_P(g_runEn ? PSTR("RUN") : PSTR("STOP"));
    uart0_putc(' '); uart0_puts_P(ctrl_name_P(g_cfg.ctrlMode));
    uart0_putc(' '); uart0_puts_P(top_name_P(g_cfg.topology));
    uart0_putc(' '); uart0_puts_P(out_name_P(g_cfg.outType));
    uart0_puts_P(PSTR(" SRC="));  uart0_puts_P(src_name_P(g_cfg.sensorSrc));
    uart0_puts_P(PSTR(" PROG=")); uart0_puts_P(prog_name_P(g_cfg.progMode));
    uart0_puts_P(PSTR(" FLT="));  uart0_puts_P(ctrl_fault_name_P(g_fault));
    uart0_puts_P(PSTR(" TEMP=")); uart0_print_float(g_tempC, 2);
    uart0_puts_P(PSTR(" SP="));   uart0_print_float(g_activeSp, 2);
    uart0_puts_P(PSTR(" OUT1=")); uart0_print_float(g_cmdOut1, 1);
    uart0_puts_P(PSTR(" OUT2=")); uart0_print_float(g_cmdOut2, 1);
    uart0_puts_P(PSTR(" P1="));   uart0_print_u32(g_physOut1);
    uart0_puts_P(PSTR(" P2="));   uart0_print_u32(g_physOut2);
    uart0_puts_P(PSTR(" ACT="));  uart0_putc((g_physOut1 > 0U || g_physOut2 > 0U) ? '1' : '0');
    uart0_puts_P(PSTR(" BLK="));  uart0_putc((g_ch1.blocked || g_ch2.blocked) ? '1' : '0');
    uart0_puts_P(PSTR(" P="));    uart0_print_float(g_pidP, 1);
    uart0_puts_P(PSTR(" I="));    uart0_print_float(g_pidI, 1);
    uart0_puts_P(PSTR(" D="));    uart0_print_float(g_pidD, 1);
    uart0_puts_P(PSTR(" ADC="));  uart0_print_u32(g_adcRaw);
    uart0_puts_P(PSTR(" T="));    uart0_print_u32(now);
    uart0_puts_P(PSTR("\r\n"));
}

void proto_report_diag(void) {
    adc_read_internal_diag();
    rtc_read();
    uart0_puts_P(PSTR("DIAG VCC=")); uart0_print_u32(g_vccMv);
    uart0_puts_P(PSTR("mV MCUT="));  uart0_print_float(g_mcuTempC, 1);
    uart0_puts_P(PSTR("C ADC8="));   uart0_print_u32(g_adc8Raw);
    uart0_puts_P(PSTR(" ADC1="));    uart0_print_u32(g_adcRaw);
    uart0_puts_P(PSTR(" B="));       uart0_print_float(g_cfg.ntcBeta, 0);
    uart0_puts_P(PSTR(" R0="));      uart0_print_float(g_cfg.ntcR0, 0);
    uart0_puts_P(PSTR(" KP="));      uart0_print_float(g_cfg.kp, 2);
    uart0_puts_P(PSTR(" KI="));      uart0_print_float(g_cfg.ki, 3);
    uart0_puts_P(PSTR(" KD="));      uart0_print_float(g_cfg.kd, 2);
    uart0_puts_P(PSTR(" TS="));      uart0_print_u32(g_cfg.tsMs);
    uart0_puts_P(PSTR(" WIN="));     uart0_print_u32(g_cfg.slowWinS);
    uart0_puts_P(PSTR(" DEL="));     uart0_print_u32(g_cfg.startDelayS);
    uart0_putc('/');                 uart0_print_u32(g_cfg.minOffS);
    uart0_putc('/');                 uart0_print_u32(g_cfg.minOnS);
    uart0_putc('/');                 uart0_print_u32(g_cfg.interlockS);
    uart0_puts_P(PSTR(" RTC="));
    if (g_rtcStatus == RTC_OK) {
        uart0_print_2d(g_rtcTime.hour); uart0_putc(':');
        uart0_print_2d(g_rtcTime.minute); uart0_putc(':');
        uart0_print_2d(g_rtcTime.second);
    } else {
        uart0_puts_P((g_rtcStatus == RTC_HALTED) ? PSTR("HALTED") : PSTR("ABSENT"));
    }
    uart0_puts_P(PSTR(" STEPS=")); uart0_print_u32(g_loopSteps);
    uart0_puts_P(PSTR("\r\n"));
}

/* Бонус bare-metal AS-G: явный вывод расчётных порогов T_ON / T_OFF для режима термостата */
void proto_report_thresh(void) {
    float sp = g_activeSp;
    uart0_puts_P(PSTR("THRESH TOP=")); uart0_puts_P(top_name_P(g_cfg.topology));
    if (g_cfg.topology == TOP_1H) {
        uart0_puts_P(PSTR(" H_ON="));  uart0_print_float(sp - g_cfg.hystLo, 2);
        uart0_puts_P(PSTR(" H_OFF=")); uart0_print_float(sp + g_cfg.hystHi, 2);
    } else if (g_cfg.topology == TOP_1C) {
        uart0_puts_P(PSTR(" C_ON="));  uart0_print_float(sp + g_cfg.hystHi, 2);
        uart0_puts_P(PSTR(" C_OFF=")); uart0_print_float(sp - g_cfg.hystLo, 2);
    } else if (g_cfg.topology == TOP_2HC) {
        float hdb = 0.5f * g_cfg.deadband;
        uart0_puts_P(PSTR(" H_ON="));  uart0_print_float(sp - hdb - g_cfg.hystLo, 2);
        uart0_puts_P(PSTR(" H_OFF=")); uart0_print_float(sp - hdb, 2);
        uart0_puts_P(PSTR(" C_ON="));  uart0_print_float(sp + hdb + g_cfg.hystHi, 2);
        uart0_puts_P(PSTR(" C_OFF=")); uart0_print_float(sp + hdb, 2);
    } else {
        uart0_puts_P(PSTR(" H_ON="));  uart0_print_float(sp - g_cfg.hystLo, 2);
        uart0_puts_P(PSTR(" H_OFF=")); uart0_print_float(sp + g_cfg.hystHi, 2);
        uart0_puts_P(PSTR(" B_ON="));  uart0_print_float(sp - g_cfg.boostDelta, 2);
        uart0_puts_P(PSTR(" B_OFF=")); uart0_print_float(sp - g_cfg.boostDelta + g_cfg.hystHi, 2);
    }
    uart0_puts_P(PSTR(" HYST=")); uart0_print_float(g_cfg.hystLo, 2); uart0_putc('/'); uart0_print_float(g_cfg.hystHi, 2);
    uart0_puts_P(PSTR(" DB="));   uart0_print_float(g_cfg.deadband, 2);
    uart0_puts_P(PSTR(" BST="));  uart0_print_float(g_cfg.boostDelta, 2);
    uart0_puts_P(PSTR("\r\n"));
}

static bool parse_u32(const char *s, uint32_t mn, uint32_t mx, uint32_t *out) {
    if (!s || !*s) return false;
    uint32_t v = 0UL;
    for (const char *p = s; *p; ++p) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10UL + (uint32_t)(*p - '0');
        if (v > mx) return false;
    }
    if (v < mn) return false;
    *out = v;
    return true;
}

static bool parse_float(const char *s, float mn, float mx, float *out) {
    if (!s || !*s) return false;
    const char *p = s;
    bool neg = false;
    if (*p == '-')      { neg = true; p++; }
    else if (*p == '+') { p++; }
    if (!*p) return false;

    uint32_t intPart  = 0UL;
    uint32_t fracPart = 0UL;
    uint32_t fracDiv  = 1UL;
    bool hasDigit = false;
    bool seenDot  = false;

    for (; *p; ++p) {
        if (*p == '.') {
            if (seenDot) return false;
            seenDot = true;
            continue;
        }
        if (*p < '0' || *p > '9') return false;
        hasDigit = true;
        uint8_t d = (uint8_t)(*p - '0');
        if (!seenDot) {
            if (intPart > 10000000UL) return false;
            intPart = intPart * 10UL + d;
        } else if (fracDiv < 10000UL) {
            fracPart = fracPart * 10UL + d;
            fracDiv *= 10UL;
        }
    }
    if (!hasDigit) return false;
    float v = (float)intPart + ((float)fracPart / (float)fracDiv);
    if (neg) v = -v;
    if (v < mn || v > mx) return false;
    *out = v;
    return true;
}

void proto_handle_line(char *line) {
    char *cmd = strtok(line, " ");
    if (!cmd) return;

    if (!strcmp_P(cmd, PSTR("GET"))) {
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("DIAG"))) {
        proto_report_diag();
    } else if (!strcmp_P(cmd, PSTR("REGS"))) {
        hal_report_regs();
    } else if (!strcmp_P(cmd, PSTR("INFO"))) {
        uart0_println_P(PSTR("INFO NANO-P03-AS-G v0.1 BARE-METAL AVR-GCC F_CPU=16000000 PRTIM0=OFF"));
    } else if (!strcmp_P(cmd, PSTR("THRESH"))) {
        proto_report_thresh();
    } else if (!strcmp_P(cmd, PSTR("TONOFF"))) {
        float ton = 0.0f, toff = 0.0f;
        if (!parse_float(strtok(NULL, " "), -45.0f, 150.0f, &ton) ||
            !parse_float(strtok(NULL, " "), -45.0f, 150.0f, &toff) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR TONOFF"));
            return;
        }
        float diff = fabsf(toff - ton);
        if (diff < 0.2f || diff > 40.0f) {
            uart0_println_P(PSTR("ERR TONOFF_SPAN"));
            return;
        }
        g_cfg.topology = (ton < toff) ? TOP_1H : TOP_1C;
        g_cfg.ctrlMode = CTRL_ONOFF;
        g_atActive     = false;
        g_cfg.spC      = 0.5f * (ton + toff);
        g_cfg.hystLo   = 0.5f * diff;
        g_cfg.hystHi   = 0.5f * diff;
        if (g_cfg.progMode == PROG_OFF) g_activeSp = g_cfg.spC;
        uart0_println_P(PSTR("OK TONOFF"));
        proto_report_thresh();
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("RUN"))) {
        uint32_t v = 0UL;
        if (!parse_u32(strtok(NULL, " "), 0UL, 1UL, &v) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RANGE_0_1")); return;
        }
        g_runEn = (v != 0UL);
        if (g_runEn) { g_runStartMs = hal_millis(); g_pidInit = false; }
        else         { g_atActive = false; }
        ctrl_drive_outputs(hal_millis());
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("BTN"))) {
        ctrl_handle_button();
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("ACK"))) {
        ctrl_ack_fault();
        uart0_println_P(PSTR("OK ACK"));
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("TOPOLOGY"))) {
        char *a = strtok(NULL, " ");
        if (!a || strtok(NULL, " ") != NULL) { uart0_println_P(PSTR("ERR FORMAT")); return; }
        if      (!strcmp_P(a, PSTR("1H")))  g_cfg.topology = TOP_1H;
        else if (!strcmp_P(a, PSTR("1C")))  g_cfg.topology = TOP_1C;
        else if (!strcmp_P(a, PSTR("2HC"))) g_cfg.topology = TOP_2HC;
        else if (!strcmp_P(a, PSTR("2ST"))) g_cfg.topology = TOP_2ST;
        else { uart0_println_P(PSTR("ERR TOPOLOGY")); return; }
        g_pidI = 0.0f; g_pidInit = false;
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("OUTTYPE"))) {
        char *a = strtok(NULL, " ");
        if (!a || strtok(NULL, " ") != NULL) { uart0_println_P(PSTR("ERR FORMAT")); return; }
        if      (!strcmp_P(a, PSTR("PWM")))   g_cfg.outType = OUT_PWM;
        else if (!strcmp_P(a, PSTR("SLOW")))  g_cfg.outType = OUT_SLOW;
        else if (!strcmp_P(a, PSTR("RELAY"))) g_cfg.outType = OUT_RELAY;
        else { uart0_println_P(PSTR("ERR OUTTYPE")); return; }
        ctrl_drive_outputs(hal_millis());
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("CTRL"))) {
        char *a = strtok(NULL, " ");
        if (!a || strtok(NULL, " ") != NULL) { uart0_println_P(PSTR("ERR FORMAT")); return; }
        if      (!strcmp_P(a, PSTR("ONOFF")))  { g_cfg.ctrlMode = CTRL_ONOFF;  g_atActive = false; }
        else if (!strcmp_P(a, PSTR("PID")))    { g_cfg.ctrlMode = CTRL_PID;    g_atActive = false; g_pidInit = false; }
        else if (!strcmp_P(a, PSTR("MANUAL"))) { g_cfg.ctrlMode = CTRL_MANUAL; g_atActive = false; }
        else { uart0_println_P(PSTR("ERR CTRL")); return; }
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("SP"))) {
        float v = 0.0f;
        if (!parse_float(strtok(NULL, " "), -45.0f, 150.0f, &v) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RANGE")); return;
        }
        g_cfg.spC = v;
        if (g_cfg.progMode == PROG_OFF) g_activeSp = v;
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("HYST"))) {
        float lo = 0.0f, hi = 0.0f;
        if (!parse_float(strtok(NULL, " "), 0.1f, 20.0f, &lo) ||
            !parse_float(strtok(NULL, " "), 0.1f, 20.0f, &hi) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR HYST")); return;
        }
        g_cfg.hystLo = lo; g_cfg.hystHi = hi;
        uart0_println_P(PSTR("OK HYST"));
    } else if (!strcmp_P(cmd, PSTR("DEADBAND"))) {
        float v = 0.0f;
        if (!parse_float(strtok(NULL, " "), 0.0f, 20.0f, &v) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RANGE")); return;
        }
        g_cfg.deadband = v;
        uart0_println_P(PSTR("OK DEADBAND"));
    } else if (!strcmp_P(cmd, PSTR("BOOST"))) {
        float v = 0.0f;
        if (!parse_float(strtok(NULL, " "), 0.5f, 50.0f, &v) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RANGE")); return;
        }
        g_cfg.boostDelta = v;
        uart0_println_P(PSTR("OK BOOST"));
    } else if (!strcmp_P(cmd, PSTR("PID"))) {
        float kp = 0.0f, ki = 0.0f, kd = 0.0f;
        if (!parse_float(strtok(NULL, " "), 0.0f, 500.0f, &kp) ||
            !parse_float(strtok(NULL, " "), 0.0f, 100.0f, &ki) ||
            !parse_float(strtok(NULL, " "), 0.0f, 500.0f, &kd) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR PID")); return;
        }
        g_cfg.kp = kp; g_cfg.ki = ki; g_cfg.kd = kd;
        if (ki == 0.0f) g_pidI = 0.0f;
        uart0_println_P(PSTR("OK PID"));
    } else if (!strcmp_P(cmd, PSTR("PIDOPT"))) {
        uint32_t ts = 0UL, win = 0UL, minp = 0UL;
        float da = 0.0f;
        if (!parse_u32(strtok(NULL, " "), 100UL, 2000UL, &ts) ||
            !parse_float(strtok(NULL, " "), 0.05f, 1.0f, &da) ||
            !parse_u32(strtok(NULL, " "), 1UL, 30UL, &win) ||
            !parse_u32(strtok(NULL, " "), 50UL, 2000UL, &minp) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR PIDOPT")); return;
        }
        g_cfg.tsMs = (uint16_t)ts; g_cfg.dAlpha = da;
        g_cfg.slowWinS = (uint16_t)win; g_cfg.minPulseMs = (uint16_t)minp;
        hal_configure_timer3_ts(g_cfg.tsMs);
        uart0_println_P(PSTR("OK PIDOPT"));
    } else if (!strcmp_P(cmd, PSTR("DELAY"))) {
        uint32_t sd = 0UL, moff = 0UL, mon = 0UL, ilk = 0UL;
        if (!parse_u32(strtok(NULL, " "), 0UL, 600UL, &sd) ||
            !parse_u32(strtok(NULL, " "), 0UL, 600UL, &moff) ||
            !parse_u32(strtok(NULL, " "), 0UL, 600UL, &mon) ||
            !parse_u32(strtok(NULL, " "), 0UL, 60UL,  &ilk) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR DELAY")); return;
        }
        g_cfg.startDelayS = (uint16_t)sd; g_cfg.minOffS = (uint16_t)moff;
        g_cfg.minOnS = (uint16_t)mon;     g_cfg.interlockS = (uint16_t)ilk;
        uart0_println_P(PSTR("OK DELAY"));
    } else if (!strcmp_P(cmd, PSTR("MAN"))) {
        float o1 = 0.0f, o2 = 0.0f;
        if (!parse_float(strtok(NULL, " "), 0.0f, 100.0f, &o1) ||
            !parse_float(strtok(NULL, " "), 0.0f, 100.0f, &o2) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR MAN")); return;
        }
        g_manOut1 = o1; g_manOut2 = o2;
        if (g_cfg.ctrlMode == CTRL_MANUAL) {
            g_cmdOut1 = o1; g_cmdOut2 = o2;
            ctrl_drive_outputs(hal_millis());
        }
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("SENSOR"))) {
        char *a = strtok(NULL, " ");
        if (!a || strtok(NULL, " ") != NULL) { uart0_println_P(PSTR("ERR FORMAT")); return; }
        if      (!strcmp_P(a, PSTR("NTC")))   { g_cfg.sensorSrc = SRC_NTC;   adc_reset_ema(); }
        else if (!strcmp_P(a, PSTR("PLANT"))) { g_cfg.sensorSrc = SRC_PLANT; ctrl_reset_plant(); g_tempC = g_plantT2; }
        else if (!strcmp_P(a, PSTR("SIM")))   { g_cfg.sensorSrc = SRC_SIM;   g_tempC = g_simTempC; }
        else { uart0_println_P(PSTR("ERR SENSOR")); return; }
        g_pidInit = false;
        proto_report_state();
    } else if (!strcmp_P(cmd, PSTR("PLANT"))) {
        float amb = 0.0f, tau = 0.0f, gh = 0.0f, gc = 0.0f;
        if (!parse_float(strtok(NULL, " "), -40.0f, 60.0f, &amb) ||
            !parse_float(strtok(NULL, " "), 2.0f,  300.0f, &tau) ||
            !parse_float(strtok(NULL, " "), 0.1f,    3.0f, &gh) ||
            !parse_float(strtok(NULL, " "), 0.05f,   2.0f, &gc) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR PLANT")); return;
        }
        g_cfg.plantAmb = amb; g_cfg.plantTau = tau; g_cfg.plantGainH = gh; g_cfg.plantGainC = gc;
        ctrl_reset_plant();
        uart0_println_P(PSTR("OK PLANT"));
    } else if (!strcmp_P(cmd, PSTR("SIM"))) {
        char *sub = strtok(NULL, " ");
        char *val = strtok(NULL, " ");
        if (!sub || !val || strtok(NULL, " ") != NULL) { uart0_println_P(PSTR("ERR SIM")); return; }
        if (!strcmp_P(sub, PSTR("TEMP"))) {
            float t = 0.0f;
            if (!parse_float(val, -60.0f, 200.0f, &t)) { uart0_println_P(PSTR("ERR RANGE")); return; }
            g_simTempC = t;
            if (g_cfg.sensorSrc == SRC_SIM) g_tempC = t;
            proto_report_state();
        } else if (!strcmp_P(sub, PSTR("FAULT"))) {
            if      (!strcmp_P(val, PSTR("NONE")))  g_simFault = 0U;
            else if (!strcmp_P(val, PSTR("OPEN")))  g_simFault = 1U;
            else if (!strcmp_P(val, PSTR("SHORT"))) g_simFault = 2U;
            else { uart0_println_P(PSTR("ERR SIM_FAULT")); return; }
            uart0_println_P(PSTR("OK SIM_FAULT"));
        } else {
            uart0_println_P(PSTR("ERR SIM"));
        }
    } else if (!strcmp_P(cmd, PSTR("LIMITS"))) {
        float tmin = 0.0f, tmax = 0.0f, rdc = 0.0f;
        uint32_t rs = 0UL;
        if (!parse_float(strtok(NULL, " "), -60.0f, 50.0f, &tmin) ||
            !parse_float(strtok(NULL, " "),  10.0f, 200.0f, &tmax) || tmin >= tmax ||
            !parse_u32(strtok(NULL, " "), 0UL, 3600UL, &rs) ||
            !parse_float(strtok(NULL, " "), 0.1f, 20.0f, &rdc) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR LIMITS")); return;
        }
        g_cfg.tMinC = tmin; g_cfg.tMaxC = tmax; g_cfg.runawayS = (uint16_t)rs; g_cfg.runawayDc = rdc;
        uart0_println_P(PSTR("OK LIMITS"));
    } else if (!strcmp_P(cmd, PSTR("NTC"))) {
        float b = 0.0f, r0 = 0.0f, rser = 0.0f, off = 0.0f;
        if (!parse_float(strtok(NULL, " "), 2000.0f, 6000.0f, &b) ||
            !parse_float(strtok(NULL, " "), 1000.0f, 200000.0f, &r0) ||
            !parse_float(strtok(NULL, " "), 1000.0f, 200000.0f, &rser) ||
            !parse_float(strtok(NULL, " "), -20.0f, 20.0f, &off) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR NTC")); return;
        }
        g_cfg.ntcBeta = b; g_cfg.ntcR0 = r0; g_cfg.ntcRser = rser; g_cfg.ntcOffset = off;
        uart0_println_P(PSTR("OK NTC"));
    } else if (!strcmp_P(cmd, PSTR("AUTOTUNE"))) {
        char *sub = strtok(NULL, " ");
        if (!sub) { uart0_println_P(PSTR("ERR ATUNE")); return; }
        if (!strcmp_P(sub, PSTR("START"))) {
            char *sa = strtok(NULL, " ");
            char *sh = strtok(NULL, " ");
            float amp = 80.0f, hy = 0.5f;
            if (sa && !parse_float(sa, 20.0f, 100.0f, &amp)) { uart0_println_P(PSTR("ERR ATUNE_AMP")); return; }
            if (sh && !parse_float(sh,  0.1f,   5.0f, &hy))  { uart0_println_P(PSTR("ERR ATUNE_HYST")); return; }
            ctrl_start_autotune(amp, hy);
        } else if (!strcmp_P(sub, PSTR("STOP"))) {
            g_atActive     = false;
            g_cfg.ctrlMode = CTRL_PID;
            uart0_println_P(PSTR("OK ATUNE_STOP"));
        } else if (!strcmp_P(sub, PSTR("APPLY"))) {
            if (!g_atHasResult) { uart0_println_P(PSTR("ERR NO_ATUNE")); return; }
            char *rule = strtok(NULL, " ");
            if (rule && !strcmp_P(rule, PSTR("ZN"))) {
                g_cfg.kp = g_atZnKp; g_cfg.ki = g_atZnKi; g_cfg.kd = g_atZnKd;
            } else {
                g_cfg.kp = g_atTlKp; g_cfg.ki = g_atTlKi; g_cfg.kd = g_atTlKd;
            }
            uart0_puts_P(PSTR("OK ATUNE_APPLY KP=")); uart0_print_float(g_cfg.kp, 2);
            uart0_puts_P(PSTR(" KI="));               uart0_print_float(g_cfg.ki, 3);
            uart0_puts_P(PSTR(" KD="));               uart0_print_float(g_cfg.kd, 2);
            uart0_puts_P(PSTR("\r\n"));
        } else {
            uart0_println_P(PSTR("ERR ATUNE"));
        }
    } else if (!strcmp_P(cmd, PSTR("PROG"))) {
        char *sub = strtok(NULL, " ");
        if (!sub) { uart0_println_P(PSTR("ERR PROG")); return; }
        if (!strcmp_P(sub, PSTR("OFF"))) {
            g_cfg.progMode = PROG_OFF;
            g_activeSp     = g_cfg.spC;
            proto_report_state();
        } else if (!strcmp_P(sub, PSTR("SOAK"))) {
            float sp = 0.0f, band = 0.0f;
            uint32_t sec = 0UL;
            if (!parse_float(strtok(NULL, " "), -45.0f, 150.0f, &sp) ||
                !parse_u32(strtok(NULL, " "), 1UL, 36000UL, &sec) ||
                !parse_float(strtok(NULL, " "), 0.1f, 10.0f, &band) ||
                strtok(NULL, " ") != NULL) {
                uart0_println_P(PSTR("ERR SOAK")); return;
            }
            g_cfg.soakSp   = sp; g_cfg.soakSec = (uint16_t)sec; g_cfg.soakBand = band;
            g_cfg.progMode = PROG_SOAK;
            g_soakInBand   = false;
            g_soakRemainMs = sec * 1000UL;
            g_activeSp     = sp;
            g_runEn        = true;
            proto_report_state();
        } else if (!strcmp_P(sub, PSTR("RAMP"))) {
            g_cfg.progMode = PROG_RAMP;
            g_rampIdx      = 0U;
            g_rampHolding  = false;
            g_rampDone     = false;
            g_activeSp     = g_tempC;
            g_runEn        = true;
            proto_report_state();
        } else if (!strcmp_P(sub, PSTR("SCHED"))) {
            uint32_t hd = 0UL, hn = 0UL;
            float spd = 0.0f, spn = 0.0f;
            if (!parse_u32(strtok(NULL, " "), 0UL, 23UL, &hd) ||
                !parse_u32(strtok(NULL, " "), 0UL, 23UL, &hn) ||
                !parse_float(strtok(NULL, " "), -45.0f, 150.0f, &spd) ||
                !parse_float(strtok(NULL, " "), -45.0f, 150.0f, &spn) ||
                strtok(NULL, " ") != NULL) {
                uart0_println_P(PSTR("ERR SCHED")); return;
            }
            g_cfg.schedDayH  = (uint8_t)hd; g_cfg.schedNightH  = (uint8_t)hn;
            g_cfg.schedDaySp = spd;         g_cfg.schedNightSp = spn;
            g_cfg.progMode   = PROG_SCHED;
            rtc_read();
            proto_report_state();
        } else {
            uart0_println_P(PSTR("ERR PROG"));
        }
    } else if (!strcmp_P(cmd, PSTR("RAMPSTEP"))) {
        uint32_t idx = 0UL, hold = 0UL;
        float tgt = 0.0f, rate = 0.0f;
        if (!parse_u32(strtok(NULL, " "), 0UL, 3UL, &idx) ||
            !parse_float(strtok(NULL, " "), -45.0f, 150.0f, &tgt) ||
            !parse_float(strtok(NULL, " "), 0.0f, 600.0f, &rate) ||
            !parse_u32(strtok(NULL, " "), 0UL, 36000UL, &hold) ||
            strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RAMPSTEP")); return;
        }
        g_cfg.ramp[idx].targetC  = tgt;
        g_cfg.ramp[idx].rateCMin = rate;
        g_cfg.ramp[idx].holdSec  = (uint16_t)hold;
        uart0_println_P(PSTR("OK RAMPSTEP"));
    } else if (!strcmp_P(cmd, PSTR("RTC"))) {
        char *sub = strtok(NULL, " ");
        if (!sub) { uart0_println_P(PSTR("ERR RTC")); return; }
        if (!strcmp_P(sub, PSTR("GET"))) {
            rtc_read();
            uart0_puts_P(PSTR("RTC "));
            if (g_rtcStatus == RTC_ABSENT) {
                uart0_println_P(PSTR("ABSENT"));
            } else {
                uart0_puts_P((g_rtcStatus == RTC_HALTED) ? PSTR("HALTED ") : PSTR("OK "));
                uart0_print_u32(g_rtcTime.year); uart0_putc('-');
                uart0_print_2d(g_rtcTime.month); uart0_putc('-');
                uart0_print_2d(g_rtcTime.day);   uart0_putc(' ');
                uart0_print_2d(g_rtcTime.hour);  uart0_putc(':');
                uart0_print_2d(g_rtcTime.minute); uart0_putc(':');
                uart0_print_2d(g_rtcTime.second);
                uart0_puts_P(PSTR("\r\n"));
            }
        } else if (!strcmp_P(sub, PSTR("SET"))) {
            uint32_t yr = 0, mo = 0, dy = 0, hh = 0, mm = 0, ss = 0;
            if (!parse_u32(strtok(NULL, " "), 2000UL, 2099UL, &yr) ||
                !parse_u32(strtok(NULL, " "), 1UL, 12UL, &mo) ||
                !parse_u32(strtok(NULL, " "), 1UL, 31UL, &dy) ||
                !parse_u32(strtok(NULL, " "), 0UL, 23UL, &hh) ||
                !parse_u32(strtok(NULL, " "), 0UL, 59UL, &mm) ||
                !parse_u32(strtok(NULL, " "), 0UL, 59UL, &ss) ||
                strtok(NULL, " ") != NULL) {
                uart0_println_P(PSTR("ERR RTC_SET")); return;
            }
            if (!rtc_write((uint16_t)yr, (uint8_t)mo, (uint8_t)dy, (uint8_t)hh, (uint8_t)mm, (uint8_t)ss)) {
                uart0_println_P(PSTR("ERR RTC_IO")); return;
            }
            uart0_println_P(PSTR("OK RTC_SET"));
        } else {
            uart0_println_P(PSTR("ERR RTC"));
        }
    } else if (!strcmp_P(cmd, PSTR("EEPROM"))) {
        char *sub = strtok(NULL, " ");
        if (!sub || strtok(NULL, " ") != NULL) { uart0_println_P(PSTR("ERR EEPROM")); return; }
        if (!strcmp_P(sub, PSTR("SAVE"))) {
            hal_eeprom_save();
            uart0_println_P(PSTR("OK EEPROM_SAVE"));
        } else if (!strcmp_P(sub, PSTR("LOAD"))) {
            if (hal_eeprom_load()) {
                hal_configure_timer3_ts(g_cfg.tsMs);
                g_activeSp = g_cfg.spC;
                uart0_println_P(PSTR("OK EEPROM_LOAD"));
            } else {
                uart0_println_P(PSTR("ERR EEPROM_CRC"));
            }
        } else if (!strcmp_P(sub, PSTR("DEFAULTS"))) {
            config_load_defaults();
            hal_configure_timer3_ts(g_cfg.tsMs);
            g_activeSp = g_cfg.spC;
            uart0_println_P(PSTR("OK DEFAULTS"));
        } else {
            uart0_println_P(PSTR("ERR EEPROM"));
        }
    } else if (!strcmp_P(cmd, PSTR("STREAM"))) {
        uint32_t ms = 0UL;
        if (!parse_u32(strtok(NULL, " "), 0UL, 5000UL, &ms) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR STREAM")); return;
        }
        if (ms > 0UL && ms < 100UL) ms = 100UL;
        g_streamMs = (uint16_t)ms;
        uart0_puts_P(PSTR("OK STREAM ")); uart0_print_u32(g_streamMs); uart0_puts_P(PSTR("\r\n"));
    } else if (!strcmp_P(cmd, PSTR("BEEP"))) {
        uint32_t en = 0UL;
        if (!parse_u32(strtok(NULL, " "), 0UL, 1UL, &en) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RANGE_0_1")); return;
        }
        g_cfg.beepEn = (uint8_t)en;
        if (g_cfg.beepEn) hal_beep_ms(50U);
        uart0_puts_P(PSTR("OK BEEP ")); uart0_print_u32(en); uart0_puts_P(PSTR("\r\n"));
    } else if (!strcmp_P(cmd, PSTR("WDTFS"))) {
        uint32_t en = 0UL;
        if (!parse_u32(strtok(NULL, " "), 0UL, 1UL, &en) || strtok(NULL, " ") != NULL) {
            uart0_println_P(PSTR("ERR RANGE_0_1")); return;
        }
        g_cfg.wdtFsEn = (uint8_t)en;
        if (g_cfg.wdtFsEn) hal_wdt_start_2s(); else hal_wdt_stop();
        uart0_puts_P(PSTR("OK WDTFS ")); uart0_print_u32(en); uart0_puts_P(PSTR("\r\n"));
    } else {
        uart0_println_P(PSTR("ERR COMMAND"));
    }
}

void proto_poll_uart(void) {
    while (uart0_rx_available()) {
        int16_t ch = uart0_getc();
        if (ch < 0) break;
        if (ch == '\r' || ch == '\0') continue;
        if (ch == '\n') {
            if (g_rxOverflow) {
                g_rxOverflow = false;
                g_rxLen      = 0U;
                uart0_println_P(PSTR("ERR LONG_LINE"));
            } else if (g_rxLen > 0U) {
                g_rxBuf[g_rxLen] = '\0';
                g_rxLen          = 0U;
                proto_handle_line(g_rxBuf);
            }
        } else if (g_rxLen < (uint8_t)(sizeof(g_rxBuf) - 1U)) {
            g_rxBuf[g_rxLen++] = (char)ch;
        } else {
            g_rxOverflow = true;
        }
    }
}
