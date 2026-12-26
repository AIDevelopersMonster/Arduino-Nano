#include "twi0_rtc.h"
#include <avr/wdt.h>

/* Совместимость имён регистров TWI0 (ATmega328PB) и TWI (328P) */
#ifndef TWCR0
#define TWBR0 TWBR
#define TWSR0 TWSR
#define TWDR0 TWDR
#define TWCR0 TWCR
#endif

RtcStatus g_rtcStatus = RTC_ABSENT;
RtcTime   g_rtcTime   = {2026U, 1U, 1U, 12U, 0U, 0U};

static inline uint8_t bcd2dec(uint8_t b) { return (uint8_t)((b >> 4) * 10U + (b & 0x0FU)); }
static inline uint8_t dec2bcd(uint8_t d) { return (uint8_t)(((d / 10U) << 4) | (d % 10U)); }

void twi0_init_100khz(void) {
    /* 16 МГц / (16 + 2 * 72 * 1) = 100.0 кГц; внешние подтяжки 4.7 кОм на ZYA0031 */
    TWSR0 = 0x00U;
    TWBR0 = 72U;
    TWCR0 = _BV(TWEN);
}

static bool twi0_wait_int(void) {
    uint16_t guard = 25000U;
    while (!(TWCR0 & _BV(TWINT))) {
        if (--guard == 0U) {
            /* Сброс зависшего TWI0 без зависания МК */
            TWCR0 = 0;
            TWCR0 = _BV(TWEN);
            return false;
        }
    }
    return true;
}

static bool twi0_start(uint8_t addr_rw) {
    TWCR0 = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
    if (!twi0_wait_int()) return false;
    uint8_t st = (uint8_t)(TWSR0 & 0xF8U);
    if (st != 0x08U && st != 0x10U) return false;

    TWDR0 = addr_rw;
    TWCR0 = _BV(TWINT) | _BV(TWEN);
    if (!twi0_wait_int()) return false;
    st = (uint8_t)(TWSR0 & 0xF8U);
    return (st == 0x18U || st == 0x40U);
}

static bool twi0_write_byte(uint8_t b) {
    TWDR0 = b;
    TWCR0 = _BV(TWINT) | _BV(TWEN);
    if (!twi0_wait_int()) return false;
    return ((uint8_t)(TWSR0 & 0xF8U) == 0x28U);
}

static bool twi0_read_byte(uint8_t *out, bool ack) {
    TWCR0 = ack ? (_BV(TWINT) | _BV(TWEN) | _BV(TWEA))
                : (_BV(TWINT) | _BV(TWEN));
    if (!twi0_wait_int()) return false;
    *out = TWDR0;
    return true;
}

static void twi0_stop(void) {
    TWCR0 = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN);
    uint16_t guard = 5000U;
    while ((TWCR0 & _BV(TWSTO)) && (--guard > 0U)) {
    }
}

void rtc_read(void) {
    uint8_t raw[7];
    if (!twi0_start((uint8_t)(DS1307_ADDR << 1)) || !twi0_write_byte(0x00U)) {
        twi0_stop();
        g_rtcStatus = RTC_ABSENT;
        return;
    }
    if (!twi0_start((uint8_t)((DS1307_ADDR << 1) | 1U))) {
        twi0_stop();
        g_rtcStatus = RTC_ABSENT;
        return;
    }
    for (uint8_t i = 0; i < 7U; ++i) {
        if (!twi0_read_byte(&raw[i], i < 6U)) {
            twi0_stop();
            g_rtcStatus = RTC_ABSENT;
            return;
        }
    }
    twi0_stop();

    g_rtcStatus      = (raw[0] & 0x80U) ? RTC_HALTED : RTC_OK;
    g_rtcTime.second = bcd2dec(raw[0] & 0x7FU);
    g_rtcTime.minute = bcd2dec(raw[1] & 0x7FU);
    if (raw[2] & 0x40U) {
        uint8_t h = bcd2dec(raw[2] & 0x1FU);
        bool pm = (raw[2] & 0x20U) != 0U;
        if (pm && h < 12U) h = (uint8_t)(h + 12U);
        if (!pm && h == 12U) h = 0U;
        g_rtcTime.hour = h;
    } else {
        g_rtcTime.hour = bcd2dec(raw[2] & 0x3FU);
    }
    g_rtcTime.day   = bcd2dec(raw[4] & 0x3FU);
    g_rtcTime.month = bcd2dec(raw[5] & 0x1FU);
    g_rtcTime.year  = (uint16_t)(2000U + bcd2dec(raw[6]));
}

bool rtc_write(uint16_t yr, uint8_t mo, uint8_t dy, uint8_t hh, uint8_t mm, uint8_t ss) {
    bool ok = twi0_start((uint8_t)(DS1307_ADDR << 1))
           && twi0_write_byte(0x00U)
           && twi0_write_byte((uint8_t)(dec2bcd(ss) & 0x7FU))
           && twi0_write_byte(dec2bcd(mm))
           && twi0_write_byte((uint8_t)(dec2bcd(hh) & 0x3FU))
           && twi0_write_byte(1U)
           && twi0_write_byte(dec2bcd(dy))
           && twi0_write_byte(dec2bcd(mo))
           && twi0_write_byte(dec2bcd((uint8_t)(yr % 100U)));
    twi0_stop();
    if (!ok) {
        g_rtcStatus = RTC_ABSENT;
        return false;
    }
    rtc_read();
    return (g_rtcStatus == RTC_OK);
}
