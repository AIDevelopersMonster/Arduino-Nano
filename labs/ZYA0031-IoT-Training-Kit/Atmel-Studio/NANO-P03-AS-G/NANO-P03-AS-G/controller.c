#include "controller.h"
#include "hal_328pb.h"
#include "adc_sensors.h"
#include "twi0_rtc.h"
#include "uart0.h"
#include <math.h>

bool      g_runEn      = true;
uint32_t  g_runStartMs = 0;
FaultCode g_fault      = FLT_NONE;
uint8_t   g_simFault   = 0;

float     g_tempC      = 24.0f;
float     g_simTempC   = 24.0f;
float     g_activeSp   = 35.0f;
float     g_plantT1    = 24.0f;
float     g_plantT2    = 24.0f;

float     g_pidP       = 0.0f;
float     g_pidI       = 0.0f;
float     g_pidD       = 0.0f;
static float g_pidPrevT = 24.0f;
bool      g_pidInit    = false;

float     g_cmdOut1    = 0.0f;
float     g_cmdOut2    = 0.0f;
float     g_manOut1    = 0.0f;
float     g_manOut2    = 0.0f;
ChannelGuard g_ch1     = {false, 0UL, false};
ChannelGuard g_ch2     = {false, 0UL, false};

static uint8_t  g_lastActiveCh = 0;
static uint32_t g_lastAnyOffMs = 0;
static bool     g_onoffState1  = false;
static bool     g_onoffState2  = false;

static bool     g_runawayArm     = false;
static uint32_t g_runawayStartMs = 0;
static float    g_runawayStartT  = 0.0f;
static uint32_t g_lastRtcPollMs  = 0;

bool      g_soakInBand    = false;
uint32_t  g_soakRemainMs  = 0;
uint8_t   g_rampIdx       = 0;
bool      g_rampHolding   = false;
static uint32_t g_rampHoldRemMs = 0;
bool      g_rampDone      = false;

bool      g_atActive      = false;
static float    g_atAmpPct       = 80.0f;
static float    g_atHystC        = 0.5f;
static bool     g_atHigh         = true;
static uint8_t  g_atCycles       = 0;
static float    g_atCurMax       = -200.0f;
static float    g_atCurMin       = 500.0f;
static float    g_atSumAmp       = 0.0f;
static uint32_t g_atLastSwitchMs = 0;
static uint32_t g_atSumPeriodMs  = 0;
static uint8_t  g_atPeriodCnt    = 0;
bool      g_atHasResult   = false;
static float    g_atKu           = 0.0f;
static float    g_atTu           = 0.0f;
float     g_atZnKp = 0.0f, g_atZnKi = 0.0f, g_atZnKd = 0.0f;
float     g_atTlKp = 0.0f, g_atTlKi = 0.0f, g_atTlKd = 0.0f;

uint32_t  g_loopSteps = 0;
uint32_t  g_btnCount  = 0;

static inline float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

const char *ctrl_fault_name_P(FaultCode f) {
    switch (f) {
        case FLT_NONE:      return PSTR("NONE");
        case FLT_OPEN:      return PSTR("OPEN");
        case FLT_SHORT:     return PSTR("SHORT");
        case FLT_OVERTEMP:  return PSTR("OVERTEMP");
        case FLT_UNDERTEMP: return PSTR("UNDERTEMP");
        case FLT_RUNAWAY:   return PSTR("RUNAWAY");
    }
    return PSTR("?");
}

void ctrl_reset_plant(void) {
    g_plantT1 = g_cfg.plantAmb;
    g_plantT2 = g_cfg.plantAmb;
}

