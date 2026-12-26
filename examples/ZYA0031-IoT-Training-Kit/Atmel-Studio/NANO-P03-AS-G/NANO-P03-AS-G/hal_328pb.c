#include "hal_328pb.h"
#include "uart0.h"
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <avr/eeprom.h>
#include <util/delay.h>
#include <stddef.h>
#include <string.h>

ConfigData g_cfg;
uint8_t  g_mcusrBoot = 0;
uint16_t g_physOut1  = 0;
uint16_t g_physOut2  = 0;

static volatile uint32_t g_ms           = 0;
static volatile uint8_t  g_relStable    = 0;
static volatile bool     g_btnArmed     = true;
static volatile uint32_t g_lastPressMs  = 0;
static volatile uint8_t  g_btnPending   = 0;
static volatile bool     g_pidTick      = false;
static volatile uint16_t g_slowTick10ms = 0;

/* Захват флагов сброса MCUSR, переданных загрузчиком MiniCore Urboot в r2 */
volatile uint8_t g_urbootR2 __attribute__((section(".noinit"), used, externally_visible));
void captureUrbootResetFlags(void) __attribute__((naked, used, section(".init0")));
void captureUrbootResetFlags(void) {
    __asm__ __volatile__("sts g_urbootR2, r2" ::: "memory");
}

