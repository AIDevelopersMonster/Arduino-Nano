/*
 * Автор: А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196
 * Работа: NANO-P03-AS (THERM/1, bare-metal v0.2; основа NANO-P03 v0.4) — Универсальный термостат и PID-регулятор
 * Платформа: ZYA0031 IoT Training Kit + Nano ATmega328PB (AVR-GCC, 16 MHz)
 *
 * Задействованные подсистемы ATmega328PB (впервые все 4 пользовательских таймера!):
 *   1. Timer1 (16-бит Fast PWM Mode 14, ICR1=999, /64 -> 250.0 Гц, шаг 0.1%):
 *        - OC1A (D9 / PB1)  -> OUT1 (Нагрев, красный LED4 на JP12-3)
 *        - OC1B (D10 / PB2) -> OUT2 (Охлаждение / Ступень 2, зелёный LED2 на JP12-1)
 *   2. Timer2 (8-бит CTC, /64, OCR2A=249 -> ровно 1.000 мс):
 *        - Системные часы g_ms, задержки защиты, антидребезг SW1, мигание статуса D8.
 *   3. Timer3 (16-бит CTC, ЭКСКЛЮЗИВ ATmega328PB, /1024 -> шаг 64 мкс):
 *        - Аппаратный период планирования контура регулирования Ts (100..2000 мс).
 *   4. Timer4 (16-бит CTC, ЭКСКЛЮЗИВ ATmega328PB, /64, OCR4A=2499 -> ровно 10.000 мс):
 *        - Аппаратная сетка временно-пропорционального ШИМ (SLOW_PWM, окно 1..30 с).
 *   5. ADC (16x оверсэмплинг + EMA):
 *        - ADC1 (A1 <- JP21-1, термистор RN1 10K/NTC, DIDR0|=ADC1D, формула Beta),
 *        - Bandgap 1.1 В (самоизмерение VCC в мВ),
 *        - ADC8 (встроенный датчик температуры кристалла ATmega328PB).
 *   6. EEPROM (сохранение/загрузка конфигурации с CRC8), WDT Fail-Safe (2 с, sts за 2 такта),
 *      ранний захват Urboot r2 и MCUSR (reset.S), I2C/TWI0 часы DS1307Z (расписание).
 *
 * Индикация на светофоре ZYA0031 (JP12):
 *   - Красный (JP12-3 -> D9 / OC1A)  : OUT1 (Нагрев — яркость в PWM / импульс в SLOW и RELAY)
 *   - Зелёный (JP12-1 -> D10 / OC1B) : OUT2 (Охлаждение в 1C/2HC или Ступень 2 в 2ST)
 *   - Жёлтый  (JP12-2 -> D8 / PB0)   : Включение активного элемента (горит ровно, если OUT1
 *                                      или OUT2 физически подаёт мощность; медл. мигает 500 мс
 *                                      при защитной задержке/AUTOTUNE; быстро 150 мс при FAULT)
 *
 * Карта перемычек Dupont ZYA0031:
 *   JP21-1 (RN1 10K/NTC)            -> A1  (PC1 / ADC1)
 *   JP12-3 (LED4 красный — Нагрев)  -> D9  (PB1 / OC1A)
 *   JP12-1 (LED2 зелёный — Охлажд.) -> D10 (PB2 / OC1B)
 *   JP12-2 (LED3 жёлтый — Активен)  -> D8  (PB0)
 *   JP1-1  (SW1, акт. LOW, R3=10K)  -> D2  (PD2 / INT0)
 *   JP23-3 / JP23-2 (DS1307Z I2C)   -> A4 / A5 (опционально, расписание SCHEDULE)
 *   JP7-1  (LS1 зуммер, Q1 SS8050)  -> D3  (PD3, опционально, BEEP 0|1)
 */

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include "platform.hpp"
#include "uart0.hpp"
#include "twi0.hpp"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define NANO_328PB_PORTE_BROKEN_OUT 1

// ===================== Выводы и константы =====================
static constexpr uint8_t  MASK_BTN   = _BV(PD2); // D2 (SW1, акт. LOW)
static constexpr uint8_t  MASK_BEEP  = _BV(PD3); // D3 (JP7-1, опц. зуммер)
static constexpr uint8_t  MASK_STAT  = _BV(PB0); // D8 (LED3 жёлтый: активный элемент / статус)
static constexpr uint8_t  MASK_OUT1  = _BV(PB1); // D9 (OC1A, LED4 красный: нагрев / OUT1)
static constexpr uint8_t  MASK_OUT2  = _BV(PB2); // D10 (OC1B, LED2 зелёный: охлаждение / OUT2)
static constexpr uint8_t  MASK_LED_L = _BV(PB5); // D13 (бортовой LED L)

static constexpr uint8_t  DS1307_ADDR          = 0x68;
static constexpr uint16_t PWM_TOP              = 999; // 250.0 Гц при /64 (1000 шагов = 0.1%)
static constexpr uint32_t DEBOUNCE_PRESS_MS    = 40;
static constexpr uint16_t DEBOUNCE_RELEASE_MS  = 50;
static constexpr uint16_t EEPROM_MAGIC         = 0x5033;
static constexpr uint8_t  EEPROM_VER           = 1;

// ===================== Типы и перечисления =====================
enum Topology : uint8_t {
  TOP_1H = 0, // 1 выход: только нагрев (OUT1)
  TOP_1C,     // 1 выход: только охлаждение (OUT2)
  TOP_2HC,    // 2 выхода: нагрев (OUT1) + охлаждение (OUT2) с DEADBAND и INTERLOCK
  TOP_2ST     // 2 выхода: 2-ступенчатый нагрев (OUT1 основная + OUT2 форсаж)
};

enum OutType : uint8_t {
  OUT_PWM = 0, // 16-бит аппаратный ШИМ Timer1 (250 Гц)
  OUT_SLOW,    // Временно-пропорциональный ШИМ на Timer4 (окно 1..30 с)
  OUT_RELAY    // Дискретное реле ON/OFF с защитами MIN_ON / MIN_OFF
};

enum CtrlMode : uint8_t {
  CTRL_ONOFF = 0, // Термостат с гистерезисом
  CTRL_PID,       // Промышленный PID (Derivative-on-Measurement + Anti-Windup)
  CTRL_MANUAL,    // Ручное задание мощности OUT1 / OUT2
  CTRL_AUTOTUNE   // Релейная автонастройка (Острём–Хегглунд)
};

enum SensorSrc : uint8_t {
  SRC_NTC = 0, // Реальный термистор RN1 (ADC1 / A1)
  SRC_PLANT,   // Встроенная 2-порядковая тепловая модель объекта
  SRC_SIM      // Ручная подстановка температуры SIM TEMP
};

enum ProgMode : uint8_t {
  PROG_OFF = 0, // Постоянное поддержание уставки SP
  PROG_SOAK,    // Таймер выдержки (Guaranteed Soak)
  PROG_RAMP,    // 4-шаговый термопрофиль RAMP / SOAK
  PROG_SCHED    // Суточное расписание по часам DS1307Z
};

enum FaultCode : uint8_t {
  FLT_NONE = 0,
  FLT_OPEN,     // Обрыв термистора (ADC <= 6)
  FLT_SHORT,    // КЗ термистора (ADC >= 1017)
  FLT_OVERTEMP, // Перегрев выше T_MAX
  FLT_UNDERTEMP,// Переохлаждение ниже T_MIN
  FLT_RUNAWAY   // Thermal Runaway (выход >= 90%, температура не растёт)
};

enum RtcStatus : uint8_t {
  RTC_ABSENT = 0,
  RTC_HALTED,
  RTC_OK
};

struct RtcTime {
  uint16_t year;
  uint8_t  month, day, hour, minute, second;
};

#pragma pack(push,1) // AVR EEPROM byte layout, also for host tests
struct RampStep {
  float    targetC;
  float    rateCMin; // °C/мин (0 = мгновенный шаг)
  uint16_t holdSec;  // выдержка на полке, с (0 и rate=0 и target=0 -> конец профиля)
};

struct ConfigData {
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
};

#pragma pack(pop)
static_assert(sizeof(ConfigData)==167 && offsetof(ConfigData,crc)==166, "EEPROM format v1");

struct ChannelGuard {
  bool     physOn;
  uint32_t lastChangeMs;
  bool     blocked; // 1 = запрос на включение удерживается MIN_OFF / START / INTERLOCK
};

// ===================== Глобальное состояние =====================
static ConfigData g_cfg;
static uint8_t    g_mcusrBoot = 0;

static volatile uint32_t g_ms = 0;
static volatile uint8_t  g_relStable = 0;
static volatile bool     g_btnArmed = true;
static volatile uint32_t g_lastPressMs = 0;
static volatile uint8_t  g_btnPending = 0;
static volatile uint8_t  g_pidPending = 0;
static volatile uint16_t g_slowWindowTicks = 400;
static volatile uint16_t g_slowTick10ms = 0; // 0 .. slowWinS*100 - 1

static bool      g_runEn = false;
static uint32_t  g_runStartMs = 0;
static FaultCode g_fault = FLT_NONE;
static uint8_t   g_simFault = 0; // 0=NONE, 1=OPEN, 2=SHORT

// Измерения и датчики
static uint16_t  g_adcRaw = 512;
static float     g_adcEma = 512.0f;
static bool      g_emaInit = false;
static float     g_tempC = 24.0f;
static float     g_simTempC = 24.0f;
static float     g_activeSp = 35.0f;

// Тепловая модель 2-го порядка (нагреватель + датчик)
static float     g_plantT1 = 24.0f;
static float     g_plantT2 = 24.0f;

// Диагностика ATmega328PB
static uint16_t  g_vccMv = 5000;
static uint16_t  g_adc8Raw = 292;
static float     g_mcuTempC = 25.0f;

// Часы DS1307Z
static RtcStatus g_rtcStatus = RTC_ABSENT;
static RtcTime   g_rtcTime = {2026, 1, 1, 12, 0, 0};
static uint32_t  g_lastRtcPollMs = 0;

// PID внутреннее состояние
static float     g_pidP = 0.0f;
static float     g_pidI = 0.0f;
static float     g_pidD = 0.0f;
static float     g_pidPrevT = 24.0f;
static bool      g_pidInit = false;

// Выходы: командная мощность 0..100% и физическое состояние (0..1000 в PWM, 0/1000 в RELAY/SLOW)
static float     g_cmdOut1 = 0.0f;
static float     g_cmdOut2 = 0.0f;
static float     g_manOut1 = 0.0f;
static float     g_manOut2 = 0.0f;
static uint16_t  g_physOut1 = 0; // 0..1000
static uint16_t  g_physOut2 = 0; // 0..1000
static ChannelGuard g_ch1 = {false, 0, false};
static ChannelGuard g_ch2 = {false, 0, false};
static uint8_t   g_lastActiveCh = 0; // 0=none, 1=OUT1, 2=OUT2, 3=both (2ST)
static uint32_t  g_lastAnyOffMs = 0;
static bool      g_onoffState1 = false;
static bool      g_onoffState2 = false;

// Thermal Runaway
static bool      g_runawayArm = false;
static uint32_t  g_runawayStartMs = 0;
static float     g_runawayStartT = 0.0f;

// Программы времени (SOAK / RAMP)
static bool      g_soakInBand = false;
static uint32_t  g_soakRemainMs = 0;
static uint32_t  g_soakLastMs = 0;
static uint8_t   g_rampIdx = 0;
static bool      g_rampHolding = false;
static uint32_t  g_rampHoldRemMs = 0;
static bool      g_rampDone = false;