static void step_thermal_plant(float dtS) {
    float u1 = (float)g_physOut1 / 10.0f;
    float u2 = (float)g_physOut2 / 10.0f;
    float drive = 0.0f;
    if (g_cfg.topology == TOP_1H) {
        drive = g_cfg.plantGainH * u1;
    } else if (g_cfg.topology == TOP_1C) {
        drive = -g_cfg.plantGainC * u2;
    } else if (g_cfg.topology == TOP_2HC) {
        drive = g_cfg.plantGainH * u1 - g_cfg.plantGainC * u2;
    } else {
        drive = g_cfg.plantGainH * (u1 + 0.60f * u2);
    }
    float tau1 = (g_cfg.plantTau < 2.0f) ? 2.0f : g_cfg.plantTau;
    float tau2 = tau1 * 0.28f;
    float tEq  = g_cfg.plantAmb + drive;
    g_plantT1 += (dtS / tau1) * (tEq - g_plantT1);
    g_plantT2 += (dtS / tau2) * (g_plantT1 - g_plantT2);
}

static bool guard_channel(ChannelGuard *ch, bool wantOn, uint8_t chId, uint32_t nowMs) {
    ch->blocked = false;
    if (!g_runEn || g_fault != FLT_NONE) {
        if (ch->physOn) {
            ch->physOn       = false;
            ch->lastChangeMs = nowMs;
            g_lastAnyOffMs   = nowMs;
        }
        return false;
    }

    if (wantOn && !ch->physOn && g_cfg.startDelayS > 0U) {
        if ((uint32_t)(nowMs - g_runStartMs) < (uint32_t)g_cfg.startDelayS * 1000UL) {
            ch->blocked = true;
            return false;
        }
    }

    if (wantOn && !ch->physOn && g_cfg.topology == TOP_2HC && g_cfg.interlockS > 0U) {
        if (g_lastActiveCh != 0U && g_lastActiveCh != chId) {
            if ((uint32_t)(nowMs - g_lastAnyOffMs) < (uint32_t)g_cfg.interlockS * 1000UL) {
                ch->blocked = true;
                return false;
            }
        }
    }

    if (wantOn && !ch->physOn && g_cfg.minOffS > 0U && ch->lastChangeMs > 0UL) {
        if ((uint32_t)(nowMs - ch->lastChangeMs) < (uint32_t)g_cfg.minOffS * 1000UL) {
            ch->blocked = true;
            return false;
        }
    }

    if (!wantOn && ch->physOn && g_cfg.minOnS > 0U) {
        if ((uint32_t)(nowMs - ch->lastChangeMs) < (uint32_t)g_cfg.minOnS * 1000UL) {
            return true;
        }
    }

    if (wantOn != ch->physOn) {
        ch->physOn       = wantOn;
        ch->lastChangeMs = nowMs;
        if (wantOn) g_lastActiveCh = chId;
        else        g_lastAnyOffMs = nowMs;
    }
    return ch->physOn;
}

void ctrl_drive_outputs(uint32_t nowMs) {
    if (!g_runEn || g_fault != FLT_NONE) {
        guard_channel(&g_ch1, false, 1U, nowMs);
        guard_channel(&g_ch2, false, 2U, nowMs);
        hal_apply_outputs(0U, 0U);
        return;
    }

    uint16_t d1 = 0U, d2 = 0U;

    if (g_cfg.outType == OUT_PWM) {
        bool en1 = guard_channel(&g_ch1, g_cmdOut1 >= 0.5f, 1U, nowMs);
        bool en2 = guard_channel(&g_ch2, g_cmdOut2 >= 0.5f, 2U, nowMs);
        d1 = en1 ? (uint16_t)clampf(g_cmdOut1 * 10.0f + 0.5f, 0.0f, 1000.0f) : 0U;
        d2 = en2 ? (uint16_t)clampf(g_cmdOut2 * 10.0f + 0.5f, 0.0f, 1000.0f) : 0U;
    } else if (g_cfg.outType == OUT_RELAY) {
        bool en1 = guard_channel(&g_ch1, g_cmdOut1 >= 50.0f, 1U, nowMs);
        bool en2 = guard_channel(&g_ch2, g_cmdOut2 >= 50.0f, 2U, nowMs);
        d1 = en1 ? 1000U : 0U;
        d2 = en2 ? 1000U : 0U;
    } else {
        uint16_t winTicks = (uint16_t)(g_cfg.slowWinS * 100U);
        if (winTicks < 100U) winTicks = 100U;
        uint16_t minTicks = (uint16_t)(g_cfg.minPulseMs / 10U);
        uint16_t curTick  = hal_slow_tick_10ms();

        uint16_t on1 = (uint16_t)((g_cmdOut1 * (float)winTicks) / 100.0f + 0.5f);
        if (on1 < minTicks) on1 = 0U;
        if (on1 > (uint16_t)(winTicks - minTicks) && g_cmdOut1 > 50.0f) on1 = winTicks;

        uint16_t on2 = (uint16_t)((g_cmdOut2 * (float)winTicks) / 100.0f + 0.5f);
        if (on2 < minTicks) on2 = 0U;
        if (on2 > (uint16_t)(winTicks - minTicks) && g_cmdOut2 > 50.0f) on2 = winTicks;

        bool en1 = guard_channel(&g_ch1, (on1 > 0U) && (curTick < on1), 1U, nowMs);
        bool en2 = guard_channel(&g_ch2, (on2 > 0U) && (curTick < on2), 2U, nowMs);
        d1 = en1 ? 1000U : 0U;
        d2 = en2 ? 1000U : 0U;
    }

    hal_apply_outputs(d1, d2);
}