uint8_t crc8_calc(const uint8_t *data, uint16_t len) {
    uint8_t crc = 0x00U;
    for (uint16_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8U; ++b) {
            crc = (crc & 0x80U) ? (uint8_t)((crc << 1) ^ 0x07U) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

void config_load_defaults(void) {
    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.magic       = EEPROM_MAGIC;
    g_cfg.ver         = EEPROM_VER;
    g_cfg.topology    = TOP_2HC;
    g_cfg.outType     = OUT_PWM;
    g_cfg.ctrlMode    = CTRL_PID;
    g_cfg.sensorSrc   = SRC_NTC;
    g_cfg.progMode    = PROG_OFF;
    g_cfg.beepEn      = 0;
    g_cfg.wdtFsEn     = 1;

    g_cfg.spC         = 35.0f;
    g_cfg.hystLo      = 1.0f;
    g_cfg.hystHi      = 1.0f;
    g_cfg.deadband    = 1.0f;
    g_cfg.boostDelta  = 5.0f;

    g_cfg.kp          = 12.0f;
    g_cfg.ki          = 0.40f;
    g_cfg.kd          = 4.0f;
    g_cfg.dAlpha      = 0.30f;
    g_cfg.tsMs        = 200U;
    g_cfg.slowWinS    = 4U;
    g_cfg.minPulseMs  = 200U;

    g_cfg.startDelayS = 0U;
    g_cfg.minOffS     = 0U;
    g_cfg.minOnS      = 0U;
    g_cfg.interlockS  = 2U;

    g_cfg.tMinC       = -40.0f;
    g_cfg.tMaxC       = 110.0f;
    g_cfg.runawayS    = 0U;
    g_cfg.runawayDc   = 1.5f;

    g_cfg.ntcBeta     = 3950.0f;
    g_cfg.ntcR0       = 10000.0f;
    g_cfg.ntcRser     = 10000.0f;
    g_cfg.ntcOffset   = 0.0f;

    g_cfg.soakSp      = 45.0f;
    g_cfg.soakSec     = 60U;
    g_cfg.soakBand    = 1.0f;

    g_cfg.schedDayH   = 7U;
    g_cfg.schedNightH = 22U;
    g_cfg.schedDaySp  = 35.0f;
    g_cfg.schedNightSp= 22.0f;

    g_cfg.ramp[0] = (RampStep){45.0f, 30.0f, 10U};
    g_cfg.ramp[1] = (RampStep){65.0f, 30.0f, 15U};
    g_cfg.ramp[2] = (RampStep){30.0f, 40.0f, 10U};
    g_cfg.ramp[3] = (RampStep){0.0f,  0.0f,  0U};

    g_cfg.plantAmb    = 24.0f;
    g_cfg.plantTau    = 18.0f;
    g_cfg.plantGainH  = 0.90f;
    g_cfg.plantGainC  = 0.45f;
}

/* Атомарная запись WDTCSR за 2 такта (sts) — иммунитет к -Os -flto */
void hal_wdt_start_2s(void) {
    uint8_t wdce = (uint8_t)(_BV(WDCE) | _BV(WDE));
    uint8_t val  = (uint8_t)(_BV(WDE) | _BV(WDP2) | _BV(WDP1) | _BV(WDP0));
    uint8_t s = SREG;
    cli();
    wdt_reset();
    MCUSR &= (uint8_t)~_BV(WDRF);
    __asm__ __volatile__ (
        "sts %[wdt], %[wdce]\n\t"
        "sts %[wdt], %[val]\n\t"
        :
        : [wdt]  "i" (_SFR_MEM_ADDR(WDTCSR)),
          [wdce] "r" (wdce),
          [val]  "r" (val)
        : "memory"
    );
    SREG = s;
}

void hal_wdt_stop(void) {
    uint8_t wdce = (uint8_t)(_BV(WDCE) | _BV(WDE));
    uint8_t zero = 0U;
    uint8_t s = SREG;
    cli();
    wdt_reset();
    MCUSR &= (uint8_t)~_BV(WDRF);
    __asm__ __volatile__ (
        "sts %[wdt], %[wdce]\n\t"
        "sts %[wdt], %[zero]\n\t"
        :
        : [wdt]  "i" (_SFR_MEM_ADDR(WDTCSR)),
          [wdce] "r" (wdce),
          [zero] "r" (zero)
        : "memory"
    );
    SREG = s;
}

void hal_init_early(void) {
    uint8_t rawMcusr = MCUSR;
    hal_wdt_stop();
    g_mcusrBoot = (rawMcusr != 0U) ? rawMcusr : (uint8_t)(g_urbootR2 & 0x0FU);

    /* Безопасное состояние силовых выходов до любых операций */
    DDRD  |= MASK_BEEP;
    PORTD &= (uint8_t)~MASK_BEEP;
    DDRD  &= (uint8_t)~MASK_BTN;
    PORTD &= (uint8_t)~MASK_BTN;

    DDRB  |= (MASK_STAT | MASK_OUT1 | MASK_OUT2 | MASK_LED_L);
    PORTB &= (uint8_t)~(MASK_STAT | MASK_OUT1 | MASK_OUT2 | MASK_LED_L);

    /* Парковка свободного порта PORTE (ATmega328PB) */
#ifdef DDRE
    DDRE &= (uint8_t)~0x0FU;
#if NANO_328PB_PORTE_BROKEN_OUT
    PORTE |= 0x0FU;
#else
    PORTE = (uint8_t)((PORTE & ~0x03U) | 0x0CU);
#endif
#endif

    /* Отключаем цифровой триггер на ADC1 (делитель NTC) и аналоговый компаратор */
    DIDR0 |= _BV(ADC1D);
    ACSR   = _BV(ACD);
    _delay_us(10);
    ACSR   = _BV(ACD) | _BV(ACI); /* ACSR = 0x80 */

    /* Даташит ATmega328PB (DS40001906):
     *   PRR0: PRTIM0(5) | PRUSART1(4) | PRSPI0(2) = 0x34 (Timer0, USART1 и SPI0 выключены!)
     *   PRR1: PRTWI1(5) | PRPTC(4)    | PRSPI1(2) = 0x34 (Timer3 и Timer4 ОСТАВЛЕНЫ ВКЛЮЧЁННЫМИ!) */
#ifdef PRR0
    uint8_t m0 = 0;
#ifdef PRSPI0
    m0 |= _BV(PRSPI0);
#elif defined(PRSPI)
    m0 |= _BV(PRSPI);
#endif
#ifdef PRUSART1
    m0 |= _BV(PRUSART1);
#endif
#ifdef PRTIM0
    m0 |= _BV(PRTIM0);
#endif
    PRR0 |= m0;
#endif

#ifdef PRR1
    uint8_t m1 = 0;
#ifdef PRSPI1
    m1 |= _BV(PRSPI1);
#endif
#ifdef PRTWI1
    m1 |= _BV(PRTWI1);
#endif
#ifdef PRPTC
    m1 |= _BV(PRPTC);
#endif
    PRR1 |= m1;
#endif
}

void hal_configure_timer3_ts(uint16_t tsMs) {
    if (tsMs < 100U) tsMs = 100U;
    if (tsMs > 2000U) tsMs = 2000U;
    uint32_t ticks = (15625UL * (uint32_t)tsMs + 500UL) / 1000UL;
    if (ticks == 0UL) ticks = 1UL;
    if (ticks > 65536UL) ticks = 65536UL;
    uint16_t ocr = (uint16_t)(ticks - 1UL);

    uint8_t s = SREG;
    cli();
#ifdef TCCR3A
    TCCR3A = 0;
    TCCR3B = 0;
    TCNT3  = 0;
    OCR3A  = ocr;
    TIFR3  = _BV(OCF3A);
    TIMSK3 = _BV(OCIE3A);
    TCCR3B = _BV(WGM32) | _BV(CS32) | _BV(CS30); /* CTC, /1024 */
#else
    (void)ocr;
#endif
    SREG = s;
}

void hal_init_timers_and_extint(uint16_t tsMs) {
    uint8_t s = SREG;
    cli();

    /* Timer1: 16-бит Fast PWM Mode 14 (ICR1=999, /64 -> 250.0 Гц, шаг 0.1%, TIMSK1=0) */
    TCCR1A = _BV(WGM11);
    TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS11) | _BV(CS10);
    ICR1   = PWM_TOP;
    OCR1A  = 0;
    OCR1B  = 0;
    TCNT1  = 0;
    TIMSK1 = 0;

    /* Timer2: ровно 1.000 мс системный тик */
    TCCR2A = _BV(WGM21);
    TCCR2B = _BV(CS22); /* /64 -> 250 кГц */
    OCR2A  = 249U;      /* 250 тиков = 1.000 мс */
    TCNT2  = 0;
    TIFR2  = _BV(OCF2A);
    TIMSK2 = _BV(OCIE2A);

    /* Timer4 (эксклюзив 328PB): 10.000 мс сетка SLOW_PWM */
#ifdef TCCR4A
    TCCR4A = 0;
    TCCR4B = 0;
    TCNT4  = 0;
    OCR4A  = 2499U; /* 16 МГц / 64 = 250 кГц -> 2500 тиков = 10.000 мс */
    TIFR4  = _BV(OCF4A);
    TIMSK4 = _BV(OCIE4A);
    TCCR4B = _BV(WGM42) | _BV(CS41) | _BV(CS40); /* CTC, /64 */
#endif

    /* INT0 по спаду на D2 (SW1) */
    EICRA = (uint8_t)((EICRA & ~(_BV(ISC01) | _BV(ISC00))) | _BV(ISC01));
    EIFR  = _BV(INTF0);
    EIMSK |= _BV(INT0);

    SREG = s;
    hal_configure_timer3_ts(tsMs);
}

uint32_t hal_millis(void) {
    uint8_t s = SREG;
    cli();
    uint32_t v = g_ms;
    SREG = s;
    return v;
}

uint16_t hal_slow_tick_10ms(void) {
    uint8_t s = SREG;
    cli();
    uint16_t v = g_slowTick10ms;
    SREG = s;
    return v;
}

bool hal_take_pid_tick(void) {
    uint8_t s = SREG;
    cli();
    bool v = g_pidTick;
    g_pidTick = false;
    SREG = s;
    return v;
}

bool hal_take_btn_event(void) {
    uint8_t s = SREG;
    cli();
    bool has = false;
    if (g_btnPending > 0U) {
        g_btnPending--;
        has = true;
    }
    SREG = s;
    return has;
}

void hal_apply_outputs(uint16_t d1, uint16_t d2) {
    if (d1 > 1000U) d1 = 1000U;
    if (d2 > 1000U) d2 = 1000U;
    if (g_cfg.topology == TOP_2HC && d1 > 0U && d2 > 0U) {
        d2 = 0U;
    }
    g_physOut1 = d1;
    g_physOut2 = d2;

    uint8_t s = SREG;
    cli();
    if (d1 == 0U) {
        TCCR1A &= (uint8_t)~(_BV(COM1A1) | _BV(COM1A0));
        PORTB  &= (uint8_t)~MASK_OUT1;
    } else if (d1 >= 1000U) {
        TCCR1A &= (uint8_t)~(_BV(COM1A1) | _BV(COM1A0));
        PORTB  |= MASK_OUT1;
    } else {
        OCR1A  = (uint16_t)(d1 - 1U);
        TCCR1A = (uint8_t)((TCCR1A & ~_BV(COM1A0)) | _BV(COM1A1));
    }

    if (d2 == 0U) {
        TCCR1A &= (uint8_t)~(_BV(COM1B1) | _BV(COM1B0));
        PORTB  &= (uint8_t)~MASK_OUT2;
    } else if (d2 >= 1000U) {
        TCCR1A &= (uint8_t)~(_BV(COM1B1) | _BV(COM1B0));
        PORTB  |= MASK_OUT2;
    } else {
        OCR1B  = (uint16_t)(d2 - 1U);
        TCCR1A = (uint8_t)((TCCR1A & ~_BV(COM1B0)) | _BV(COM1B1));
    }
    SREG = s;
}

void hal_set_status_led(bool on) {
    if (on) PORTB |= MASK_STAT;
    else    PORTB &= (uint8_t)~MASK_STAT;
}

void hal_beep_ms(uint16_t ms) {
    if (!g_cfg.beepEn) return;
    PORTD |= MASK_BEEP;
    for (uint16_t i = 0; i < ms; ++i) {
        _delay_ms(1);
        wdt_reset();
    }
    PORTD &= (uint8_t)~MASK_BEEP;
}

bool hal_eeprom_save(void) {
    g_cfg.magic = EEPROM_MAGIC;
    g_cfg.ver   = EEPROM_VER;
    g_cfg.crc   = crc8_calc((const uint8_t *)&g_cfg, (uint16_t)offsetof(ConfigData, crc));
    const uint8_t *p = (const uint8_t *)&g_cfg;
    for (uint16_t i = 0; i < (uint16_t)sizeof(ConfigData); ++i) {
        eeprom_update_byte((uint8_t *)(uintptr_t)i, p[i]);
        wdt_reset();
    }
    return true;
}

bool hal_eeprom_load(void) {
    ConfigData tmp;
    uint8_t *p = (uint8_t *)&tmp;
    for (uint16_t i = 0; i < (uint16_t)sizeof(ConfigData); ++i) {
        p[i] = eeprom_read_byte((const uint8_t *)(uintptr_t)i);
    }
    if (tmp.magic != EEPROM_MAGIC || tmp.ver != EEPROM_VER) return false;
    uint8_t crc = crc8_calc((const uint8_t *)&tmp, (uint16_t)offsetof(ConfigData, crc));
    if (crc != tmp.crc) return false;
    g_cfg = tmp;
    return true;
}

void hal_report_regs(void) {
    uint8_t s = SREG;
    cli();
    uint8_t  t1a = TCCR1A, t1b = TCCR1B, tim1 = TIMSK1;
    uint16_t icr1 = ICR1, o1a = OCR1A, o1b = OCR1B;
    uint8_t  t2a = TCCR2A, t2b = TCCR2B, ocr2 = OCR2A, tim2 = TIMSK2;
#ifdef TCCR3B
    uint8_t  t3b = TCCR3B, tim3 = TIMSK3; uint16_t o3a = OCR3A;
#else
    uint8_t  t3b = 0, tim3 = 0; uint16_t o3a = 0;
#endif
#ifdef TCCR4B
    uint8_t  t4b = TCCR4B, tim4 = TIMSK4; uint16_t o4a = OCR4A;
#else
    uint8_t  t4b = 0, tim4 = 0; uint16_t o4a = 0;
#endif
#ifdef PRR0
    uint8_t prr0 = PRR0;
#else
    uint8_t prr0 = 0;
#endif
#ifdef PRR1
    uint8_t prr1 = PRR1;
#else
    uint8_t prr1 = 0xFF;
#endif
    uint8_t didr0 = DIDR0, acsr = ACSR, wdtcsr = WDTCSR;
    SREG = s;

    uart0_puts_P(PSTR("REGS MCUSR=")); uart0_print_hex2(g_mcusrBoot);
    uart0_puts_P(PSTR(" PRR0="));      uart0_print_hex2(prr0);
    uart0_puts_P(PSTR(" PRR1="));      uart0_print_hex2(prr1);
    uart0_puts_P(PSTR(" DIDR0="));     uart0_print_hex2(didr0);
    uart0_puts_P(PSTR(" ACSR="));      uart0_print_hex2(acsr);
    uart0_puts_P(PSTR(" WDT="));       uart0_print_hex2(wdtcsr);
    uart0_puts_P(PSTR(" | T1:"));      uart0_print_hex2(t1a); uart0_putc('/'); uart0_print_hex2(t1b);
    uart0_puts_P(PSTR(" ICR="));       uart0_print_u32(icr1);
    uart0_puts_P(PSTR(" A="));         uart0_print_u32(o1a);
    uart0_puts_P(PSTR(" B="));         uart0_print_u32(o1b);
    uart0_puts_P(PSTR(" M="));         uart0_print_hex2(tim1);
    uart0_puts_P(PSTR(" | T2:"));      uart0_print_hex2(t2a); uart0_putc('/'); uart0_print_hex2(t2b);
    uart0_puts_P(PSTR(" O="));         uart0_print_u32(ocr2);
    uart0_puts_P(PSTR(" M="));         uart0_print_hex2(tim2);
    uart0_puts_P(PSTR(" | T3:"));      uart0_print_hex2(t3b); uart0_putc('/'); uart0_print_hex4(o3a); uart0_putc('/'); uart0_print_hex2(tim3);
    uart0_puts_P(PSTR(" | T4:"));      uart0_print_hex2(t4b); uart0_putc('/'); uart0_print_hex4(o4a); uart0_putc('/'); uart0_print_hex2(tim4);
    uart0_puts_P(PSTR("\r\n"));
}

/* ===================== Обработчики прерываний ===================== */
ISR(TIMER2_COMPA_vect) {
    g_ms++;
    if (!g_btnArmed) {
        if (PIND & MASK_BTN) {
            if (g_relStable < DEBOUNCE_RELEASE_MS) g_relStable++;
            if (g_relStable >= DEBOUNCE_RELEASE_MS) {
                g_btnArmed  = true;
                g_relStable = 0U;
            }
        } else {
            g_relStable = 0U;
        }
    }
}

#ifdef TIMER3_COMPA_vect
ISR(TIMER3_COMPA_vect) {
    g_pidTick = true;
}
#endif

#ifdef TIMER4_COMPA_vect
ISR(TIMER4_COMPA_vect) {
    uint16_t winTicks = (uint16_t)(g_cfg.slowWinS * 100U);
    if (winTicks < 100U) winTicks = 100U;
    uint16_t nxt = (uint16_t)(g_slowTick10ms + 1U);
    if (nxt >= winTicks) nxt = 0U;
    g_slowTick10ms = nxt;
}
#endif

ISR(INT0_vect) {
    if (!g_btnArmed) return;
    if ((uint32_t)(g_ms - g_lastPressMs) < DEBOUNCE_PRESS_MS) return;
    g_btnArmed    = false;
    g_relStable   = 0U;
    g_lastPressMs = g_ms;
    if (g_btnPending < 8U) g_btnPending++;
}