// Релейный автотюнер (Острём–Хегглунд)
static bool      g_atActive = false;
static float     g_atAmpPct = 80.0f;
static float     g_atHystC = 0.5f;
static bool      g_atHigh = true;
static uint8_t   g_atCycles = 0;
static float     g_atCurMax = -200.0f;
static float     g_atCurMin = 500.0f;
static float     g_atSumAmp = 0.0f;
static uint32_t  g_atLastSwitchMs = 0;
static uint32_t  g_atSumPeriodMs = 0;
static uint8_t   g_atPeriodCnt = 0;
static bool      g_atHasResult = false;
static float     g_atKu = 0.0f;
static float     g_atTu = 0.0f;
static float     g_atZnKp = 0.0f, g_atZnKi = 0.0f, g_atZnKd = 0.0f;
static float     g_atTlKp = 0.0f, g_atTlKi = 0.0f, g_atTlKd = 0.0f;

// Телеметрия и поток
static uint16_t  g_streamMs = 0;
static uint16_t  g_dvStreamMs = 0; // volatile session setting, not EEPROM
static uint32_t  g_lastStreamMs = 0;
static uint32_t  g_loopSteps = 0;
static uint32_t  g_btnCount = 0;

// Буфер приёма UART0
static char      g_rxBuf[80];
static uint8_t   g_rxLen = 0;
static bool      g_rxOverflow = false;

// ===================== Вспомогательные функции =====================
static uint8_t calcCrc8(const uint8_t *data, size_t len) {
  uint8_t crc = 0x00;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; ++b) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

static inline uint32_t readMsAtomic() {
  uint8_t s = SREG; cli();
  uint32_t v = g_ms;
  SREG = s;
  return v;
}

static inline uint16_t readSlowTickAtomic() {
  uint8_t s = SREG; cli();
  uint16_t v = g_slowTick10ms;
  SREG = s;
  return v;
}

static inline float clampf(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static void printHex2(uint8_t v) {
  uart0.print(TXT("0x"));
  if (v < 0x10) uart0.write('0');
  uart0.print(v, HEX);
}

static void printHex4(uint16_t v) {
  uart0.print(TXT("0x"));
  if (v < 0x1000) uart0.write('0');
  if (v < 0x0100) uart0.write('0');
  if (v < 0x0010) uart0.write('0');
  uart0.print(v, HEX);
}

static void print2d(uint8_t v) {
  if (v < 10) uart0.write('0');
  uart0.print(v);
}

static void chirpOptional(uint16_t ms = 60) {
  if (!g_cfg.beepEn) return;
  PORTD |= MASK_BEEP;
  for (uint16_t i = 0; i < ms; ++i) {
    _delay_ms(1);
    wdt_reset();
  }
  PORTD &= (uint8_t)~MASK_BEEP;
}

static const FlashText *topName(uint8_t t) {
  switch (t) {
    case TOP_1H:  return TXT("1H");
    case TOP_1C:  return TXT("1C");
    case TOP_2HC: return TXT("2HC");
    case TOP_2ST: return TXT("2ST");
  }
  return TXT("?");
}

static const FlashText *outName(uint8_t o) {
  switch (o) {
    case OUT_PWM:   return TXT("PWM");
    case OUT_SLOW:  return TXT("SLOW");
    case OUT_RELAY: return TXT("RELAY");
  }
  return TXT("?");
}

static const FlashText *ctrlName(uint8_t c) {
  switch (c) {
    case CTRL_ONOFF:    return TXT("ONOFF");
    case CTRL_PID:      return TXT("PID");
    case CTRL_MANUAL:   return TXT("MANUAL");
    case CTRL_AUTOTUNE: return TXT("AUTOTUNE");
  }
  return TXT("?");
}

static const FlashText *srcName(uint8_t s) {
  switch (s) {
    case SRC_NTC:   return TXT("NTC");
    case SRC_PLANT: return TXT("PLANT");
    case SRC_SIM:   return TXT("SIM");
  }
  return TXT("?");
}

static const FlashText *progName(uint8_t p) {
  switch (p) {
    case PROG_OFF:   return TXT("OFF");
    case PROG_SOAK:  return TXT("SOAK");
    case PROG_RAMP:  return TXT("RAMP");
    case PROG_SCHED: return TXT("SCHED");
  }
  return TXT("?");
}

static const FlashText *faultName(FaultCode f) {
  switch (f) {
    case FLT_NONE:      return TXT("NONE");
    case FLT_OPEN:      return TXT("OPEN");
    case FLT_SHORT:     return TXT("SHORT");
    case FLT_OVERTEMP:  return TXT("OVERTEMP");
    case FLT_UNDERTEMP: return TXT("UNDERTEMP");
    case FLT_RUNAWAY:   return TXT("RUNAWAY");
  }
  return TXT("?");
}

// ===================== Конфигурация по умолчанию и EEPROM =====================
static void loadDefaultConfig() {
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
  g_cfg.tsMs        = 200;
  g_cfg.slowWinS    = 4;
  g_cfg.minPulseMs  = 200;

  g_cfg.startDelayS = 0;
  g_cfg.minOffS     = 0;
  g_cfg.minOnS      = 0;
  g_cfg.interlockS  = 2;

  g_cfg.tMinC       = -40.0f;
  g_cfg.tMaxC       = 110.0f;
  g_cfg.runawayS    = 0; // 0 = выключено по умолчанию (включается LIMITS ... <s > 0>)
  g_cfg.runawayDc   = 1.5f;

  g_cfg.ntcBeta     = 3950.0f;
  g_cfg.ntcR0       = 10000.0f;
  g_cfg.ntcRser     = 10000.0f;
  g_cfg.ntcOffset   = 0.0f;

  g_cfg.soakSp      = 45.0f;
  g_cfg.soakSec     = 60;
  g_cfg.soakBand    = 1.0f;

  g_cfg.schedDayH   = 7;
  g_cfg.schedNightH = 22;
  g_cfg.schedDaySp  = 35.0f;
  g_cfg.schedNightSp= 22.0f;

  g_cfg.ramp[0] = {45.0f, 30.0f, 10};
  g_cfg.ramp[1] = {65.0f, 30.0f, 15};
  g_cfg.ramp[2] = {30.0f, 40.0f, 10};
  g_cfg.ramp[3] = {0.0f,  0.0f,  0};

  g_cfg.plantAmb    = 24.0f;
  g_cfg.plantTau    = 18.0f;
  g_cfg.plantGainH  = 0.90f;
  g_cfg.plantGainC  = 0.45f;
}

static bool saveConfigEeprom() {
  g_cfg.magic = EEPROM_MAGIC;
  g_cfg.ver   = EEPROM_VER;
  g_cfg.crc   = calcCrc8((const uint8_t *)&g_cfg, sizeof(ConfigData) - 1);
  const uint8_t *p = (const uint8_t *)&g_cfg;
  for (size_t i = 0; i < sizeof(ConfigData); ++i) {
    eeprom_update_byte((uint8_t *)(uintptr_t)i, p[i]);
    wdt_reset();
  }
  return true;
}

static bool loadConfigEeprom() {
  ConfigData tmp;
  uint8_t *p = (uint8_t *)&tmp;
  for (size_t i = 0; i < sizeof(ConfigData); ++i) {
    p[i] = eeprom_read_byte((const uint8_t *)(uintptr_t)i);
  }
  if (tmp.magic != EEPROM_MAGIC || tmp.ver != EEPROM_VER) return false;
  uint8_t crc = calcCrc8((const uint8_t *)&tmp, sizeof(ConfigData) - 1);
  if (crc != tmp.crc) return false;
  if (tmp.topology > TOP_2ST || tmp.outType > OUT_RELAY ||
      tmp.ctrlMode > CTRL_AUTOTUNE || tmp.sensorSrc > SRC_SIM ||
      tmp.progMode > PROG_SCHED || tmp.tsMs < 100 || tmp.tsMs > 2000 ||
      tmp.slowWinS < 1 || tmp.slowWinS > 30) return false;
  g_cfg = tmp;
  if (g_cfg.ctrlMode == CTRL_AUTOTUNE) g_cfg.ctrlMode = CTRL_PID;
  return true;
}

// ===================== Атомарный WDT (2 такта sts) =====================
static void startWdtReset2s() {
#ifdef P03_HOST_TEST
  WDTCSR = 0x0F;
#else
  uint8_t wdce = (uint8_t)(_BV(WDCE) | _BV(WDE));
  uint8_t val  = (uint8_t)(_BV(WDE) | _BV(WDP2) | _BV(WDP1) | _BV(WDP0)); // 2.0 s Reset
  uint8_t s = SREG; cli();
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
#endif
}

static void stopWdt() {
#ifdef P03_HOST_TEST
  WDTCSR = 0; MCUSR &= (uint8_t)~_BV(WDRF);
#else
  uint8_t wdce = (uint8_t)(_BV(WDCE) | _BV(WDE));
  uint8_t zero = 0;
  uint8_t s = SREG; cli();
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
#endif
}

// ===================== Аппаратные таймеры ATmega328PB =====================
// Timer1: 16-бит Fast PWM Mode 14 (ICR1=999, /64 -> 250.0 Гц) на D9 (OC1A) и D10 (OC1B)
static void initTimer1Pwm() {
  uint8_t s = SREG; cli();
  TCCR1A = _BV(WGM11); // Fast PWM mode 14 (WGM13:0 = 1110), выходы OC1A/B пока отключены
  TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS11) | _BV(CS10); // /64 -> 250 кГц
  ICR1   = PWM_TOP;
  OCR1A  = 0;
  OCR1B  = 0;
  TCNT1  = 0;
  TIMSK1 = 0; // аппаратный ШИМ без прерываний!
  SREG = s;
}

// Прямая установка выходов D9 (OUT1, красный) и D10 (OUT2, зелёный): 0..1000
static void applyHardwareOutputs(uint16_t d1, uint16_t d2) {
  if (d1 > 1000) d1 = 1000;
  if (d2 > 1000) d2 = 1000;
  // Break-before-make: предыдущий физический выход должен уже быть выключен.
  const uint16_t prev1 = g_physOut1, prev2 = g_physOut2;
  if (g_cfg.topology == TOP_2HC) {
    if (prev1) d2 = 0;
    if (prev2) d1 = 0;
    if (d1 && d2) d2 = 0;
  }

  uint8_t s = SREG; cli();
  // Канал 1: D9 (OC1A / PB1)
  if (d1 == 0) {
    TCCR1A &= (uint8_t)~(_BV(COM1A1) | _BV(COM1A0));
    PORTB  &= (uint8_t)~MASK_OUT1;
  } else if (d1 >= 1000) {
    TCCR1A &= (uint8_t)~(_BV(COM1A1) | _BV(COM1A0));
    PORTB  |= MASK_OUT1;
  } else {
    OCR1A   = (uint16_t)(d1 - 1);
    TCCR1A  = (uint8_t)((TCCR1A & ~_BV(COM1A0)) | _BV(COM1A1));
  }
  // Канал 2: D10 (OC1B / PB2)
  if (d2 == 0) {
    TCCR1A &= (uint8_t)~(_BV(COM1B1) | _BV(COM1B0));
    PORTB  &= (uint8_t)~MASK_OUT2;
  } else if (d2 >= 1000) {
    TCCR1A &= (uint8_t)~(_BV(COM1B1) | _BV(COM1B0));
    PORTB  |= MASK_OUT2;
  } else {
    OCR1B   = (uint16_t)(d2 - 1);
    TCCR1A  = (uint8_t)((TCCR1A & ~_BV(COM1B0)) | _BV(COM1B1));
  }
  SREG = s;

  // Отсчёт защитных пауз только после записи физических выходов.
  const uint32_t now = readMsAtomic();
  if ((prev1 && !d1) || (prev2 && !d2)) g_lastAnyOffMs = now;
  if (d1 || d2) g_lastActiveCh = d1 ? (d2 ? 3 : 1) : 2;
  if ((prev1 != 0) != (d1 != 0)) g_ch1.lastChangeMs = now;
  if ((prev2 != 0) != (d2 != 0)) g_ch2.lastChangeMs = now;
  g_ch1.physOn = d1 != 0;
  g_ch2.physOn = d2 != 0;
  g_physOut1 = d1;
  g_physOut2 = d2;
}