void ctrl_update_status_led(uint32_t nowMs) {
    bool ledOn = false;
    if (g_fault != FLT_NONE) {
        ledOn = ((nowMs / 150UL) & 1UL) != 0UL;
    } else if (g_ch1.blocked || g_ch2.blocked || g_atActive) {
        ledOn = ((nowMs / 500UL) & 1UL) != 0UL;
    } else if (g_physOut1 > 0U || g_physOut2 > 0U) {
        ledOn = true;
    }
    hal_set_status_led(ledOn);
}

static void trigger_fault(FaultCode f, uint32_t nowMs) {
    if (g_fault == f) return;
    g_fault    = f;
    g_atActive = false;
    g_cmdOut1  = 0.0f;
    g_cmdOut2  = 0.0f;
    hal_apply_outputs(0U, 0U);
    uart0_puts_P(PSTR("EV FAULT ")); uart0_puts_P(ctrl_fault_name_P(f));
    uart0_puts_P(PSTR(" T="));       uart0_print_u32(nowMs);
    uart0_puts_P(PSTR("\r\n"));
    hal_beep_ms(120U);
}

void ctrl_ack_fault(void) {
    g_fault      = FLT_NONE;
    g_simFault   = 0U;
    g_runawayArm = false;
}

void ctrl_handle_button(void) {
    uint32_t now = hal_millis();
    g_btnCount++;
    hal_beep_ms(50U);
    if (g_fault != FLT_NONE) {
        ctrl_ack_fault();
        uart0_puts_P(PSTR("EV BTN_ACK T=")); uart0_print_u32(now); uart0_puts_P(PSTR("\r\n"));
    } else {
        g_runEn = !g_runEn;
        if (g_runEn) {
            g_runStartMs = now;
            g_pidInit    = false;
        }
        uart0_puts_P(PSTR("EV BTN_RUN ")); uart0_putc(g_runEn ? '1' : '0');
        uart0_puts_P(PSTR(" T="));         uart0_print_u32(now);
        uart0_puts_P(PSTR("\r\n"));
    }
    ctrl_drive_outputs(now);
}

void ctrl_start_autotune(float ampPct, float hystC) {
    g_atAmpPct       = clampf(ampPct, 20.0f, 100.0f);
    g_atHystC        = clampf(hystC, 0.1f, 5.0f);
    g_atActive       = true;
    g_atHigh         = (g_tempC <= g_activeSp);
    g_atCycles       = 0U;
    g_atCurMax       = g_tempC;
    g_atCurMin       = g_tempC;
    g_atSumAmp       = 0.0f;
    g_atLastSwitchMs = hal_millis();
    g_atSumPeriodMs  = 0UL;
    g_atPeriodCnt    = 0U;
    g_cfg.ctrlMode   = CTRL_AUTOTUNE;
    g_runEn          = true;

    uart0_puts_P(PSTR("EV ATUNE_START SP=")); uart0_print_float(g_activeSp, 1);
    uart0_puts_P(PSTR(" AMP="));              uart0_print_float(g_atAmpPct, 0);
    uart0_puts_P(PSTR(" HYST="));             uart0_print_float(g_atHystC, 2);
    uart0_puts_P(PSTR("\r\n"));
}

