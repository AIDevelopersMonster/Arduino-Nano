#include "adc_sensors.h"
#include <avr/wdt.h>
#include <util/delay.h>
#include <math.h>

uint16_t g_adcRaw   = 512U;
uint16_t g_vccMv    = 5000U;
uint16_t g_adc8Raw  = 292U;
float    g_mcuTempC = 25.0f;

static float g_adcEma  = 512.0f;
static bool  g_emaInit = false;

void adc_reset_ema(void) {
    g_emaInit = false;
}

static uint16_t read_adc_oversampled16(uint8_t admuxVal, bool settle2ms) {
    ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0); /* /128 -> 125 кГц */
    ADMUX  = admuxVal;
    if (settle2ms) _delay_ms(2);

    /* Первое преобразование после смены канала/опоры отбрасываем */
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {}

    uint32_t acc = 0UL;
    for (uint8_t i = 0; i < 16U; ++i) {
        ADCSRA |= _BV(ADSC);
        while (ADCSRA & _BV(ADSC)) {}
        acc += ADC;
    }
    return (uint16_t)(acc >> 4);
}

void adc_read_internal_diag(void) {
    /* 1. VCC через 1.1 В Bandgap (канал 14 = 0x0E относительно AVCC) */
    uint16_t bg = read_adc_oversampled16((uint8_t)(_BV(REFS0) | 0x0EU), true);
    if (bg > 20U) {
        g_vccMv = (uint16_t)((1100UL * 1023UL + (uint32_t)(bg / 2U)) / (uint32_t)bg);
    }

    /* 2. Температура кристалла (ADC8, опора 1.1 В):
     *    30 мс на полный разряд конденсатора 100 нФ на выводе AREF платы Nano */
    ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    ADMUX  = (uint8_t)(_BV(REFS1) | _BV(REFS0) | 0x08U);
    for (uint8_t i = 0; i < 30U; ++i) {
        _delay_ms(1);
        wdt_reset();
    }
    for (uint8_t i = 0; i < 4U; ++i) {
        ADCSRA |= _BV(ADSC);
        while (ADCSRA & _BV(ADSC)) {}
    }
    uint16_t t8 = read_adc_oversampled16((uint8_t)(_BV(REFS1) | _BV(REFS0) | 0x08U), false);
    g_adc8Raw   = t8;
    /* Даташит ATmega328PB (DS40001906, Table 28-2): 242 мВ@-40C, 314 мВ@+25C, 380 мВ@+85C */
    g_mcuTempC  = ((float)t8 - 266.0f) / 1.035f;

    /* Возвращаем опору AVCC на ADC1 и заряжаем конденсатор AREF обратно */
    ADMUX = (uint8_t)(_BV(REFS0) | 0x01U);
    _delay_ms(5);
    (void)read_adc_oversampled16((uint8_t)(_BV(REFS0) | 0x01U), false);
}

bool adc_read_ntc_temp(uint8_t simFault, float *outTempC, FaultCode *outFault) {
    *outFault = FLT_NONE;
    uint16_t raw = read_adc_oversampled16((uint8_t)(_BV(REFS0) | 0x01U), false);
    g_adcRaw = raw;

    if (simFault == 1U) { *outFault = FLT_OPEN;  return false; }
    if (simFault == 2U) { *outFault = FLT_SHORT; return false; }
    if (raw <= 6U)      { *outFault = FLT_OPEN;  return false; }
    if (raw >= 1017U)   { *outFault = FLT_SHORT; return false; }

    if (!g_emaInit) {
        g_adcEma  = (float)raw;
        g_emaInit = true;
    } else {
        g_adcEma = 0.25f * (float)raw + 0.75f * g_adcEma;
    }

    float rNtc = g_cfg.ntcRser * ((1023.0f / g_adcEma) - 1.0f);
    if (rNtc < 1.0f) { *outFault = FLT_SHORT; return false; }

    float invT = (1.0f / 298.15f) + (logf(rNtc / g_cfg.ntcR0) / g_cfg.ntcBeta);
    *outTempC  = (1.0f / invT) - 273.15f + g_cfg.ntcOffset;
    return true;
}