// Timer2: ровно 1.000 мс системный тик
static void initTimer2_1ms() {
  uint8_t s = SREG; cli();
  TCCR2A = _BV(WGM21);
  TCCR2B = _BV(CS22); // /64 -> 250 кГц
  OCR2A  = 249;       // 250 тиков = 1.000 мс
  TCNT2  = 0;
  TIFR2  = _BV(OCF2A);
  TIMSK2 = _BV(OCIE2A);
  SREG = s;
}

// Timer3 (эксклюзив ATmega328PB): аппаратный период дискретизации PID (100..2000 мс)
static void configureTimer3Ts(uint16_t tsMs) {
  if (tsMs < 100) tsMs = 100;
  if (tsMs > 2000) tsMs = 2000;
  uint32_t ticks = (15625UL * tsMs + 500UL) / 1000UL; // /1024 -> 15625 Гц (64 мкс/тик)
  if (ticks == 0) ticks = 1;
  if (ticks > 65536UL) ticks = 65536UL;
  uint16_t ocr = (uint16_t)(ticks - 1UL);

  uint8_t s = SREG; cli();
  g_pidPending = 0;
  g_soakInBand = false;
  g_slowWindowTicks = (uint16_t)(g_cfg.slowWinS * 100U);
  if (g_slowTick10ms >= g_slowWindowTicks) g_slowTick10ms = 0;
#ifdef TCCR3A
  TCCR3A = 0;
  TCCR3B = 0;
  TCNT3  = 0;
  OCR3A  = ocr;
  TIFR3  = _BV(OCF3A);
  TIMSK3 = _BV(OCIE3A);
  TCCR3B = _BV(WGM32) | _BV(CS32) | _BV(CS30); // CTC, /1024
#else
  (void)ocr;
#endif
  SREG = s;
}

// Timer4 (эксклюзив ATmega328PB): ровно 10.000 мс тик окна SLOW_PWM
static void initTimer4SlowPwm() {
  uint8_t s = SREG; cli();
#ifdef TCCR4A
  TCCR4A = 0;
  TCCR4B = 0;
  TCNT4  = 0;
  OCR4A  = 2499; // 16 МГц / 64 = 250 кГц -> 2500 тиков = 10.000 мс
  TIFR4  = _BV(OCF4A);
  TIMSK4 = _BV(OCIE4A);
  TCCR4B = _BV(WGM42) | _BV(CS41) | _BV(CS40); // CTC, /64
#endif
  SREG = s;
}

// Отключаем только неиспользуемые блоки ATmega328PB (Timer3 и Timer4 ОСТАВЛЯЕМ ВКЛЮЧЁННЫМИ!)
static void configurePowerReduction() {
#ifdef PRR0
  #ifdef PRSPI0
  PRR0 |= _BV(PRSPI0);
  #elif defined(PRSPI)
  PRR0 |= _BV(PRSPI);
  #endif
#endif
#ifdef PRR1
  uint8_t m1 = 0;
  #ifdef PRUSART1
  m1 |= _BV(PRUSART1);
  #endif
  #ifdef PRSPI1
  m1 |= _BV(PRSPI1);
  #endif
  #ifdef PRTWI1
  m1 |= _BV(PRTWI1);
  #endif
  #ifdef PRPTC
  m1 |= _BV(PRPTC);
  #endif
  PRR1 |= m1; // PRTIM3=0 и PRTIM4=0 -> оба 16-битных таймера активны!
#endif
}

// ===================== Прерывания =====================
ISR(TIMER2_COMPA_vect) {
  g_ms++;
  if (!g_btnArmed) {
    if (PIND & MASK_BTN) {
      if (g_relStable < DEBOUNCE_RELEASE_MS) g_relStable++;
      if (g_relStable >= DEBOUNCE_RELEASE_MS) {
        g_btnArmed  = true;
        g_relStable = 0;
      }
    } else {
      g_relStable = 0;
    }
  }
}

#ifdef TIMER3_COMPA_vect
ISR(TIMER3_COMPA_vect) {
  if (g_pidPending < 255) ++g_pidPending;
}
#endif

#ifdef TIMER4_COMPA_vect
ISR(TIMER4_COMPA_vect) {
  // Main updates the cached 16-bit window with interrupts masked.
  const uint16_t winTicks = g_slowWindowTicks;
  uint16_t nxt = (uint16_t)(g_slowTick10ms + 1U);
  if (nxt >= winTicks) nxt = 0;
  g_slowTick10ms = nxt;
}
#endif

ISR(INT0_vect) {
  if (!g_btnArmed) return;
  if ((uint32_t)(g_ms - g_lastPressMs) < DEBOUNCE_PRESS_MS) return;
  g_btnArmed    = false;
  g_relStable   = 0;
  g_lastPressMs = g_ms;
  if (g_btnPending < 8) g_btnPending++;
}

// ===================== АЦП: NTC (ADC1) + Bandgap VCC + Chip Temp (ADC8) =====================
static uint16_t readAdcOversampled16(uint8_t admuxVal, bool settle2ms) {
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0); // /128 -> 125 кГц
  ADMUX  = admuxVal;
  if (settle2ms) _delay_ms(2);
  // Первое преобразование после смены канала/опоры отбрасываем
  ADCSRA |= _BV(ADSC);
  while (ADCSRA & _BV(ADSC)) {}
  uint32_t acc = 0;
  for (uint8_t i = 0; i < 16; ++i) {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {}
    acc += ADC;
  }
  return (uint16_t)(acc >> 4);
}

static void readInternalDiagnostics() {
  // 1. VCC через 1.1 В Bandgap (канал 14 = 0x0E, опора AVCC)
  uint16_t bg = readAdcOversampled16((uint8_t)(_BV(REFS0) | 0x0E), true);
  if (bg > 20) {
    g_vccMv = (uint16_t)((1100UL * 1023UL + (bg / 2U)) / bg);
  }
  // 2. Внутренний датчик температуры кристалла (ADC8, опора 1.1 В):
  //    конденсатор 100 нФ на AREF платы Nano разряжается через ~32 кОм (tau ~ 3.2 мс),
  //    для полного спада с 4.8 В до 1.10 В (< 1 мВ ошибки) требуется ~25-30 мс.
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
  ADMUX  = (uint8_t)(_BV(REFS1) | _BV(REFS0) | 0x08);
  for (uint8_t i = 0; i < 30; ++i) {
    _delay_ms(1);
    wdt_reset();
  }
  for (uint8_t i = 0; i < 4; ++i) {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {}
  }
  uint16_t t8 = readAdcOversampled16((uint8_t)(_BV(REFS1) | _BV(REFS0) | 0x08), false);
  g_adc8Raw = t8;
  // Даташит ATmega328PB (DS40001906, Table 28-2): 242 мВ @ -40°C (225 LSB),
  // 314 мВ @ +25°C (292 LSB), 380 мВ @ +85°C (354 LSB) -> T = (ADC8 - 266.0) / 1.035
  g_mcuTempC = ((float)t8 - 266.0f) / 1.035f;
  // Возвращаем опорное AVCC на ADC1 и заряжаем конденсатор AREF обратно
  ADMUX = (uint8_t)(_BV(REFS0) | 0x01);
  _delay_ms(5);
  (void)readAdcOversampled16((uint8_t)(_BV(REFS0) | 0x01), false);
}

static bool readNtcTempC(float &outTempC, FaultCode &outFault) {
  outFault = FLT_NONE;
  uint16_t raw = readAdcOversampled16((uint8_t)(_BV(REFS0) | 0x01), false); // ADC1 = A1
  g_adcRaw = raw;

  if (g_simFault == 1) { outFault = FLT_OPEN;  return false; }
  if (g_simFault == 2) { outFault = FLT_SHORT; return false; }
  if (raw <= 6)        { outFault = FLT_OPEN;  return false; }
  if (raw >= 1017)     { outFault = FLT_SHORT; return false; }

  if (!g_emaInit) {
    g_adcEma = (float)raw;
    g_emaInit = true;
  } else {
    g_adcEma = 0.25f * (float)raw + 0.75f * g_adcEma;
  }

  // Делитель ZYA0031: 5V -> RN1(NTC) -> узел -> R17(10K) -> GND
  // R_ntc = R_ser * (1023 / adc - 1)
  float rNtc = g_cfg.ntcRser * ((1023.0f / g_adcEma) - 1.0f);
  if (rNtc < 1.0f) { outFault = FLT_SHORT; return false; }

  float invT = (1.0f / 298.15f) + (logf(rNtc / g_cfg.ntcR0) / g_cfg.ntcBeta);
  outTempC = (1.0f / invT) - 273.15f + g_cfg.ntcOffset;
  return true;
}

// ===================== Часы DS1307Z (I2C / TWI0) =====================
static inline uint8_t bcd2dec(uint8_t b) { return (uint8_t)((b >> 4) * 10 + (b & 0x0F)); }
static inline uint8_t dec2bcd(uint8_t d) { return (uint8_t)(((d / 10) << 4) | (d % 10)); }

static void readRtcReal() {
  uint8_t data[7];
  if (!twi0ReadRegisters(DS1307_ADDR, 0, data, sizeof(data))) {
    g_rtcStatus = RTC_ABSENT; return;
  }
  const uint8_t r0=data[0],r1=data[1],r2=data[2],r4=data[4],r5=data[5],r6=data[6];
  g_rtcStatus      = (r0 & 0x80) ? RTC_HALTED : RTC_OK;
  g_rtcTime.second = bcd2dec(r0 & 0x7F);
  g_rtcTime.minute = bcd2dec(r1 & 0x7F);
  if (r2 & 0x40) {
    uint8_t h = bcd2dec(r2 & 0x1F);
    bool pm = (r2 & 0x20) != 0;
    if (pm && h < 12) h += 12;
    if (!pm && h == 12) h = 0;
    g_rtcTime.hour = h;
  } else {
    g_rtcTime.hour = bcd2dec(r2 & 0x3F);
  }
  g_rtcTime.day   = bcd2dec(r4 & 0x3F);
  g_rtcTime.month = bcd2dec(r5 & 0x1F);
  g_rtcTime.year  = (uint16_t)(2000 + bcd2dec(r6));
}

static bool writeRtcTime(uint16_t yr, uint8_t mo, uint8_t dy, uint8_t hh, uint8_t mm, uint8_t ss) {
  const uint8_t data[] = {0, (uint8_t)(dec2bcd(ss)&0x7F), dec2bcd(mm),
    (uint8_t)(dec2bcd(hh)&0x3F), 1, dec2bcd(dy), dec2bcd(mo),
    dec2bcd((uint8_t)(yr%100))};
  if (!twi0Write(DS1307_ADDR,data,sizeof(data))) { g_rtcStatus = RTC_ABSENT; return false; }
  readRtcReal();
  return (g_rtcStatus == RTC_OK);
}

// ===================== Тепловая модель 2-го порядка =====================
static void resetPlant() {
  g_plantT1 = g_cfg.plantAmb;
  g_plantT2 = g_cfg.plantAmb;
}

static void stepThermalPlant(float dtS) {
  float u1 = (float)g_physOut1 / 10.0f; // 0..100%
  float u2 = (float)g_physOut2 / 10.0f; // 0..100%
  float drive = 0.0f;
  if (g_cfg.topology == TOP_1H) {
    drive = g_cfg.plantGainH * u1;
  } else if (g_cfg.topology == TOP_1C) {
    drive = -g_cfg.plantGainC * u2;
  } else if (g_cfg.topology == TOP_2HC) {
    drive = g_cfg.plantGainH * u1 - g_cfg.plantGainC * u2;
  } else { // TOP_2ST: вторая ступень добавляет +60% мощности нагрева
    drive = g_cfg.plantGainH * (u1 + 0.60f * u2);
  }
  float tau1 = (g_cfg.plantTau < 2.0f) ? 2.0f : g_cfg.plantTau;
  float tau2 = tau1 * 0.28f; // вторая инерционность (датчик) для честной фазовой задержки
  float tEq = g_cfg.plantAmb + drive;
  g_plantT1 += (dtS / tau1) * (tEq - g_plantT1);
  g_plantT2 += (dtS / tau2) * (g_plantT1 - g_plantT2);
}