static void step_autotune(uint32_t nowMs) {
    if (g_tempC > g_atCurMax) g_atCurMax = g_tempC;
    if (g_tempC < g_atCurMin) g_atCurMin = g_tempC;

    if (g_atHigh && g_tempC >= g_activeSp + g_atHystC) {
        g_atHigh = false;
    } else if (!g_atHigh && g_tempC <= g_activeSp - g_atHystC) {
        g_atHigh = true;
        uint32_t per = nowMs - g_atLastSwitchMs;
        g_atLastSwitchMs = nowMs;
        g_atCycles++;
        if (g_atCycles >= 2U) {
            float amp = 0.5f * (g_atCurMax - g_atCurMin);
            g_atSumAmp      += amp;
            g_atSumPeriodMs += per;
            g_atPeriodCnt++;
        }
        g_atCurMax = g_tempC;
        g_atCurMin = g_tempC;
    }

    if (g_cfg.topology == TOP_1C) {
        g_cmdOut1 = 0.0f;
        g_cmdOut2 = g_atHigh ? 0.0f : g_atAmpPct;
    } else if (g_cfg.topology == TOP_2HC) {
        g_cmdOut1 = g_atHigh ? g_atAmpPct : 0.0f;
        g_cmdOut2 = g_atHigh ? 0.0f : (g_atAmpPct * 0.5f);
    } else {
        g_cmdOut1 = g_atHigh ? g_atAmpPct : 0.0f;
        g_cmdOut2 = 0.0f;
    }

    if (g_atPeriodCnt >= 3U) {
        float aAvg = g_atSumAmp / (float)g_atPeriodCnt;
        float tuS  = ((float)g_atSumPeriodMs / (float)g_atPeriodCnt) / 1000.0f;
        if (aAvg < 0.05f) aAvg = 0.05f;
        if (tuS  < 0.5f)  tuS  = 0.5f;
        float d = 0.5f * g_atAmpPct;
        g_atKu = (4.0f * d) / (3.1415926f * aAvg);
        g_atTu = tuS;

        g_atZnKp = 0.60f * g_atKu;
        g_atZnKi = 1.20f * g_atKu / g_atTu;
        g_atZnKd = 0.075f * g_atKu * g_atTu;

        g_atTlKp = 0.4545f * g_atKu;
        g_atTlKi = g_atTlKp / (2.2f * g_atTu);
        g_atTlKd = g_atTlKp * g_atTu / 6.3f;

        g_atHasResult  = true;
        g_atActive     = false;
        g_cfg.ctrlMode = CTRL_PID;
        g_pidInit      = false;

        uart0_puts_P(PSTR("EV ATUNE_DONE Ku=")); uart0_print_float(g_atKu, 2);
        uart0_puts_P(PSTR(" Tu="));              uart0_print_float(g_atTu, 2);
        uart0_puts_P(PSTR(" ZN="));              uart0_print_float(g_atZnKp, 2); uart0_putc('/');
        uart0_print_float(g_atZnKi, 3);          uart0_putc('/'); uart0_print_float(g_atZnKd, 2);
        uart0_puts_P(PSTR(" TL="));              uart0_print_float(g_atTlKp, 2); uart0_putc('/');
        uart0_print_float(g_atTlKi, 3);          uart0_putc('/'); uart0_print_float(g_atTlKd, 2);
        uart0_puts_P(PSTR("\r\n"));
        hal_beep_ms(80U);
    }
}

