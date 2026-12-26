/*
 * Автор: А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196
 * Проект: NANO-P03-AS-G v0.1 (протокол THERM/1) — Bare-Metal C для Atmel Studio 7 / Microchip Studio 7
 * Целевой МК: Microchip ATmega328PB (16 МГц внешний кварц, без Arduino Core!)
 *
 * Карта перемычек Dupont ZYA0031 (идентична Arduino-версии NANO-P03):
 *   JP21-1 (RN1 10K/NTC)            -> A1  (PC1 / ADC1)
 *   JP12-3 (LED4 красный — Нагрев)  -> D9  (PB1 / OC1A)
 *   JP12-1 (LED2 зелёный — Охлажд.) -> D10 (PB2 / OC1B)
 *   JP12-2 (LED3 жёлтый — Активен)  -> D8  (PB0)
 *   JP1-1  (SW1, акт. LOW, R3=10K)  -> D2  (PD2 / INT0)
 *   JP23-3 / JP23-2 (DS1307Z I2C)   -> A4 / A5 (PC4 / PC5, TWI0, опционально)
 *   JP7-1  (LS1 зуммер, Q1 SS8050)  -> D3  (PD3, опционально, BEEP 0|1)
 */
#ifndef NANO_P03_CONFIG_H
#define NANO_P03_CONFIG_H

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <stdint.h>
#include <stdbool.h>
#include <avr/io.h>

#define FW_NAME                     "NANO-P03-AS-G"
#define FW_VERSION                  "0.1"
#define NANO_328PB_PORTE_BROKEN_OUT 1

/* Маски выводов портов */
#define MASK_BTN    _BV(PD2)  /* D2  (SW1, активный LOW) */
#define MASK_BEEP   _BV(PD3)  /* D3  (JP7-1, опциональный зуммер) */
#define MASK_STAT   _BV(PB0)  /* D8  (LED3 жёлтый: активный элемент / статус) */
#define MASK_OUT1   _BV(PB1)  /* D9  (OC1A, LED4 красный: нагрев / OUT1) */
#define MASK_OUT2   _BV(PB2)  /* D10 (OC1B, LED2 зелёный: охлаждение / OUT2) */
#define MASK_LED_L  _BV(PB5)  /* D13 (бортовой LED L платы Nano) */

#define DS1307_ADDR          0x68U
#define PWM_TOP              999U   /* Fast PWM Mode 14, /64 -> 250.0 Гц, шаг 0.1% */
#define DEBOUNCE_PRESS_MS    40UL
#define DEBOUNCE_RELEASE_MS  50U
#define EEPROM_MAGIC         0x5033U
#define EEPROM_VER           1U

typedef enum {
    TOP_1H = 0,  /* 1 выход: только нагрев (OUT1) */
    TOP_1C,      /* 1 выход: только охлаждение (OUT2) */
    TOP_2HC,     /* 2 выхода: нагрев + охлаждение с DEADBAND и INTERLOCK */
    TOP_2ST      /* 2 выхода: 2-ступенчатый нагрев (OUT1 + форсаж OUT2) */
} Topology;

typedef enum {
    OUT_PWM = 0, /* 16-бит аппаратный ШИМ Timer1 (250 Гц) */
    OUT_SLOW,    /* Временно-пропорциональный ШИМ на Timer4 (окно 1..30 с) */
    OUT_RELAY    /* Дискретное реле ON/OFF */
} OutType;

typedef enum {
    CTRL_ONOFF = 0,
    CTRL_PID,
    CTRL_MANUAL,
    CTRL_AUTOTUNE
} CtrlMode;

typedef enum {
    SRC_NTC = 0,
    SRC_PLANT,
    SRC_SIM
} SensorSrc;

typedef enum {
    PROG_OFF = 0,
    PROG_SOAK,
    PROG_RAMP,
    PROG_SCHED
} ProgMode;

typedef enum {
    FLT_NONE = 0,
    FLT_OPEN,
    FLT_SHORT,
    FLT_OVERTEMP,
    FLT_UNDERTEMP,
    FLT_RUNAWAY
} FaultCode;

typedef enum {
    RTC_ABSENT = 0,
    RTC_HALTED,
    RTC_OK
} RtcStatus;

typedef struct {
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
} RtcTime;

typedef struct {
    float    targetC;
    float    rateCMin;
    uint16_t holdSec;
} RampStep;

typedef struct {
    uint16_t magic;
    uint8_t  ver;
    uint8_t  topology;
    uint8_t  outType;
    uint8_t  ctrlMode;
    uint8_t  sensorSrc;
    uint8_t  progMode;
    uint8_t  beepEn;
    uint8_t  wdtFsEn;

    float    spC;
    float    hystLo;
    float    hystHi;
    float    deadband;
    float    boostDelta;

    float    kp;
    float    ki;
    float    kd;
    float    dAlpha;
    uint16_t tsMs;
    uint16_t slowWinS;
    uint16_t minPulseMs;

    uint16_t startDelayS;
    uint16_t minOffS;
    uint16_t minOnS;
    uint16_t interlockS;

    float    tMinC;
    float    tMaxC;
    uint16_t runawayS;
    float    runawayDc;

    float    ntcBeta;
    float    ntcR0;
    float    ntcRser;
    float    ntcOffset;

    float    soakSp;
    uint16_t soakSec;
    float    soakBand;

    uint8_t  schedDayH;
    uint8_t  schedNightH;
    float    schedDaySp;
    float    schedNightSp;

    RampStep ramp[4];

    float    plantAmb;
    float    plantTau;
    float    plantGainH;
    float    plantGainC;

    uint8_t  crc;
} ConfigData;

typedef struct {
    bool     physOn;
    uint32_t lastChangeMs;
    bool     blocked;
} ChannelGuard;

extern ConfigData g_cfg;

void config_load_defaults(void);
uint8_t crc8_calc(const uint8_t *data, uint16_t len);

#endif /* NANO_P03_CONFIG_H */