// ===================== Задержки, антициклинг и interlock =====================
static bool guardChannel(ChannelGuard &ch, bool wantOn, uint8_t chId, uint32_t nowMs) {
  ch.blocked = false;
  if (!g_runEn || g_fault != FLT_NONE) {
    if (ch.physOn) {
      ch.physOn = false;
      ch.lastChangeMs = nowMs;
    }
    return false;
  }

  // Задержка первого пуска (START_DELAY)
  if (wantOn && !ch.physOn && g_cfg.startDelayS > 0) {
    if ((uint32_t)(nowMs - g_runStartMs) < (uint32_t)g_cfg.startDelayS * 1000UL) {
      ch.blocked = true;
      return false;
    }
  }

  // Interlock между нагревом и охлаждением в 2HC
  if (wantOn && !ch.physOn && g_cfg.topology == TOP_2HC) {
    const bool otherOn = chId == 1 ? (g_ch2.physOn || g_physOut2) : (g_ch1.physOn || g_physOut1);
    const bool wait = g_lastActiveCh != 0 && g_lastActiveCh != chId &&
        (uint32_t)(nowMs - g_lastAnyOffMs) < (uint32_t)g_cfg.interlockS * 1000UL;
    if (otherOn || wait) {
      ch.blocked = true;
      return false;
    }
  }

  // MIN_OFF (защита компрессора / реле от частых пусков)
  if (wantOn && !ch.physOn && g_cfg.minOffS > 0 && ch.lastChangeMs > 0) {
    if ((uint32_t)(nowMs - ch.lastChangeMs) < (uint32_t)g_cfg.minOffS * 1000UL) {
      ch.blocked = true;
      return false;
    }
  }

  // MIN_ON (минимальное время удержания во включённом состоянии)
  if (!wantOn && ch.physOn && g_cfg.minOnS > 0) {
    if ((uint32_t)(nowMs - ch.lastChangeMs) < (uint32_t)g_cfg.minOnS * 1000UL) {
      return true;
    }
  }

  if (wantOn != ch.physOn) {
    ch.physOn = wantOn;
    ch.lastChangeMs = nowMs;
  }
  return ch.physOn;
}

// Преобразование командной мощности (0..100%) в физический выход (0..1000) с учётом OUTTYPE и защит
static void driveOutputsFromCmd(uint32_t nowMs) {
  if (!g_runEn || g_fault != FLT_NONE) {
    g_soakInBand = false;
    guardChannel(g_ch1, false, 1, nowMs);
    guardChannel(g_ch2, false, 2, nowMs);
    applyHardwareOutputs(0, 0);
    return;
  }

  uint16_t d1 = 0, d2 = 0;

  if (g_cfg.outType == OUT_PWM) {
    bool req1 = (g_cmdOut1 >= 0.5f);
    bool req2 = (g_cmdOut2 >= 0.5f);
    bool en1  = guardChannel(g_ch1, req1, 1, nowMs);
    bool en2  = guardChannel(g_ch2, req2, 2, nowMs);
    d1 = en1 ? (req1 ? (uint16_t)clampf(g_cmdOut1 * 10.0f + 0.5f, 0.0f, 1000.0f) : g_physOut1) : 0;
    d2 = en2 ? (req2 ? (uint16_t)clampf(g_cmdOut2 * 10.0f + 0.5f, 0.0f, 1000.0f) : g_physOut2) : 0;
  } else if (g_cfg.outType == OUT_RELAY) {
    bool req1 = (g_cmdOut1 >= 50.0f);
    bool req2 = (g_cmdOut2 >= 50.0f);
    bool en1  = guardChannel(g_ch1, req1, 1, nowMs);
    bool en2  = guardChannel(g_ch2, req2, 2, nowMs);
    d1 = en1 ? 1000 : 0;
    d2 = en2 ? 1000 : 0;
  } else { // OUT_SLOW (Timer4 10 ms grid)
    uint16_t winTicks = (uint16_t)(g_cfg.slowWinS * 100U);
    if (winTicks < 100) winTicks = 100;
    uint16_t minTicks = (uint16_t)((g_cfg.minPulseMs + 9U) / 10U);
    if (minTicks > winTicks) minTicks = winTicks;
    uint16_t curTick  = readSlowTickAtomic();

    uint16_t on1 = (uint16_t)((g_cmdOut1 * (float)winTicks) / 100.0f + 0.5f);
    if (on1 < minTicks) on1 = 0;
    if (on1 > winTicks - minTicks && g_cmdOut1 > 50.0f) on1 = winTicks;

    uint16_t on2 = (uint16_t)((g_cmdOut2 * (float)winTicks) / 100.0f + 0.5f);
    if (on2 < minTicks) on2 = 0;
    if (on2 > winTicks - minTicks && g_cmdOut2 > 50.0f) on2 = winTicks;

    bool req1 = (on1 > 0) && (curTick < on1);
    bool req2 = (on2 > 0) && (curTick < on2);
    // В SLOW_PWM интерлок и START_DELAY проверяем на уровне канала
    bool en1  = guardChannel(g_ch1, req1, 1, nowMs);
    bool en2  = guardChannel(g_ch2, req2, 2, nowMs);
    d1 = en1 ? 1000 : 0;
    d2 = en2 ? 1000 : 0;
  }

  applyHardwareOutputs(d1, d2);
}

// ===================== Жёлтый индикатор статуса / включения активного элемента (D8) =====================
static void updateStatusLed(uint32_t nowMs) {
  bool ledOn = false;
  if (g_fault != FLT_NONE) {
    // Быстрое мигание 150/150 мс при аварии
    ledOn = ((nowMs / 150UL) & 1UL) != 0;
  } else if (g_ch1.blocked || g_ch2.blocked || g_atActive) {
    // Медленное мигание 500/500 мс: защитная задержка или автонастройка AUTOTUNE
    ledOn = ((nowMs / 500UL) & 1UL) != 0;
  } else if (g_physOut1 > 0 || g_physOut2 > 0) {
    // Ровное горение: активный элемент физически включён!
    ledOn = true;
  } else {
    ledOn = false;
  }
  if (ledOn) PORTB |= MASK_STAT; else PORTB &= (uint8_t)~MASK_STAT;
}

// ===================== Релейный автотюнер (Острём–Хегглунд) =====================
static void startAutotune(float ampPct, float hystC) {
  g_atAmpPct       = clampf(ampPct, 20.0f, 100.0f);
  g_atHystC        = clampf(hystC, 0.1f, 5.0f);
  g_atActive       = true;
  g_atHigh         = (g_tempC <= g_activeSp);
  g_atCycles       = 0;
  g_atCurMax       = g_tempC;
  g_atCurMin       = g_tempC;
  g_atSumAmp       = 0.0f;
  g_atLastSwitchMs = readMsAtomic();
  g_atSumPeriodMs  = 0;
  g_atPeriodCnt    = 0;
  g_cfg.ctrlMode   = CTRL_AUTOTUNE;
  g_runEn          = true;
  uart0.print(TXT("EV ATUNE_START SP=")); uart0.print(g_activeSp, 1);
  uart0.print(TXT(" AMP=")); uart0.print(g_atAmpPct, 0);
  uart0.print(TXT(" HYST=")); uart0.println(g_atHystC, 2);
}

static void stepAutotune(uint32_t nowMs) {
  if (g_tempC > g_atCurMax) g_atCurMax = g_tempC;
  if (g_tempC < g_atCurMin) g_atCurMin = g_tempC;

  bool switched = false;
  if (g_atHigh && g_tempC >= g_activeSp + g_atHystC) {
    g_atHigh = false;
    switched = true;
  } else if (!g_atHigh && g_tempC <= g_activeSp - g_atHystC) {
    g_atHigh = true;
    switched = true;
    // Завершён полный период (переход LOW -> HIGH)
    uint32_t per = nowMs - g_atLastSwitchMs;
    g_atLastSwitchMs = nowMs;
    g_atCycles++;
    if (g_atCycles >= 2) { // пропускаем 1-й переходный цикл
      float amp = 0.5f * (g_atCurMax - g_atCurMin);
      g_atSumAmp += amp;
      g_atSumPeriodMs += per;
      g_atPeriodCnt++;
    }
    g_atCurMax = g_tempC;
    g_atCurMin = g_tempC;
  }
  (void)switched;

  // Задаём релейное воздействие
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

  if (g_atPeriodCnt >= 3) {
    float aAvg = g_atSumAmp / (float)g_atPeriodCnt;
    float tuS  = ((float)g_atSumPeriodMs / (float)g_atPeriodCnt) / 1000.0f;
    if (aAvg < 0.05f) aAvg = 0.05f;
    if (tuS < 0.5f)   tuS  = 0.5f;
    float d = 0.5f * g_atAmpPct;
    g_atKu = (4.0f * d) / (3.1415926f * aAvg);
    g_atTu = tuS;

    // Ziegler-Nichols classic
    g_atZnKp = 0.60f * g_atKu;
    g_atZnKi = 1.20f * g_atKu / g_atTu;
    g_atZnKd = 0.075f * g_atKu * g_atTu;
    // Tyreus-Luyben (более плавный, без большого перерегулирования)
    g_atTlKp = 0.4545f * g_atKu;
    g_atTlKi = g_atTlKp / (2.2f * g_atTu);
    g_atTlKd = g_atTlKp * g_atTu / 6.3f;

    g_atHasResult  = true;
    g_atActive     = false;
    g_cfg.ctrlMode = CTRL_PID;
    g_pidInit      = false;

    uart0.print(TXT("EV ATUNE_DONE Ku=")); uart0.print(g_atKu, 2);
    uart0.print(TXT(" Tu=")); uart0.print(g_atTu, 2);
    uart0.print(TXT(" ZN=")); uart0.print(g_atZnKp, 2); uart0.write('/');
    uart0.print(g_atZnKi, 3); uart0.write('/'); uart0.print(g_atZnKd, 2);
    uart0.print(TXT(" TL=")); uart0.print(g_atTlKp, 2); uart0.write('/');
    uart0.print(g_atTlKi, 3); uart0.write('/'); uart0.println(g_atTlKd, 2);
    chirpOptional(80);
  }
}