static void step_program_mode(uint32_t dtMs, uint32_t nowMs) {
    if (!g_runEn || g_fault != FLT_NONE) return;

    if (g_cfg.progMode == PROG_OFF) {
        g_activeSp = g_cfg.spC;
        return;
    }

    if (g_cfg.progMode == PROG_SOAK) {
        g_activeSp = g_cfg.soakSp;
        if (!g_soakInBand) {
            if (fabsf(g_tempC - g_cfg.soakSp) <= g_cfg.soakBand) {
                g_soakInBand = true;
                uart0_puts_P(PSTR("EV SOAK_START SP=")); uart0_print_float(g_cfg.soakSp, 1);
                uart0_puts_P(PSTR(" SEC="));             uart0_print_u32(g_cfg.soakSec);
                uart0_puts_P(PSTR("\r\n"));
            }
        } else {
            if (g_soakRemainMs > dtMs) {
                g_soakRemainMs -= dtMs;
            } else {
                g_soakRemainMs = 0UL;
                g_runEn        = false;
                g_cfg.progMode = PROG_OFF;
                uart0_puts_P(PSTR("EV SOAK_DONE T=")); uart0_print_u32(nowMs);
                uart0_puts_P(PSTR("\r\n"));
                hal_beep_ms(150U);
            }
        }
        return;
    }

    if (g_cfg.progMode == PROG_RAMP) {
        if (g_rampDone || g_rampIdx >= 4U) {
            g_runEn = false;
            return;
        }
        const RampStep *st = &g_cfg.ramp[g_rampIdx];
        if (st->holdSec == 0U && st->rateCMin <= 0.0f && fabsf(st->targetC) < 0.01f) {
            g_rampDone = true;
            g_runEn    = false;
            uart0_puts_P(PSTR("EV RAMP_DONE T=")); uart0_print_u32(nowMs); uart0_puts_P(PSTR("\r\n"));
            hal_beep_ms(150U);
            return;
        }
        if (!g_rampHolding) {
            float maxStep = (st->rateCMin > 0.0f) ? (st->rateCMin * ((float)dtMs / 60000.0f)) : 1000.0f;
            float diff = st->targetC - g_activeSp;
            if (fabsf(diff) <= maxStep) {
                g_activeSp      = st->targetC;
                g_rampHolding   = true;
                g_rampHoldRemMs = (uint32_t)st->holdSec * 1000UL;
                uart0_puts_P(PSTR("EV RAMP_HOLD STEP=")); uart0_print_u32(g_rampIdx);
                uart0_puts_P(PSTR(" SP="));               uart0_print_float(g_activeSp, 1);
                uart0_puts_P(PSTR(" SEC="));              uart0_print_u32(st->holdSec);
                uart0_puts_P(PSTR("\r\n"));
            } else {
                g_activeSp += (diff > 0.0f) ? maxStep : -maxStep;
            }
        } else {
            if (g_rampHoldRemMs > dtMs) {
                g_rampHoldRemMs -= dtMs;
            } else {
                g_rampHoldRemMs = 0UL;
                g_rampHolding   = false;
                g_rampIdx++;
                if (g_rampIdx >= 4U ||
                    (g_cfg.ramp[g_rampIdx].holdSec == 0U &&
                     g_cfg.ramp[g_rampIdx].rateCMin <= 0.0f &&
                     fabsf(g_cfg.ramp[g_rampIdx].targetC) < 0.01f)) {
                    g_rampDone = true;
                    g_runEn    = false;
                    uart0_puts_P(PSTR("EV RAMP_DONE T=")); uart0_print_u32(nowMs); uart0_puts_P(PSTR("\r\n"));
                    hal_beep_ms(150U);
                } else {
                    uart0_puts_P(PSTR("EV RAMP_STEP ")); uart0_print_u32(g_rampIdx); uart0_puts_P(PSTR("\r\n"));
                }
            }
        }
        return;
    }

    if (g_cfg.progMode == PROG_SCHED) {
        if ((uint32_t)(nowMs - g_lastRtcPollMs) >= 2000UL) {
            g_lastRtcPollMs = nowMs;
            rtc_read();
        }
        if (g_rtcStatus == RTC_OK) {
            uint8_t h = g_rtcTime.hour;
            bool isDay = (g_cfg.schedDayH < g_cfg.schedNightH)
                ? (h >= g_cfg.schedDayH && h < g_cfg.schedNightH)
                : (h >= g_cfg.schedDayH || h < g_cfg.schedNightH);
            g_activeSp = isDay ? g_cfg.schedDaySp : g_cfg.schedNightSp;
        } else {
            g_activeSp = g_cfg.spC;
        }
    }
}