// ===================== Программы времени (SOAK / RAMP / SCHED) =====================
static void stepProgramMode(uint32_t dtMs, uint32_t nowMs) {
  if (!g_runEn || g_fault != FLT_NONE) return;

  if (g_cfg.progMode == PROG_OFF) {
    g_activeSp = g_cfg.spC;
    return;
  }

  if (g_cfg.progMode == PROG_SOAK) {
    g_activeSp = g_cfg.soakSp;
    const uint32_t elapsed = nowMs - g_soakLastMs;
    // Нельзя засчитывать пропущенные измерения или выход за пределы полосы.
    if (!(fabsf(g_tempC - g_cfg.soakSp) <= g_cfg.soakBand)) {
      if (g_soakInBand) uart0.println(TXT("EV SOAK_RESET"));
      g_soakInBand = false;
      return;
    }
    if (!g_soakInBand || elapsed > 2UL * g_cfg.tsMs) {
      g_soakInBand = true;
      g_soakRemainMs = (uint32_t)g_cfg.soakSec * 1000UL;
      uart0.print(TXT("EV SOAK_START SP=")); uart0.print(g_cfg.soakSp, 1);
      uart0.print(TXT(" SEC=")); uart0.println(g_cfg.soakSec);
    } else {
      if (g_soakRemainMs > elapsed) {
        g_soakRemainMs -= elapsed;
      } else {
        g_soakRemainMs = 0;
        g_runEn = false;
        g_cfg.progMode = PROG_OFF;
        uart0.print(TXT("EV SOAK_DONE T=")); uart0.println(nowMs);
        chirpOptional(150);
      }
    }
    g_soakLastMs = nowMs;
    return;
  }

  if (g_cfg.progMode == PROG_RAMP) {
    if (g_rampDone || g_rampIdx >= 4) {
      g_runEn = false;
      return;
    }
    const RampStep &st = g_cfg.ramp[g_rampIdx];
    if (st.holdSec == 0 && st.rateCMin <= 0.0f && fabsf(st.targetC) < 0.01f) {
      g_rampDone = true;
      g_runEn = false;
      uart0.print(TXT("EV RAMP_DONE T=")); uart0.println(nowMs);
      chirpOptional(150);
      return;
    }
    if (!g_rampHolding) {
      float maxStep = (st.rateCMin > 0.0f) ? (st.rateCMin * ((float)dtMs / 60000.0f)) : 1000.0f;
      float diff = st.targetC - g_activeSp;
      if (fabsf(diff) <= maxStep) {
        g_activeSp = st.targetC;
        g_rampHolding = true;
        g_rampHoldRemMs = (uint32_t)st.holdSec * 1000UL;
        uart0.print(TXT("EV RAMP_HOLD STEP=")); uart0.print(g_rampIdx);
        uart0.print(TXT(" SP=")); uart0.print(g_activeSp, 1);
        uart0.print(TXT(" SEC=")); uart0.println(st.holdSec);
      } else {
        g_activeSp += (diff > 0.0f) ? maxStep : -maxStep;
      }
    } else {
      if (g_rampHoldRemMs > dtMs) {
        g_rampHoldRemMs -= dtMs;
      } else {
        g_rampHoldRemMs = 0;
        g_rampHolding = false;
        g_rampIdx++;
        if (g_rampIdx >= 4 || (g_cfg.ramp[g_rampIdx].holdSec == 0 && g_cfg.ramp[g_rampIdx].rateCMin <= 0.0f && fabsf(g_cfg.ramp[g_rampIdx].targetC) < 0.01f)) {
          g_rampDone = true;
          g_runEn = false;
          uart0.print(TXT("EV RAMP_DONE T=")); uart0.println(nowMs);
          chirpOptional(150);
        } else {
          uart0.print(TXT("EV RAMP_STEP ")); uart0.println(g_rampIdx);
        }
      }
    }
    return;
  }

  if (g_cfg.progMode == PROG_SCHED) {
    if ((uint32_t)(nowMs - g_lastRtcPollMs) >= 2000UL) {
      g_lastRtcPollMs = nowMs;
      readRtcReal();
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

// ===================== Главный шаг контура регулирования (по тику Timer3) =====================
static void triggerFault(FaultCode f, uint32_t nowMs) {
  if (g_fault == f) return;
  g_fault = f;
  g_soakInBand = false;
  g_atActive = false;
  g_cmdOut1 = 0.0f;
  g_cmdOut2 = 0.0f;
  applyHardwareOutputs(0, 0);
  uart0.print(TXT("EV FAULT ")); uart0.print(faultName(f));
  uart0.print(TXT(" T=")); uart0.println(nowMs);
  chirpOptional(120);
}

static void stepControlLoop(uint32_t nowMs) {
  float dtS = (float)g_cfg.tsMs / 1000.0f;
  g_loopSteps++;

  // 1. Обновляем температуру от выбранного источника
  FaultCode sensFault = FLT_NONE;
  if (g_cfg.sensorSrc == SRC_NTC) {
    float tc = g_tempC;
    if (!readNtcTempC(tc, sensFault)) {
      triggerFault(sensFault, nowMs);
      return;
    }
    g_tempC = tc;
  } else if (g_cfg.sensorSrc == SRC_PLANT) {
    if (g_simFault == 1) { triggerFault(FLT_OPEN, nowMs); return; }
    if (g_simFault == 2) { triggerFault(FLT_SHORT, nowMs); return; }
    stepThermalPlant(dtS);
    g_tempC = g_plantT2;
  } else { // SRC_SIM
    if (g_simFault == 1) { triggerFault(FLT_OPEN, nowMs); return; }
    if (g_simFault == 2) { triggerFault(FLT_SHORT, nowMs); return; }
    g_tempC = g_simTempC;
  }

  // 2. Аварийные пределы T_MIN / T_MAX
  if (g_tempC > g_cfg.tMaxC) { triggerFault(FLT_OVERTEMP, nowMs); return; }
  if (g_tempC < g_cfg.tMinC) { triggerFault(FLT_UNDERTEMP, nowMs); return; }

  // 3. Обновляем программу (SOAK / RAMP / SCHED)
  stepProgramMode(g_cfg.tsMs, nowMs);

  // 4. Если авария или STOP -> выходы 0
  if (!g_runEn || g_fault != FLT_NONE) {
    g_cmdOut1 = 0.0f;
    g_cmdOut2 = 0.0f;
    g_pidP = g_pidD = 0.0f;
    g_runawayArm = false;
    driveOutputsFromCmd(nowMs);
    return;
  }

  // 5. Расчёт управляющего воздействия
  if (g_cfg.ctrlMode == CTRL_MANUAL) {
    g_cmdOut1 = g_manOut1;
    g_cmdOut2 = g_manOut2;
    // Bumpless transfer: поддерживаем интегратор равным ручному выходу
    g_pidI = (g_cfg.topology == TOP_2HC) ? (g_manOut1 - g_manOut2) : (g_cfg.topology == TOP_1C ? g_manOut2 : g_manOut1);
    g_pidPrevT = g_tempC;
    g_pidInit = true;
  } else if (g_cfg.ctrlMode == CTRL_AUTOTUNE && g_atActive) {
    stepAutotune(nowMs);
  } else if (g_cfg.ctrlMode == CTRL_ONOFF) {
    float sp = g_activeSp;
    if (g_cfg.topology == TOP_1H) {
      if (g_tempC <= sp - g_cfg.hystLo) g_onoffState1 = true;
      else if (g_tempC >= sp + g_cfg.hystHi) g_onoffState1 = false;
      g_cmdOut1 = g_onoffState1 ? 100.0f : 0.0f;
      g_cmdOut2 = 0.0f;
    } else if (g_cfg.topology == TOP_1C) {
      if (g_tempC >= sp + g_cfg.hystHi) g_onoffState2 = true;
      else if (g_tempC <= sp - g_cfg.hystLo) g_onoffState2 = false;
      g_cmdOut1 = 0.0f;
      g_cmdOut2 = g_onoffState2 ? 100.0f : 0.0f;
    } else if (g_cfg.topology == TOP_2HC) {
      float halfDb = 0.5f * g_cfg.deadband;
      if (g_tempC <= sp - halfDb - g_cfg.hystLo)      { g_onoffState1 = true;  g_onoffState2 = false; }
      else if (g_tempC >= sp - halfDb)                { g_onoffState1 = false; }
      if (g_tempC >= sp + halfDb + g_cfg.hystHi)      { g_onoffState2 = true;  g_onoffState1 = false; }
      else if (g_tempC <= sp + halfDb)                { g_onoffState2 = false; }
      g_cmdOut1 = g_onoffState1 ? 100.0f : 0.0f;
      g_cmdOut2 = g_onoffState2 ? 100.0f : 0.0f;
    } else { // TOP_2ST (2-ступенчатый нагрев)
      if (g_tempC <= sp - g_cfg.hystLo) g_onoffState1 = true;
      else if (g_tempC >= sp + g_cfg.hystHi) g_onoffState1 = false;
      if (g_tempC <= sp - g_cfg.boostDelta) g_onoffState2 = true;
      else if (g_tempC >= sp - g_cfg.boostDelta + g_cfg.hystHi) g_onoffState2 = false;
      g_cmdOut1 = g_onoffState1 ? 100.0f : 0.0f;
      g_cmdOut2 = (g_onoffState1 && g_onoffState2) ? 100.0f : 0.0f;
    }
  } else { // CTRL_PID
    float err = g_activeSp - g_tempC;
    if (g_cfg.topology == TOP_1C) err = -err; // обратное действие для охлаждения

    if (!g_pidInit) {
      g_pidPrevT = g_tempC;
      g_pidD = 0.0f;
      g_pidInit = true;
    }

    // Derivative-on-Measurement + 1-й порядок фильтра шума D-канала
    float dMeas = (g_tempC - g_pidPrevT) / dtS;
    g_pidPrevT = g_tempC;
    float rawD = (g_cfg.topology == TOP_1C) ? (g_cfg.kd * dMeas) : (-g_cfg.kd * dMeas);
    g_pidD = g_cfg.dAlpha * rawD + (1.0f - g_cfg.dAlpha) * g_pidD;
    g_pidP = g_cfg.kp * err;

    float outLo = (g_cfg.topology == TOP_2HC) ? -100.0f : 0.0f;
    float outHi = 100.0f;
    float uRaw  = g_pidP + g_pidI + g_pidD;

    // Anti-Windup: интегрируем только если выход не в насыщении в ту же сторону
    bool satHi = (uRaw >= outHi) && (err > 0.0f);
    bool satLo = (uRaw <= outLo) && (err < 0.0f);
    if (!satHi && !satLo && g_cfg.ki > 0.0f) {
      g_pidI = clampf(g_pidI + g_cfg.ki * err * dtS, outLo, outHi);
    }
    float u = clampf(g_pidP + g_pidI + g_pidD, outLo, outHi);

    if (g_cfg.topology == TOP_1H) {
      g_cmdOut1 = u;
      g_cmdOut2 = 0.0f;
    } else if (g_cfg.topology == TOP_1C) {
      g_cmdOut1 = 0.0f;
      g_cmdOut2 = u;
    } else if (g_cfg.topology == TOP_2HC) {
      float halfDb = 0.5f * g_cfg.deadband;
      if (fabsf(g_activeSp - g_tempC) <= halfDb) {
        g_cmdOut1 = 0.0f;
        g_cmdOut2 = 0.0f;
      } else if (u >= 0.0f) {
        g_cmdOut1 = u;
        g_cmdOut2 = 0.0f;
      } else {
        g_cmdOut1 = 0.0f;
        g_cmdOut2 = -u;
      }
    } else { // TOP_2ST: OUT1 = PID, OUT2 = форсаж при большом недогреве
      g_cmdOut1 = u;
      g_cmdOut2 = ((g_activeSp - g_tempC) >= g_cfg.boostDelta && u > 50.0f) ? 100.0f : 0.0f;
    }
  }

  // 6. Защита Thermal Runaway (если включена runawayS > 0 и активен нагрев >= 90%)
  if (g_cfg.runawayS > 0 && g_cmdOut1 >= 90.0f && g_cfg.ctrlMode != CTRL_MANUAL) {
    if (!g_runawayArm) {
      g_runawayArm = true;
      g_runawayStartMs = nowMs;
      g_runawayStartT = g_tempC;
    } else if ((uint32_t)(nowMs - g_runawayStartMs) >= (uint32_t)g_cfg.runawayS * 1000UL) {
      if ((g_tempC - g_runawayStartT) < g_cfg.runawayDc) {
        triggerFault(FLT_RUNAWAY, nowMs);
        return;
      }
      g_runawayStartMs = nowMs;
      g_runawayStartT = g_tempC;
    }
  } else {
    g_runawayArm = false;
  }

  // 7. Применяем выходы с учётом защит
  driveOutputsFromCmd(nowMs);
}

// ===================== Отчёты UART0 =====================
static void reportState() {
  uint32_t now = readMsAtomic();
  uart0.print(TXT("STATE "));
  uart0.print(g_runEn ? TXT("RUN") : TXT("STOP"));
  uart0.write(' '); uart0.print(ctrlName(g_cfg.ctrlMode));
  uart0.write(' '); uart0.print(topName(g_cfg.topology));
  uart0.write(' '); uart0.print(outName(g_cfg.outType));
  uart0.print(TXT(" SRC="));  uart0.print(srcName(g_cfg.sensorSrc));
  uart0.print(TXT(" PROG=")); uart0.print(progName(g_cfg.progMode));
  uart0.print(TXT(" FLT="));  uart0.print(faultName(g_fault));
  uart0.print(TXT(" TEMP=")); uart0.print(g_tempC, 2);
  uart0.print(TXT(" SP="));   uart0.print(g_activeSp, 2);
  uart0.print(TXT(" OUT1=")); uart0.print(g_cmdOut1, 1);
  uart0.print(TXT(" OUT2=")); uart0.print(g_cmdOut2, 1);
  uart0.print(TXT(" P1="));   uart0.print(g_physOut1);
  uart0.print(TXT(" P2="));   uart0.print(g_physOut2);
  uart0.print(TXT(" ACT="));  uart0.print((g_physOut1 > 0 || g_physOut2 > 0) ? 1 : 0);
  uart0.print(TXT(" BLK="));  uart0.print((g_ch1.blocked || g_ch2.blocked) ? 1 : 0);
  uart0.print(TXT(" P="));    uart0.print(g_pidP, 1);
  uart0.print(TXT(" I="));    uart0.print(g_pidI, 1);
  uart0.print(TXT(" D="));    uart0.print(g_pidD, 1);
  uart0.print(TXT(" ADC="));  uart0.print(g_adcRaw);
  uart0.print(TXT(" T="));    uart0.println(now);
}

// Microchip Data Stream Protocol: fixed frame, little-endian, start/end complements.
// No output occurs from an ISR, so text replies/events cannot split a binary frame.
static void dvWrite32(uint32_t value) {
  for (uint8_t i=0; i<4; ++i) {
    uart0.write((uint8_t)value);
    value >>= 8;
  }
}
static void dvWriteFloat(float value) {
  static_assert(sizeof(float)==4, "Data Streamer requires binary32");
  uint32_t bits;
  memcpy(&bits, &value, sizeof(bits));
  dvWrite32(bits);
}
static void reportDvFrame(uint32_t now) {
  uart0.write(0x03);
  dvWriteFloat(g_tempC);
  dvWriteFloat(g_activeSp);
  dvWriteFloat(g_cmdOut1);
  dvWriteFloat(g_cmdOut2);
  dvWriteFloat((float)g_physOut1 / 10.0f);
  dvWriteFloat((float)g_physOut2 / 10.0f);
  dvWriteFloat(g_pidP);
  dvWriteFloat(g_pidI);
  dvWriteFloat(g_pidD);
  dvWrite32(now);
  uart0.write((uint8_t)g_adcRaw);
  uart0.write((uint8_t)(g_adcRaw >> 8));
  uart0.write((uint8_t)g_runEn);
  uart0.write((uint8_t)(g_ch1.blocked || g_ch2.blocked));
  uart0.write((uint8_t)g_fault);
  uart0.write((uint8_t)g_cfg.sensorSrc);
  uart0.write(0xFC);
}
static void reportDiag() {
  readInternalDiagnostics();
  readRtcReal();
  uart0.print(TXT("DIAG VCC="));     uart0.print(g_vccMv);
  uart0.print(TXT("mV MCUT="));      uart0.print(g_mcuTempC, 1);
  uart0.print(TXT("C ADC8="));       uart0.print(g_adc8Raw);
  uart0.print(TXT(" ADC1="));        uart0.print(g_adcRaw);
  uart0.print(TXT(" B="));           uart0.print(g_cfg.ntcBeta, 0);
  uart0.print(TXT(" R0="));          uart0.print(g_cfg.ntcR0, 0);
  uart0.print(TXT(" KP="));          uart0.print(g_cfg.kp, 2);
  uart0.print(TXT(" KI="));          uart0.print(g_cfg.ki, 3);
  uart0.print(TXT(" KD="));          uart0.print(g_cfg.kd, 2);
  uart0.print(TXT(" TS="));          uart0.print(g_cfg.tsMs);
  uart0.print(TXT(" WIN="));         uart0.print(g_cfg.slowWinS);
  uart0.print(TXT(" DEL="));         uart0.print(g_cfg.startDelayS);
  uart0.write('/');                uart0.print(g_cfg.minOffS);
  uart0.write('/');                uart0.print(g_cfg.minOnS);
  uart0.write('/');                uart0.print(g_cfg.interlockS);
  uart0.print(TXT(" RTC="));
  if (g_rtcStatus == RTC_OK) {
    print2d(g_rtcTime.hour); uart0.write(':'); print2d(g_rtcTime.minute); uart0.write(':'); print2d(g_rtcTime.second);
  } else {
    uart0.print((g_rtcStatus == RTC_HALTED) ? TXT("HALTED") : TXT("ABSENT"));
  }
  uart0.print(TXT(" STEPS="));       uart0.println(g_loopSteps);
}

static void reportRegs() {
  uint8_t s = SREG; cli();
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

  uart0.print(TXT("REGS MCUSR=")); printHex2(g_mcusrBoot);
  uart0.print(TXT(" PRR0="));      printHex2(prr0);
  uart0.print(TXT(" PRR1="));      printHex2(prr1);
  uart0.print(TXT(" DIDR0="));     printHex2(didr0);
  uart0.print(TXT(" ACSR="));      printHex2(acsr);
  uart0.print(TXT(" WDT="));       printHex2(wdtcsr);
  uart0.print(TXT(" | T1:"));      printHex2(t1a); uart0.write('/'); printHex2(t1b);
  uart0.print(TXT(" ICR="));       uart0.print(icr1);
  uart0.print(TXT(" A="));         uart0.print(o1a);
  uart0.print(TXT(" B="));         uart0.print(o1b);
  uart0.print(TXT(" M="));         printHex2(tim1);
  uart0.print(TXT(" | T2:"));      printHex2(t2a); uart0.write('/'); printHex2(t2b);
  uart0.print(TXT(" O="));         uart0.print(ocr2);
  uart0.print(TXT(" M="));         printHex2(tim2);
  uart0.print(TXT(" | T3:"));      printHex2(t3b); uart0.write('/'); printHex4(o3a); uart0.write('/'); printHex2(tim3);
  uart0.print(TXT(" | T4:"));      printHex2(t4b); uart0.write('/'); printHex4(o4a); uart0.write('/'); printHex2(tim4);
  uart0.println();
}

// ===================== Парсер команд THERM/1 =====================
static bool parseU32(const char *s, uint32_t mn, uint32_t mx, uint32_t &out) {
  if (!s || !*s) return false;
  uint32_t v = 0;
  for (const char *p = s; *p; ++p) {
    if (*p < '0' || *p > '9') return false;
    const uint8_t digit=(uint8_t)(*p-'0');
    if (v>UINT32_MAX/10U || (v==UINT32_MAX/10U && digit>UINT32_MAX%10U)) return false;
    v = v * 10UL + digit;
    if (v > mx) return false;
  }
  if (v < mn) return false;
  out = v;
  return true;
}

static bool parseFloatRange(const char *s, float mn, float mx, float &out) {
  if (!s || !*s) return false;
  const char *p = s;
  bool neg = false;
  if (*p == '-') { neg = true; p++; }
  else if (*p == '+') { p++; }
  if (!*p) return false;

  uint32_t intPart = 0;
  uint32_t fracPart = 0;
  uint32_t fracDiv = 1;
  bool hasDigit = false;
  bool seenDot = false;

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
  out = v;
  return true;
}

static void handleButtonPress() {
  g_btnCount++;
  chirpOptional(50);
  if (g_fault != FLT_NONE) {
    g_fault = FLT_NONE;
    g_simFault = 0;
    g_runawayArm = false;
    uart0.print(TXT("EV BTN_ACK T=")); uart0.println(readMsAtomic());
  } else {
    g_runEn = !g_runEn;
    if (g_runEn) {
      g_runStartMs = readMsAtomic();
      g_pidInit = false;
    }
    uart0.print(TXT("EV BTN_RUN ")); uart0.print(g_runEn ? 1 : 0);
    uart0.print(TXT(" T=")); uart0.println(readMsAtomic());
  }
  driveOutputsFromCmd(readMsAtomic());
  reportState();
}

static void handleCommand(char *line) {
  char *cmd = strtok(line, " ");
  if (!cmd) return;

  if (!strcmp(cmd, "ID")) {
    uart0.println(TXT("ID NANO-P03-AS 0.2 THERM/1 ATmega328PB 16000000"));
  } else if (!strcmp(cmd, "HELP")) {
    uart0.println(TXT("THERM/1 ID HELP GET DIAG REGS RUN BTN ACK"));
    uart0.println(TXT("TOPOLOGY OUTTYPE CTRL SP HYST DEADBAND BOOST PID PIDOPT DELAY MAN"));
    uart0.println(TXT("AUTOTUNE PROG RAMPSTEP SENSOR PLANT SIM LIMITS NTC RTC EEPROM"));
    uart0.println(TXT("STREAM DVSTREAM BEEP WDTFS"));
    uart0.println(TXT("STREAM/DVSTREAM 0 or 100..5000 ms; positive selects format"));
  } else if (!strcmp(cmd, "GET")) {
    reportState();
  } else if (!strcmp(cmd, "DIAG")) {
    reportDiag();
  } else if (!strcmp(cmd, "REGS")) {
    reportRegs();
  } else if (!strcmp(cmd, "RUN")) {
    uint32_t v = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 1, v) || strtok(nullptr, " ")) { uart0.println(TXT("ERR RANGE_0_1")); return; }
    g_runEn = (v != 0);
    if (g_runEn) { g_runStartMs = readMsAtomic(); g_pidInit = false; }
    else { g_atActive = false; }
    driveOutputsFromCmd(readMsAtomic());
    reportState();
  } else if (!strcmp(cmd, "BTN")) {
    handleButtonPress();
  } else if (!strcmp(cmd, "ACK")) {
    g_fault = FLT_NONE;
    g_simFault = 0;
    g_runawayArm = false;
    uart0.println(TXT("OK ACK"));
    reportState();
  } else if (!strcmp(cmd, "TOPOLOGY")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { uart0.println(TXT("ERR FORMAT")); return; }
    if (!strcmp(a, "1H"))       g_cfg.topology = TOP_1H;
    else if (!strcmp(a, "1C"))  g_cfg.topology = TOP_1C;
    else if (!strcmp(a, "2HC")) g_cfg.topology = TOP_2HC;
    else if (!strcmp(a, "2ST")) g_cfg.topology = TOP_2ST;
    else { uart0.println(TXT("ERR TOPOLOGY")); return; }
    applyHardwareOutputs(0, 0);
    g_cmdOut1 = g_cmdOut2 = 0.0f;
    g_pidI = 0.0f; g_pidInit = false;
    reportState();
  } else if (!strcmp(cmd, "OUTTYPE")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { uart0.println(TXT("ERR FORMAT")); return; }
    if (!strcmp(a, "PWM"))        g_cfg.outType = OUT_PWM;
    else if (!strcmp(a, "SLOW"))  g_cfg.outType = OUT_SLOW;
    else if (!strcmp(a, "RELAY")) g_cfg.outType = OUT_RELAY;
    else { uart0.println(TXT("ERR OUTTYPE")); return; }
    driveOutputsFromCmd(readMsAtomic());
    reportState();
  } else if (!strcmp(cmd, "CTRL")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { uart0.println(TXT("ERR FORMAT")); return; }
    if (!strcmp(a, "ONOFF"))       { g_cfg.ctrlMode = CTRL_ONOFF; g_atActive = false; }
    else if (!strcmp(a, "PID"))    { g_cfg.ctrlMode = CTRL_PID;   g_atActive = false; g_pidInit = false; }
    else if (!strcmp(a, "MANUAL")) { g_cfg.ctrlMode = CTRL_MANUAL; g_atActive = false; }
    else { uart0.println(TXT("ERR CTRL")); return; }
    reportState();
  } else if (!strcmp(cmd, "SP")) {
    float v = 0.0f;
    if (!parseFloatRange(strtok(nullptr, " "), -45.0f, 150.0f, v) || strtok(nullptr, " ")) { uart0.println(TXT("ERR RANGE")); return; }
    g_cfg.spC = v;
    if (g_cfg.progMode == PROG_OFF) g_activeSp = v;
    reportState();
  } else if (!strcmp(cmd, "HYST")) {
    float lo = 0, hi = 0;
    if (!parseFloatRange(strtok(nullptr, " "), 0.1f, 20.0f, lo) ||
        !parseFloatRange(strtok(nullptr, " "), 0.1f, 20.0f, hi) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR HYST")); return;
    }
    g_cfg.hystLo = lo; g_cfg.hystHi = hi;
    uart0.println(TXT("OK HYST"));
  } else if (!strcmp(cmd, "DEADBAND")) {
    float v = 0;
    if (!parseFloatRange(strtok(nullptr, " "), 0.0f, 20.0f, v) || strtok(nullptr, " ")) { uart0.println(TXT("ERR RANGE")); return; }
    g_cfg.deadband = v;
    uart0.println(TXT("OK DEADBAND"));
  } else if (!strcmp(cmd, "BOOST")) {
    float v = 0;
    if (!parseFloatRange(strtok(nullptr, " "), 0.5f, 50.0f, v) || strtok(nullptr, " ")) { uart0.println(TXT("ERR RANGE")); return; }
    g_cfg.boostDelta = v;
    uart0.println(TXT("OK BOOST"));
  } else if (!strcmp(cmd, "PID")) {
    float kp, ki, kd;
    if (!parseFloatRange(strtok(nullptr, " "), 0.0f, 500.0f, kp) ||
        !parseFloatRange(strtok(nullptr, " "), 0.0f, 100.0f, ki) ||
        !parseFloatRange(strtok(nullptr, " "), 0.0f, 500.0f, kd) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR PID")); return;
    }
    g_cfg.kp = kp; g_cfg.ki = ki; g_cfg.kd = kd;
    if (ki == 0.0f) g_pidI = 0.0f;
    uart0.println(TXT("OK PID"));
  } else if (!strcmp(cmd, "PIDOPT")) {
    uint32_t ts, win, minp; float da;
    if (!parseU32(strtok(nullptr, " "), 100, 2000, ts) ||
        !parseFloatRange(strtok(nullptr, " "), 0.05f, 1.0f, da) ||
        !parseU32(strtok(nullptr, " "), 1, 30, win) ||
        !parseU32(strtok(nullptr, " "), 50, 2000, minp) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR PIDOPT")); return;
    }
    g_cfg.tsMs = (uint16_t)ts; g_cfg.dAlpha = da; g_cfg.slowWinS = (uint16_t)win; g_cfg.minPulseMs = (uint16_t)minp;
    configureTimer3Ts(g_cfg.tsMs);
    uart0.println(TXT("OK PIDOPT"));
  } else if (!strcmp(cmd, "DELAY")) {
    uint32_t sd, moff, mon, ilk;
    if (!parseU32(strtok(nullptr, " "), 0, 600, sd) ||
        !parseU32(strtok(nullptr, " "), 0, 600, moff) ||
        !parseU32(strtok(nullptr, " "), 0, 600, mon) ||
        !parseU32(strtok(nullptr, " "), 0, 60, ilk) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR DELAY")); return;
    }
    g_cfg.startDelayS = (uint16_t)sd; g_cfg.minOffS = (uint16_t)moff;
    g_cfg.minOnS = (uint16_t)mon;     g_cfg.interlockS = (uint16_t)ilk;
    uart0.println(TXT("OK DELAY"));
  } else if (!strcmp(cmd, "MAN")) {
    float o1, o2;
    if (!parseFloatRange(strtok(nullptr, " "), 0.0f, 100.0f, o1) ||
        !parseFloatRange(strtok(nullptr, " "), 0.0f, 100.0f, o2) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR MAN")); return;
    }
    g_manOut1 = o1; g_manOut2 = o2;
    if (g_cfg.ctrlMode == CTRL_MANUAL) {
      g_cmdOut1 = o1; g_cmdOut2 = o2;
      driveOutputsFromCmd(readMsAtomic());
    }
    reportState();
  } else if (!strcmp(cmd, "SENSOR")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { uart0.println(TXT("ERR FORMAT")); return; }
    if (!strcmp(a, "NTC"))        { g_cfg.sensorSrc = SRC_NTC;   g_emaInit = false; }
    else if (!strcmp(a, "PLANT")) { g_cfg.sensorSrc = SRC_PLANT; resetPlant(); g_tempC = g_plantT2; }
    else if (!strcmp(a, "SIM"))   { g_cfg.sensorSrc = SRC_SIM;   g_tempC = g_simTempC; }
    else { uart0.println(TXT("ERR SENSOR")); return; }
    g_pidInit = false;
    reportState();
  } else if (!strcmp(cmd, "PLANT")) {
    float amb, tau, gh, gc;
    if (!parseFloatRange(strtok(nullptr, " "), -40.0f, 60.0f, amb) ||
        !parseFloatRange(strtok(nullptr, " "), 2.0f, 300.0f, tau) ||
        !parseFloatRange(strtok(nullptr, " "), 0.1f, 3.0f, gh) ||
        !parseFloatRange(strtok(nullptr, " "), 0.05f, 2.0f, gc) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR PLANT")); return;
    }
    g_cfg.plantAmb = amb; g_cfg.plantTau = tau; g_cfg.plantGainH = gh; g_cfg.plantGainC = gc;
    resetPlant();
    uart0.println(TXT("OK PLANT"));
  } else if (!strcmp(cmd, "SIM")) {
    char *sub = strtok(nullptr, " ");
    char *val = strtok(nullptr, " ");
    if (!sub || !val || strtok(nullptr, " ")) { uart0.println(TXT("ERR SIM")); return; }
    if (!strcmp(sub, "TEMP")) {
      float t = 0;
      if (!parseFloatRange(val, -60.0f, 200.0f, t)) { uart0.println(TXT("ERR RANGE")); return; }
      g_simTempC = t;
      if (g_cfg.sensorSrc == SRC_SIM) g_tempC = t;
      reportState();
    } else if (!strcmp(sub, "FAULT")) {
      if (!strcmp(val, "NONE"))       g_simFault = 0;
      else if (!strcmp(val, "OPEN"))  g_simFault = 1;
      else if (!strcmp(val, "SHORT")) g_simFault = 2;
      else { uart0.println(TXT("ERR SIM_FAULT")); return; }
      uart0.println(TXT("OK SIM_FAULT"));
    } else {
      uart0.println(TXT("ERR SIM"));
    }
  } else if (!strcmp(cmd, "LIMITS")) {
    float tmin, tmax, rdc; uint32_t rs;
    if (!parseFloatRange(strtok(nullptr, " "), -60.0f, 50.0f, tmin) ||
        !parseFloatRange(strtok(nullptr, " "), 10.0f, 200.0f, tmax) || tmin >= tmax ||
        !parseU32(strtok(nullptr, " "), 0, 3600, rs) ||
        !parseFloatRange(strtok(nullptr, " "), 0.1f, 20.0f, rdc) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR LIMITS")); return;
    }
    g_cfg.tMinC = tmin; g_cfg.tMaxC = tmax; g_cfg.runawayS = (uint16_t)rs; g_cfg.runawayDc = rdc;
    uart0.println(TXT("OK LIMITS"));
  } else if (!strcmp(cmd, "NTC")) {
    float b, r0, rser, off;
    if (!parseFloatRange(strtok(nullptr, " "), 2000.0f, 6000.0f, b) ||
        !parseFloatRange(strtok(nullptr, " "), 1000.0f, 200000.0f, r0) ||
        !parseFloatRange(strtok(nullptr, " "), 1000.0f, 200000.0f, rser) ||
        !parseFloatRange(strtok(nullptr, " "), -20.0f, 20.0f, off) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR NTC")); return;
    }
    g_cfg.ntcBeta = b; g_cfg.ntcR0 = r0; g_cfg.ntcRser = rser; g_cfg.ntcOffset = off;
    uart0.println(TXT("OK NTC"));
  } else if (!strcmp(cmd, "AUTOTUNE")) {
    char *sub = strtok(nullptr, " ");
    if (!sub) { uart0.println(TXT("ERR ATUNE")); return; }
    if (!strcmp(sub, "START")) {
      char *sa = strtok(nullptr, " ");
      char *sh = strtok(nullptr, " ");
      float amp = 80.0f, hy = 0.5f;
      if (sa && !parseFloatRange(sa, 20.0f, 100.0f, amp)) { uart0.println(TXT("ERR ATUNE_AMP")); return; }
      if (sh && !parseFloatRange(sh, 0.1f, 5.0f, hy))     { uart0.println(TXT("ERR ATUNE_HYST")); return; }
      startAutotune(amp, hy);
    } else if (!strcmp(sub, "STOP")) {
      g_atActive = false;
      g_cfg.ctrlMode = CTRL_PID;
      uart0.println(TXT("OK ATUNE_STOP"));
    } else if (!strcmp(sub, "APPLY")) {
      if (!g_atHasResult) { uart0.println(TXT("ERR NO_ATUNE")); return; }
      char *rule = strtok(nullptr, " ");
      if (rule && !strcmp(rule, "ZN")) {
        g_cfg.kp = g_atZnKp; g_cfg.ki = g_atZnKi; g_cfg.kd = g_atZnKd;
      } else {
        g_cfg.kp = g_atTlKp; g_cfg.ki = g_atTlKi; g_cfg.kd = g_atTlKd;
      }
      uart0.print(TXT("OK ATUNE_APPLY KP=")); uart0.print(g_cfg.kp, 2);
      uart0.print(TXT(" KI=")); uart0.print(g_cfg.ki, 3);
      uart0.print(TXT(" KD=")); uart0.println(g_cfg.kd, 2);
    } else {
      uart0.println(TXT("ERR ATUNE"));
    }
  } else if (!strcmp(cmd, "PROG")) {
    char *sub = strtok(nullptr, " ");
    if (!sub) { uart0.println(TXT("ERR PROG")); return; }
    if (!strcmp(sub, "OFF")) {
      g_cfg.progMode = PROG_OFF;
      g_activeSp = g_cfg.spC;
      reportState();
    } else if (!strcmp(sub, "SOAK")) {
      float sp, band; uint32_t sec;
      if (!parseFloatRange(strtok(nullptr, " "), -45.0f, 150.0f, sp) ||
          !parseU32(strtok(nullptr, " "), 1, 36000, sec) ||
          !parseFloatRange(strtok(nullptr, " "), 0.1f, 10.0f, band) || strtok(nullptr, " ")) {
        uart0.println(TXT("ERR SOAK")); return;
      }
      g_cfg.soakSp = sp; g_cfg.soakSec = (uint16_t)sec; g_cfg.soakBand = band;
      g_cfg.progMode = PROG_SOAK;
      g_soakInBand = false;
      g_soakRemainMs = sec * 1000UL;
      g_activeSp = sp;
      g_runEn = true;
      reportState();
    } else if (!strcmp(sub, "RAMP")) {
      g_cfg.progMode = PROG_RAMP;
      g_rampIdx = 0;
      g_rampHolding = false;
      g_rampDone = false;
      g_activeSp = g_tempC;
      g_runEn = true;
      reportState();
    } else if (!strcmp(sub, "SCHED")) {
      uint32_t hd, hn; float spd, spn;
      if (!parseU32(strtok(nullptr, " "), 0, 23, hd) ||
          !parseU32(strtok(nullptr, " "), 0, 23, hn) ||
          !parseFloatRange(strtok(nullptr, " "), -45.0f, 150.0f, spd) ||
          !parseFloatRange(strtok(nullptr, " "), -45.0f, 150.0f, spn) || strtok(nullptr, " ")) {
        uart0.println(TXT("ERR SCHED")); return;
      }
      g_cfg.schedDayH = (uint8_t)hd; g_cfg.schedNightH = (uint8_t)hn;
      g_cfg.schedDaySp = spd;        g_cfg.schedNightSp = spn;
      g_cfg.progMode = PROG_SCHED;
      readRtcReal();
      reportState();
    } else {
      uart0.println(TXT("ERR PROG"));
    }
  } else if (!strcmp(cmd, "RAMPSTEP")) {
    uint32_t idx, hold; float tgt, rate;
    if (!parseU32(strtok(nullptr, " "), 0, 3, idx) ||
        !parseFloatRange(strtok(nullptr, " "), -45.0f, 150.0f, tgt) ||
        !parseFloatRange(strtok(nullptr, " "), 0.0f, 600.0f, rate) ||
        !parseU32(strtok(nullptr, " "), 0, 36000, hold) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR RAMPSTEP")); return;
    }
    g_cfg.ramp[idx].targetC  = tgt;
    g_cfg.ramp[idx].rateCMin = rate;
    g_cfg.ramp[idx].holdSec  = (uint16_t)hold;
    uart0.println(TXT("OK RAMPSTEP"));
  } else if (!strcmp(cmd, "RTC")) {
    char *sub = strtok(nullptr, " ");
    if (!sub) { uart0.println(TXT("ERR RTC")); return; }
    if (!strcmp(sub, "GET")) {
      readRtcReal();
      uart0.print(TXT("RTC "));
      if (g_rtcStatus == RTC_ABSENT) uart0.println(TXT("ABSENT"));
      else {
        uart0.print((g_rtcStatus == RTC_HALTED) ? TXT("HALTED ") : TXT("OK "));
        uart0.print(g_rtcTime.year); uart0.write('-'); print2d(g_rtcTime.month); uart0.write('-'); print2d(g_rtcTime.day);
        uart0.write(' '); print2d(g_rtcTime.hour); uart0.write(':'); print2d(g_rtcTime.minute); uart0.write(':'); print2d(g_rtcTime.second);
        uart0.println();
      }
    } else if (!strcmp(sub, "SET")) {
      uint32_t yr, mo, dy, hh, mm, ss;
      if (!parseU32(strtok(nullptr, " "), 2000, 2099, yr) ||
          !parseU32(strtok(nullptr, " "), 1, 12, mo) ||
          !parseU32(strtok(nullptr, " "), 1, 31, dy) ||
          !parseU32(strtok(nullptr, " "), 0, 23, hh) ||
          !parseU32(strtok(nullptr, " "), 0, 59, mm) ||
          !parseU32(strtok(nullptr, " "), 0, 59, ss) || strtok(nullptr, " ")) {
        uart0.println(TXT("ERR RTC_SET")); return;
      }
      if (!writeRtcTime((uint16_t)yr, (uint8_t)mo, (uint8_t)dy, (uint8_t)hh, (uint8_t)mm, (uint8_t)ss)) {
        uart0.println(TXT("ERR RTC_IO")); return;
      }
      uart0.println(TXT("OK RTC_SET"));
    } else {
      uart0.println(TXT("ERR RTC"));
    }
  } else if (!strcmp(cmd, "EEPROM")) {
    char *sub = strtok(nullptr, " ");
    if (!sub || strtok(nullptr, " ")) { uart0.println(TXT("ERR EEPROM")); return; }
    if (!strcmp(sub, "SAVE")) {
      saveConfigEeprom();
      uart0.println(TXT("OK EEPROM_SAVE"));
    } else if (!strcmp(sub, "LOAD")) {
      if (loadConfigEeprom()) {
        applyHardwareOutputs(0, 0);
        g_cmdOut1 = g_cmdOut2 = 0.0f;
        configureTimer3Ts(g_cfg.tsMs);
        g_activeSp = g_cfg.spC;
        g_atActive = false;
        g_pidInit = false;
        if (g_cfg.wdtFsEn) startWdtReset2s(); else stopWdt();
        uart0.println(TXT("OK EEPROM_LOAD"));
      } else {
        uart0.println(TXT("ERR EEPROM_CRC"));
      }
    } else if (!strcmp(sub, "DEFAULTS")) {
      loadDefaultConfig();
      applyHardwareOutputs(0, 0);
      g_cmdOut1 = g_cmdOut2 = 0.0f;
      configureTimer3Ts(g_cfg.tsMs);
      g_activeSp = g_cfg.spC;
      g_atActive = false;
      g_pidInit = false;
      if (g_cfg.wdtFsEn) startWdtReset2s(); else stopWdt();
      uart0.println(TXT("OK DEFAULTS"));
    } else {
      uart0.println(TXT("ERR EEPROM"));
    }
  } else if (!strcmp(cmd, "STREAM")) {
    uint32_t ms = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 5000, ms) || strtok(nullptr, " ")) { uart0.println(TXT("ERR STREAM")); return; }
    if (ms > 0 && ms < 100) ms = 100;
    g_streamMs = (uint16_t)ms;
    if (ms > 0) g_dvStreamMs = 0;
    uart0.print(TXT("OK STREAM ")); uart0.println(g_streamMs);
  } else if (!strcmp(cmd, "DVSTREAM")) {
    uint32_t ms = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 5000, ms) ||
        (ms > 0 && ms < 100) || strtok(nullptr, " ")) {
      uart0.println(TXT("ERR DVSTREAM")); return;
    }
    g_dvStreamMs = (uint16_t)ms;
    if (ms > 0) {
      g_streamMs = 0;
      g_lastStreamMs = readMsAtomic();
    }
    uart0.print(TXT("OK DVSTREAM ")); uart0.println(g_dvStreamMs);
  } else if (!strcmp(cmd, "BEEP")) {
    uint32_t en = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 1, en) || strtok(nullptr, " ")) { uart0.println(TXT("ERR RANGE_0_1")); return; }
    g_cfg.beepEn = (uint8_t)en;
    if (g_cfg.beepEn) chirpOptional(50);
    uart0.print(TXT("OK BEEP ")); uart0.println(en);
  } else if (!strcmp(cmd, "WDTFS")) {
    uint32_t en = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 1, en) || strtok(nullptr, " ")) { uart0.println(TXT("ERR RANGE_0_1")); return; }
    g_cfg.wdtFsEn = (uint8_t)en;
    if (g_cfg.wdtFsEn) startWdtReset2s(); else stopWdt();
    uart0.print(TXT("OK WDTFS ")); uart0.println(en);
  } else {
    uart0.println(TXT("ERR COMMAND"));
  }
}

static void pollSerial() {
  // At most one command and at most 128 input bytes per main-loop iteration.
  for (uint8_t budget=128; budget; --budget) {
    if (uart0.takeRxFault()) {
      g_rxLen=0; g_rxOverflow=true;
      uart0.println(TXT("ERR RX_OVERFLOW"));
    }
    const int ch=uart0.read();
    if (ch<0) break;
    if (ch=='\r' || ch=='\0') continue;
    if (ch=='\n') {
      if (uart0.takeRxFault() || g_rxOverflow) {
        g_rxOverflow=false; g_rxLen=0;
        uart0.println(TXT("ERR LONG_LINE"));
      } else if (g_rxLen) {
        g_rxBuf[g_rxLen]='\0'; g_rxLen=0;
        handleCommand(g_rxBuf);
      }
      break;
    }
    if (g_rxOverflow) continue;
    if (g_rxLen<sizeof(g_rxBuf)-1) g_rxBuf[g_rxLen++]=(char)ch;
    else g_rxOverflow=true;
  }
}

// reset.S saves these before C++ runtime initialization.
extern "C" {
  volatile uint8_t g_urbootR2 __attribute__((section(".noinit"), used, externally_visible));
  volatile uint8_t g_rawMcusr __attribute__((section(".noinit"), used, externally_visible));
}