void ctrl_step(uint32_t nowMs) {
    float dtS = (float)g_cfg.tsMs / 1000.0f;
    g_loopSteps++;

    FaultCode sensFault = FLT_NONE;
    if (g_cfg.sensorSrc == SRC_NTC) {
        float tc = g_tempC;
        if (!adc_read_ntc_temp(g_simFault, &tc, &sensFault)) {
            trigger_fault(sensFault, nowMs);
            return;
        }
        g_tempC = tc;
    } else if (g_cfg.sensorSrc == SRC_PLANT) {
        if (g_simFault == 1U) { trigger_fault(FLT_OPEN, nowMs); return; }
        if (g_simFault == 2U) { trigger_fault(FLT_SHORT, nowMs); return; }
        step_thermal_plant(dtS);
        g_tempC = g_plantT2;
    } else {
        if (g_simFault == 1U) { trigger_fault(FLT_OPEN, nowMs); return; }
        if (g_simFault == 2U) { trigger_fault(FLT_SHORT, nowMs); return; }
        g_tempC = g_simTempC;
    }

    if (g_tempC > g_cfg.tMaxC) { trigger_fault(FLT_OVERTEMP, nowMs); return; }
    if (g_tempC < g_cfg.tMinC) { trigger_fault(FLT_UNDERTEMP, nowMs); return; }

    step_program_mode(g_cfg.tsMs, nowMs);

    if (!g_runEn || g_fault != FLT_NONE) {
        g_cmdOut1 = 0.0f;
        g_cmdOut2 = 0.0f;
        g_pidP = g_pidD = 0.0f;
        g_runawayArm = false;
        ctrl_drive_outputs(nowMs);
        return;
    }

    if (g_cfg.ctrlMode == CTRL_MANUAL) {
        g_cmdOut1 = g_manOut1;
        g_cmdOut2 = g_manOut2;
        g_pidI = (g_cfg.topology == TOP_2HC) ? (g_manOut1 - g_manOut2)
               : ((g_cfg.topology == TOP_1C) ? g_manOut2 : g_manOut1);
        g_pidPrevT = g_tempC;
        g_pidInit  = true;
    } else if (g_cfg.ctrlMode == CTRL_AUTOTUNE && g_atActive) {
        step_autotune(nowMs);
    } else if (g_cfg.ctrlMode == CTRL_ONOFF) {
        float sp = g_activeSp;
        if (g_cfg.topology == TOP_1H) {
            if (g_tempC <= sp - g_cfg.hystLo)      g_onoffState1 = true;
            else if (g_tempC >= sp + g_cfg.hystHi) g_onoffState1 = false;
            g_cmdOut1 = g_onoffState1 ? 100.0f : 0.0f;
            g_cmdOut2 = 0.0f;
        } else if (g_cfg.topology == TOP_1C) {
            if (g_tempC >= sp + g_cfg.hystHi)      g_onoffState2 = true;
            else if (g_tempC <= sp - g_cfg.hystLo) g_onoffState2 = false;
            g_cmdOut1 = 0.0f;
            g_cmdOut2 = g_onoffState2 ? 100.0f : 0.0f;
        } else if (g_cfg.topology == TOP_2HC) {
            float halfDb = 0.5f * g_cfg.deadband;
            if (g_tempC <= sp - halfDb - g_cfg.hystLo) { g_onoffState1 = true;  g_onoffState2 = false; }
            else if (g_tempC >= sp - halfDb)           { g_onoffState1 = false; }
            if (g_tempC >= sp + halfDb + g_cfg.hystHi) { g_onoffState2 = true;  g_onoffState1 = false; }
            else if (g_tempC <= sp + halfDb)           { g_onoffState2 = false; }
            g_cmdOut1 = g_onoffState1 ? 100.0f : 0.0f;
            g_cmdOut2 = g_onoffState2 ? 100.0f : 0.0f;
        } else {
            if (g_tempC <= sp - g_cfg.hystLo)                       g_onoffState1 = true;
            else if (g_tempC >= sp + g_cfg.hystHi)                  g_onoffState1 = false;
            if (g_tempC <= sp - g_cfg.boostDelta)                   g_onoffState2 = true;
            else if (g_tempC >= sp - g_cfg.boostDelta + g_cfg.hystHi) g_onoffState2 = false;
            g_cmdOut1 = g_onoffState1 ? 100.0f : 0.0f;
            g_cmdOut2 = (g_onoffState1 && g_onoffState2) ? 100.0f : 0.0f;
        }
    } else {
        float err = g_activeSp - g_tempC;
        if (g_cfg.topology == TOP_1C) err = -err;

        if (!g_pidInit) {
            g_pidPrevT = g_tempC;
            g_pidD     = 0.0f;
            g_pidInit  = true;
        }

        float dMeas = (g_tempC - g_pidPrevT) / dtS;
        g_pidPrevT  = g_tempC;
        float rawD  = (g_cfg.topology == TOP_1C) ? (g_cfg.kd * dMeas) : (-g_cfg.kd * dMeas);
        g_pidD      = g_cfg.dAlpha * rawD + (1.0f - g_cfg.dAlpha) * g_pidD;
        g_pidP      = g_cfg.kp * err;

        float outLo = (g_cfg.topology == TOP_2HC) ? -100.0f : 0.0f;
        float outHi = 100.0f;
        float uRaw  = g_pidP + g_pidI + g_pidD;

        bool satHi = (uRaw >= outHi) && (err > 0.0f);
        bool satLo = (uRaw <= outLo) && (err < 0.0f);
        if (!satHi && !satLo && g_cfg.ki > 0.0f) {
            g_pidI = clampf(g_pidI + g_cfg.ki * err * dtS, outLo, outHi);
        }
        float u = clampf(g_pidP + g_pidI + g_pidD, outLo, outHi);

        if (g_cfg.topology == TOP_1H) {
            g_cmdOut1 = u; g_cmdOut2 = 0.0f;
        } else if (g_cfg.topology == TOP_1C) {
            g_cmdOut1 = 0.0f; g_cmdOut2 = u;
        } else if (g_cfg.topology == TOP_2HC) {
            float halfDb = 0.5f * g_cfg.deadband;
            if (fabsf(g_activeSp - g_tempC) <= halfDb) {
                g_cmdOut1 = 0.0f; g_cmdOut2 = 0.0f;
            } else if (u >= 0.0f) {
                g_cmdOut1 = u; g_cmdOut2 = 0.0f;
            } else {
                g_cmdOut1 = 0.0f; g_cmdOut2 = -u;
            }
        } else {
            g_cmdOut1 = u;
            g_cmdOut2 = ((g_activeSp - g_tempC) >= g_cfg.boostDelta && u > 50.0f) ? 100.0f : 0.0f;
        }
    }

    if (g_cfg.runawayS > 0U && g_cmdOut1 >= 90.0f && g_cfg.ctrlMode != CTRL_MANUAL) {
        if (!g_runawayArm) {
            g_runawayArm     = true;
            g_runawayStartMs = nowMs;
            g_runawayStartT  = g_tempC;
        } else if ((uint32_t)(nowMs - g_runawayStartMs) >= (uint32_t)g_cfg.runawayS * 1000UL) {
            if ((g_tempC - g_runawayStartT) < g_cfg.runawayDc) {
                trigger_fault(FLT_RUNAWAY, nowMs);
                return;
            }
            g_runawayStartMs = nowMs;
            g_runawayStartT  = g_tempC;
        }
    } else {
        g_runawayArm = false;
    }

    ctrl_drive_outputs(nowMs);
}