static void firmwareInit() {
  cli();
  stopWdt();
  g_mcusrBoot = g_rawMcusr ? g_rawMcusr : (uint8_t)(g_urbootR2 & 0x0F);

  // Безопасная инициализация выходов (нагреватель, охладитель, зуммер выключены сразу!)
  PORTD &= (uint8_t)~MASK_BEEP;
  DDRD  |= MASK_BEEP;
  DDRD  &= (uint8_t)~MASK_BTN;
  PORTD &= (uint8_t)~MASK_BTN;

  PORTB &= (uint8_t)~(MASK_STAT | MASK_OUT1 | MASK_OUT2 | MASK_LED_L);
  DDRB  |= (MASK_STAT | MASK_OUT1 | MASK_OUT2 | MASK_LED_L);

  // Паркуем свободные выводы PORTE (ATmega328PB)
#ifdef DDRE
  DDRE &= (uint8_t)~0x0F;
#if NANO_328PB_PORTE_BROKEN_OUT
  PORTE |= 0x0F;
#else
  PORTE = (uint8_t)((PORTE & ~0x03) | 0x0C);
#endif
#endif

  // Отключаем цифровой входной буфер на A1 (делитель NTC RN1/R17) и компаратор
  DIDR0 |= _BV(ADC1D);
  ACSR   = _BV(ACD);
  _delay_us(10); // ждём завершения синхронизатора ACO после отключения компаратора
  ACSR   = _BV(ACD) | _BV(ACI);
  configurePowerReduction();

  loadDefaultConfig();
  (void)loadConfigEeprom(); // если в EEPROM валидная запись с CRC8 — загружаем её
  g_activeSp = g_cfg.spC;
  resetPlant();

  uart0.begin();
  twi0Init();

  // Прерывание INT0 по спаду на D2 (SW1)
  EICRA = (uint8_t)((EICRA & ~(_BV(ISC01) | _BV(ISC00))) | _BV(ISC01));
  EIFR  = _BV(INTF0);
  EIMSK |= _BV(INT0);

  // Запускаем все 4 таймера ATmega328PB: Timer1 (PWM), Timer2 (1 мс), Timer3 (Ts), Timer4 (SLOW_PWM)
  initTimer1Pwm();
  initTimer2_1ms();
  configureTimer3Ts(g_cfg.tsMs);
  initTimer4SlowPwm();
  sei(); // Arduino used to enable global interrupts before setup().

  g_runStartMs = readMsAtomic();
  readInternalDiagnostics();
  readRtcReal();

  if (g_cfg.wdtFsEn) {
    startWdtReset2s();
  }

  uart0.println(TXT("THERM/1"));
  reportState();
  reportRegs();
}

static void firmwarePoll() {
  wdt_reset();
  pollSerial();

  // Обработка нажатий физической кнопки SW1
  while (true) {
    uint8_t cnt = 0;
    uint8_t s = SREG; cli();
    if (g_btnPending > 0) { cnt = 1; g_btnPending--; }
    SREG = s;
    if (!cnt) break;
    handleButtonPress();
  }

  uint32_t now = readMsAtomic();

  // Тик контура регулирования от 16-битного Timer3 (ATmega328PB)
  uint8_t pending;
  uint8_t s = SREG; cli();
  pending = g_pidPending;
  g_pidPending = 0;
  SREG = s;

  if (pending) {
    if (pending > 1) {
      g_soakInBand = false;
      g_pidInit = false;
      uart0.println(TXT("EV CONTROL_GAP"));
    }
    stepControlLoop(now);
  } else if (g_cfg.outType == OUT_SLOW) {
    // В SLOW_PWM обновляем выходы по 10-мс сетке Timer4 между шагами PID
    driveOutputsFromCmd(now);
  }

  updateStatusLed(now);

  // Потоковая телеметрия для графиков в GUI
  if (g_streamMs > 0 && ((uint32_t)(now - g_lastStreamMs) >= g_streamMs)) {
    g_lastStreamMs = now;
    reportState();
  } else if (g_dvStreamMs > 0 && ((uint32_t)(now - g_lastStreamMs) >= g_dvStreamMs)) {
    g_lastStreamMs = now;
    reportDvFrame(now);
  }
}

#ifndef P03_HOST_TEST
int main() {
  firmwareInit();
  for (;;) firmwarePoll();
}
#endif
