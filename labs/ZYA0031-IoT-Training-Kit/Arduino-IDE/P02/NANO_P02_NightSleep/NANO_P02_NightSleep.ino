/*
 * Автор: А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196
 * Работа: NANO-P02 (протокол NIGHT/1, v0.6) — Ночной энергосберегающий светофор
 * Платформа: ZYA0031 IoT Training Kit + Nano ATmega328PB (MiniCore, 16 MHz)
 *
 * Задействованные подсистемы ATmega328PB:
 *   1. Sleep Modes (SMCR: SLEEP_MODE_PWR_DOWN и SLEEP_MODE_IDLE) + PRR0 / PRR1.
 *   2. Watchdog Timer (WDT, 128 кГц RC, прерывание WDIE без сброса):
 *        - Последовательность WDCE+WDE -> WDTCSR выполнена в 2 инструкции sts
 *          (2 такта < 4 тактов), защищена от переупорядочивания -Os / -flto.
 *        - В SLEEP PWRDOWN: WDT будит МК каждые 500 мс на ~15 мкс для ровного
 *          меандра 50% жёлтого LED3; раз в 2 с опрашиваются RG1 + DS1307Z.
 *        - В SLEEP IDLE: Timer1 CTC Toggle (COM1A0=1, /256, OCR1A=31249) аппаратно
 *          мигает жёлтым на D9 (OC1A) ровно 500/500 мс при TIMSK1=0 и TIMSK0=0.
 *   3. PCINT2: PD2 (PCINT18 = SW1) и PD0 (PCINT16 = UART RX только в PWR_DOWN).
 *   4. ADC0 (A0 <- JP14-1, фоторезистор RG1 10K5516) с гистерезисом DARK/LIGHT,
 *      отключением цифрового буфера DIDR0 (ADC0D) и питанием PRADC.
 *   5. I2C / TWI0 (A4/A5 <-> JP23-3/JP23-2, часы DS1307Z @ 0x68) с таймаутом.
 *   6. Чистые переходы на границе полного цикла:
 *        - Ни DAY_AUTO -> NIGHT_SLEEP, ни WAKE_AUTO -> NIGHT_SLEEP не обрывают
 *          текущую фазу (зелёный/жёлтый/красный); переход выполняется строго после
 *          завершения RED_YELLOW без ложной вспышки следующего зелёного.
 *   7. Политика по умолчанию: AND (ночь = темно по RG1 И ночное окно по DS1307Z;
 *      если DS1307Z отсутствует/остановлен — автоматический fallback на RG1).
 *
 * Карта перемычек ZYA0031:
 *   JP1-1  (SW1, активный LOW, R3=10K)   -> D2 (PD2 / INT0 / PCINT18)
 *   JP12-1 (LED2 зелёный, R6=330R)       -> D4 (PD4)
 *   JP12-2 (LED3 жёлтый,  R9=330R)       -> D9 (PB1 / OC1A)
 *   JP12-3 (LED4 красный, R12=330R)      -> D8 (PB0)
 *   JP14-1 (RG1 10K5516, 5V->RG1->10K)   -> A0 (PC0 / ADC0)
 *   JP23-3 (DS1307Z SDA, R22=4.7K)       -> A4 (PC4 / SDA0)
 *   JP23-2 (DS1307Z SCL, R24=4.7K)       -> A5 (PC5 / SCL0)
 *   JP7-1  (LS1+LED1 через Q1 SS8050)    -> D3 (PD3, опционально, BEEP 0|1)
 */

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#include <Arduino.h>
#include <Wire.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/sleep.h>
#include <avr/wdt.h>
#include <util/delay.h>
#include <stdint.h>
#include <string.h>

// 1 = плата Nano 328PB с раздельно выведенными PE0/PE1 (паркуем PE0..PE3 INPUT_PULLUP).
// 0 = клон Nano по разводке 328P (PE0=GND, PE1=5V): PE0/PE1 оставляем Hi-Z.
#define NANO_328PB_PORTE_BROKEN_OUT 1

// ===================== Выводы и маски портов =====================
static constexpr uint8_t MASK_BTN   = _BV(PD2); // D2 (SW1, активный LOW)
static constexpr uint8_t MASK_RX    = _BV(PD0); // D0 (UART0 RX, пробуждение в PWRDOWN)
static constexpr uint8_t MASK_BEEP  = _BV(PD3); // D3 (JP7-1, опциональный зуммер)
static constexpr uint8_t MASK_G     = _BV(PD4); // D4 (LED2, зелёный)
static constexpr uint8_t MASK_R     = _BV(PB0); // D8 (LED4, красный)
static constexpr uint8_t MASK_Y     = _BV(PB1); // D9 (LED3, жёлтый / OC1A)
static constexpr uint8_t MASK_LED_L = _BV(PB5); // D13 (бортовой LED L на Nano)

static constexpr uint8_t  DS1307_ADDR         = 0x68;
static constexpr uint32_t DEBOUNCE_PRESS_MS   = 40;
static constexpr uint16_t DEBOUNCE_RELEASE_MS = 50;
static constexpr uint16_t NIGHT_HALF_MS       = 500;
static constexpr uint16_t OCR1A_NIGHT_500MS   = 31249; // 16 МГц / 256 / 2 Гц - 1

// ===================== Типы и перечисления =====================
enum OpMode : uint8_t {
  OP_SMART = 0,   // Автоматический день/ночь по датчику света и часам
  OP_AUTO,        // Принудительно дневной AUTO (без ухода в сон)
  OP_NIGHT,       // Принудительно ночной сон (для демонстрации на светлом столе)
  OP_MANUAL       // Ручной пошаговый режим (Timer1 остановлен)
};

enum RunState : uint8_t {
  RUN_DAY_AUTO = 0,
  RUN_WAKE_AUTO,
  RUN_NIGHT_SLEEP,
  RUN_MANUAL
};

enum SleepType : uint8_t {
  SLP_PWRDOWN = 0, // SLEEP_MODE_PWR_DOWN + WDT 500 мс (ровный меандр ~50%)
  SLP_IDLE         // SLEEP_MODE_IDLE + аппаратный Timer1 OC1A (D9, ровно 500.000 мс)
};

enum NightPolicy : uint8_t {
  POL_AND = 0,     // Ночь если (темно по RG1) И (ночное окно DS1307Z; при отсутствии RTC -> LDR)
  POL_OR,          // Ночь если (темно по RG1) ИЛИ (ночное окно DS1307Z)
  POL_LDR,         // Только фоторезистор RG1
  POL_RTC          // Только часы DS1307Z
};

enum Phase : uint8_t {
  PH_GREEN = 0,
  PH_GREEN_BLINK,
  PH_YELLOW,
  PH_RED,
  PH_RED_YELLOW,
  PH_NIGHT_ON,
  PH_NIGHT_OFF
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

struct EventItem {
  uint8_t  type;   // 0=EV_PHASE, 1=EV_CYCLE
  uint8_t  phase;
  uint8_t  bits;
  uint8_t  a;
  uint8_t  b;
  uint32_t tMs;
};

// ===================== Глобальное состояние =====================
static uint8_t g_mcusrBoot = 0;

static volatile uint32_t g_ms = 0;
static volatile uint8_t  g_relStable = 0;
static volatile bool     g_btnArmed = true;
static volatile uint32_t g_lastPressMs = 0;
static volatile bool     g_btnWakeFlag = false;
static volatile bool     g_uartWakeFlag = false;
static volatile bool     g_wdtFlag = false;
static volatile uint8_t  g_btnPending = 0;
static volatile bool     g_sleepingNow = false;

static volatile OpMode      g_opMode    = OP_SMART;
static volatile RunState    g_runState  = RUN_DAY_AUTO;
static volatile SleepType   g_sleepType = SLP_PWRDOWN;
static volatile NightPolicy g_policy    = POL_AND;
static volatile Phase       g_phase     = PH_GREEN;
static volatile uint8_t     g_bits      = 0x01; // bit2=R, bit1=Y, bit0=G

static uint16_t g_baseMs      = 1000;
static uint8_t  g_ratio[4]    = {4, 2, 2, 1}; // G, Y, R, RY
static bool     g_blinkEn     = true;
static uint8_t  g_blinkPairs  = 3;
static uint16_t g_blinkMs     = 400;
static uint16_t g_ocrBase     = 62499;
static uint16_t g_ocrBlink    = 24999;

static volatile uint8_t g_stepCur            = 0;
static volatile uint8_t g_stepTgt            = 4;
static volatile uint8_t g_wakeCycles         = 2;
static volatile uint8_t g_cyclesDone         = 0;
static volatile bool    g_cyclesJustFinished = false;
static volatile bool    g_nightPending       = false;
static volatile bool    g_nightCycleDone     = false;

// Датчики и симуляция
static uint16_t  g_ldrDarkTh   = 300;
static uint16_t  g_ldrLightTh  = 450;
static uint16_t  g_ldrVal      = 512;
static bool      g_isDark      = false;
static int16_t   g_simLdr      = -1;  // -1 = реальный ADC0

static RtcStatus g_rtcStatus   = RTC_ABSENT;
static RtcTime   g_rtcTime     = {2026, 1, 1, 12, 0, 0};
static uint8_t   g_winStartH   = 22;
static uint8_t   g_winEndH     = 6;
static int8_t    g_simHour     = -1;  // -1 = реальный DS1307Z
static bool      g_rtcNight    = false;
static bool      g_isNight     = false;

static bool      g_beepEn      = false;
static uint16_t  g_uartHoldMs  = 5000;
static uint32_t  g_uartHoldUntil = 0;
static uint32_t  g_lastSensorPollMs = 0;
static uint32_t  g_holdBlinkMs = 0;

// Счётчики телеметрии
static uint32_t  g_wdtCount     = 0;
static uint32_t  g_wakeCount    = 0;
static uint32_t  g_btnCount     = 0;
static uint32_t  g_sleepEntries = 0;

// Кольцевой буфер событий ISR -> loop()
static constexpr uint8_t EV_CAP = 16;
static volatile EventItem g_evBuf[EV_CAP];
static volatile uint8_t   g_evHead = 0, g_evTail = 0;
static volatile uint32_t  g_evDrop = 0;

// Буфер приёма UART0
static char    g_rxBuf[64];
static uint8_t g_rxLen = 0;
static bool    g_rxOverflow = false;

// ===================== Вспомогательные функции =====================
static inline uint16_t calcOcr256(uint16_t ms) {
  uint32_t ticks = (62500UL * ms + 500UL) / 1000UL;
  if (ticks == 0) ticks = 1;
  if (ticks > 65536UL) ticks = 65536UL;
  return (uint16_t)(ticks - 1UL);
}

static inline uint32_t readMsAtomic() {
  uint8_t s = SREG;
  cli();
  uint32_t v = g_ms;
  SREG = s;
  return v;
}

static inline void writeLeds(uint8_t bits) {
  g_bits = bits & 0x07;
  uint8_t pb = PORTB;
  if (bits & 0x04) pb |= MASK_R; else pb &= (uint8_t)~MASK_R;
  if (bits & 0x02) pb |= MASK_Y; else pb &= (uint8_t)~MASK_Y;
  PORTB = pb;
  if (bits & 0x01) PORTD |= MASK_G; else PORTD &= (uint8_t)~MASK_G;
}

static inline uint8_t bitsForPhase(Phase ph, uint8_t step) {
  switch (ph) {
    case PH_GREEN:       return 0x01;
    case PH_GREEN_BLINK: return (step & 1) ? 0x01 : 0x00;
    case PH_YELLOW:      return 0x02;
    case PH_RED:         return 0x04;
    case PH_RED_YELLOW:  return 0x06;
    case PH_NIGHT_ON:    return 0x02;
    case PH_NIGHT_OFF:   return 0x00;
  }
  return 0x00;
}

static const __FlashStringHelper *phaseName(Phase ph) {
  switch (ph) {
    case PH_GREEN:       return F("GREEN");
    case PH_GREEN_BLINK: return F("GREEN_BLINK");
    case PH_YELLOW:      return F("YELLOW");
    case PH_RED:         return F("RED");
    case PH_RED_YELLOW:  return F("RED_YELLOW");
    case PH_NIGHT_ON:    return F("NIGHT_ON");
    case PH_NIGHT_OFF:   return F("NIGHT_OFF");
  }
  return F("UNKNOWN");
}

static const __FlashStringHelper *opModeName(OpMode m) {
  switch (m) {
    case OP_SMART:  return F("SMART");
    case OP_AUTO:   return F("AUTO");
    case OP_NIGHT:  return F("NIGHT");
    case OP_MANUAL: return F("MANUAL");
  }
  return F("?");
}

static const __FlashStringHelper *runStateName(RunState r) {
  switch (r) {
    case RUN_DAY_AUTO:    return F("DAY_AUTO");
    case RUN_WAKE_AUTO:   return F("WAKE_AUTO");
    case RUN_NIGHT_SLEEP: return F("NIGHT_SLEEP");
    case RUN_MANUAL:      return F("MANUAL");
  }
  return F("?");
}

static const __FlashStringHelper *policyName(NightPolicy p) {
  switch (p) {
    case POL_AND: return F("AND");
    case POL_OR:  return F("OR");
    case POL_LDR: return F("LDR");
    case POL_RTC: return F("RTC");
  }
  return F("?");
}

static void pushEventLocked(uint8_t type, uint8_t ph, uint8_t bits, uint8_t a, uint8_t b, uint32_t t) {
  uint8_t next = (uint8_t)((g_evHead + 1) % EV_CAP);
  if (next == g_evTail) {
    g_evDrop++;
    return;
  }
  g_evBuf[g_evHead].type  = type;
  g_evBuf[g_evHead].phase = ph;
  g_evBuf[g_evHead].bits  = bits;
  g_evBuf[g_evHead].a     = a;
  g_evBuf[g_evHead].b     = b;
  g_evBuf[g_evHead].tMs   = t;
  g_evHead = next;
}

static void printBits3(uint8_t b) {
  Serial.write((b & 0x04) ? '1' : '0');
  Serial.write((b & 0x02) ? '1' : '0');
  Serial.write((b & 0x01) ? '1' : '0');
}

static void printHex2(uint8_t v) {
  Serial.print(F("0x"));
  if (v < 0x10) Serial.write('0');
  Serial.print(v, HEX);
}

static void printHex4(uint16_t v) {
  Serial.print(F("0x"));
  if (v < 0x1000) Serial.write('0');
  if (v < 0x0100) Serial.write('0');
  if (v < 0x0010) Serial.write('0');
  Serial.print(v, HEX);
}

static void print2d(uint8_t v) {
  if (v < 10) Serial.write('0');
  Serial.print(v);
}

static void chirpOptional(uint16_t ms = 60) {
  if (!g_beepEn) return;
  PORTD |= MASK_BEEP;
  for (uint16_t i = 0; i < ms; ++i) _delay_ms(1);
  PORTD &= (uint8_t)~MASK_BEEP;
}

// ===================== Таймеры и WDT =====================
static void startTimer2_1ms() {
  uint8_t s = SREG; cli();
  TCCR2A = _BV(WGM21);       // CTC
  TCCR2B = _BV(CS22);        // /64 -> 250 кГц
  OCR2A  = 249;              // 250 тиков = 1.000 мс
  TCNT2  = 0;
  TIFR2  = _BV(OCF2A);
  TIMSK2 = _BV(OCIE2A);
  SREG = s;
}

static void stopTimer2() {
  uint8_t s = SREG; cli();
  TCCR2B = 0;
  TIMSK2 = 0;
  TIFR2  = _BV(OCF2A);
  SREG = s;
}

static void stopTimer1Locked() {
  TCCR1A = 0;
  TCCR1B = 0;
  TIMSK1 = 0;
  TCNT1  = 0;
  TIFR1  = _BV(OCF1A);
}

static void startTimer1AutoPhaseLocked(Phase ph) {
  g_phase   = ph;
  g_stepCur = 0;
  uint16_t ocr = g_ocrBase;
  uint8_t  tgt = 1;
  switch (ph) {
    case PH_GREEN:       tgt = g_ratio[0]; ocr = g_ocrBase;  break;
    case PH_GREEN_BLINK: tgt = (uint8_t)(g_blinkPairs * 2); ocr = g_ocrBlink; break;
    case PH_YELLOW:      tgt = g_ratio[1]; ocr = g_ocrBase;  break;
    case PH_RED:         tgt = g_ratio[2]; ocr = g_ocrBase;  break;
    case PH_RED_YELLOW:  tgt = g_ratio[3]; ocr = g_ocrBase;  break;
    default:             tgt = 1;          ocr = OCR1A_NIGHT_500MS; break;
  }
  g_stepTgt = tgt;
  uint8_t b = bitsForPhase(ph, 0);
  TCCR1A = 0; // OC1A отключён, D9 управляется как GPIO
  writeLeds(b);
  TCCR1B = 0;
  TCNT1  = 0;
  OCR1A  = ocr;
  TIFR1  = _BV(OCF1A);
  TIMSK1 = _BV(OCIE1A);
  TCCR1B = _BV(WGM12) | _BV(CS12); // CTC /256
  pushEventLocked(0, (uint8_t)ph, b, 0, tgt, g_ms);
}

// Чисто аппаратное мигание жёлтым на D9 (OC1A) 500.000/500.000 мс БЕЗ прерываний Timer1
static void startTimer1HardwareYellowBlinkLocked() {
  TCCR1B = 0;
  TIMSK1 = 0;
  TCCR1A = 0;
  writeLeds(0x00); // R=0, G=0, Y=0
  TCNT1  = 0;
  OCR1A  = OCR1A_NIGHT_500MS; // 500.000 мс полупериод -> 1.000 Гц, ровно 50% скважность
  TIFR1  = _BV(OCF1A);
  TCCR1A = _BV(COM1A0); // Toggle OC1A (PB1 / D9) on Compare Match
  // Если аппаратная защёлка OC1A сейчас в 0, переводим её в 1 через FOC1A, чтобы старт был с ON
  if (!(PINB & MASK_Y)) {
    TCCR1C = _BV(FOC1A);
  }
  g_phase = PH_NIGHT_ON;
  g_bits  = 0x02;
  TCCR1B = _BV(WGM12) | _BV(CS12); // CTC /256
}

// Строго 2 такта между WDCE|WDE и новым WDTCSR (требование <= 4 тактов, LTO-безопасно!)
static void startWdtIrq(bool twoSec) {
  uint8_t val = twoSec
      ? (uint8_t)(_BV(WDIF) | _BV(WDIE) | _BV(WDP2) | _BV(WDP1) | _BV(WDP0)) // 2.0 с, только IRQ (WDE=0)
      : (uint8_t)(_BV(WDIF) | _BV(WDIE) | _BV(WDP2) | _BV(WDP0));            // 500 мс, только IRQ (WDE=0)
  uint8_t wdce = (uint8_t)(_BV(WDCE) | _BV(WDE));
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

static void stopWdt() {
  uint8_t wdce = (uint8_t)(_BV(WDCE) | _BV(WDE));
  uint8_t zero = 0;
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

// Отключаем неиспользуемые блоки ATmega328PB через PRR0 / PRR1
static void configurePowerReduction() {
#ifdef PRR0
  #ifdef PRSPI0
  PRR0 |= _BV(PRSPI0);
  #elif defined(PRSPI)
  PRR0 |= _BV(PRSPI);
  #endif
#elif defined(PRR)
  #ifdef PRSPI
  PRR |= _BV(PRSPI);
  #endif
#endif

#ifdef PRR1
  uint8_t m1 = 0;
  #ifdef PRUSART1
  m1 |= _BV(PRUSART1);
  #endif
  #ifdef PRTIM3
  m1 |= _BV(PRTIM3);
  #endif
  #ifdef PRTIM4
  m1 |= _BV(PRTIM4);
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
  PRR1 |= m1;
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

ISR(TIMER1_COMPA_vect) {
  if (g_runState != RUN_DAY_AUTO && g_runState != RUN_WAKE_AUTO) return;

  if (g_phase == PH_GREEN_BLINK) {
    g_stepCur++;
    if (g_stepCur < g_stepTgt) {
      uint8_t b = bitsForPhase(PH_GREEN_BLINK, g_stepCur);
      writeLeds(b);
      pushEventLocked(0, (uint8_t)PH_GREEN_BLINK, b, g_stepCur, g_stepTgt, g_ms);
      return;
    }
    startTimer1AutoPhaseLocked(PH_YELLOW);
    return;
  }

  g_stepCur++;
  if (g_stepCur < g_stepTgt) return;

  Phase nextPh = PH_GREEN;
  switch (g_phase) {
    case PH_GREEN:      nextPh = g_blinkEn ? PH_GREEN_BLINK : PH_YELLOW; break;
    case PH_YELLOW:     nextPh = PH_RED; break;
    case PH_RED:        nextPh = PH_RED_YELLOW; break;
    case PH_RED_YELLOW:
      if (g_runState == RUN_WAKE_AUTO) {
        g_cyclesDone++;
        pushEventLocked(1, (uint8_t)PH_RED_YELLOW, 0x06, g_cyclesDone, g_wakeCycles, g_ms);
        if (g_cyclesDone >= g_wakeCycles) {
          // Останавливаем Timer1 на границе цикла: НЕ зажигаем лишний GREEN!
          stopTimer1Locked();
          g_cyclesJustFinished = true;
          return;
        }
      } else if (g_runState == RUN_DAY_AUTO && g_nightPending) {
        // Текущий дневной цикл честно дошёл до конца RED_YELLOW -> переходим в ночь без обрыва фазы
        stopTimer1Locked();
        g_nightPending   = false;
        g_nightCycleDone = true;
        return;
      }
      nextPh = PH_GREEN;
      break;
    default: nextPh = PH_GREEN; break;
  }
  startTimer1AutoPhaseLocked(nextPh);
}

ISR(WDT_vect) {
  g_wdtFlag = true;
}

ISR(PCINT2_vect) {
  uint8_t p = PIND;
  if (g_sleepingNow) {
    if (!(p & MASK_BTN)) {
      g_btnWakeFlag = true;
      g_btnArmed    = false;
      g_relStable   = 0;
      g_lastPressMs = g_ms;
    } else if (PCMSK2 & MASK_RX) {
      // В PWR_DOWN запуск кварца 16 МГц занимает больше времени, чем 1 байт на 115200 бод:
      // к моменту входа в ISR линия PD0 (RX) уже вернулась в HIGH, поэтому сам факт
      // срабатывания PCINT2 при отпущенной SW1 однозначно указывает на пробуждение по RX.
      g_uartWakeFlag = true;
    }
    return;
  }
  if (!(p & MASK_BTN)) {
    if (g_btnArmed && ((uint32_t)(g_ms - g_lastPressMs) >= DEBOUNCE_PRESS_MS)) {
      g_btnArmed    = false;
      g_relStable   = 0;
      g_lastPressMs = g_ms;
      if (g_btnPending < 8) g_btnPending++;
    }
  }
}

// ===================== Датчик света (ADC0) и часы DS1307Z =====================
static inline void adcPowerOn() {
#ifdef PRR0
  PRR0 &= (uint8_t)~_BV(PRADC);
#elif defined(PRR)
  PRR  &= (uint8_t)~_BV(PRADC);
#endif
}

static inline void adcPowerOff() {
  ADCSRA &= (uint8_t)~_BV(ADEN);
#ifdef PRR0
  PRR0 |= _BV(PRADC);
#elif defined(PRR)
  PRR  |= _BV(PRADC);
#endif
}

static uint16_t readLdrReal() {
  adcPowerOn();
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0); // /128 -> 125 кГц
  ADMUX  = _BV(REFS0); // AVCC (5V), ADC0
  ADCSRA |= _BV(ADSC);
  while (ADCSRA & _BV(ADSC)) {}
  uint32_t acc = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {}
    acc += ADC;
  }
  return (uint16_t)(acc >> 2);
}

static inline uint8_t bcd2dec(uint8_t b) { return (uint8_t)((b >> 4) * 10 + (b & 0x0F)); }
static inline uint8_t dec2bcd(uint8_t d) { return (uint8_t)(((d / 10) << 4) | (d % 10)); }

static void readRtcReal() {
  Wire.beginTransmission(DS1307_ADDR);
  Wire.write((uint8_t)0x00);
  if (Wire.endTransmission() != 0) {
    g_rtcStatus = RTC_ABSENT;
    return;
  }
  if (Wire.requestFrom(DS1307_ADDR, (uint8_t)7) != 7) {
    g_rtcStatus = RTC_ABSENT;
    return;
  }
  uint8_t r0 = Wire.read();
  uint8_t r1 = Wire.read();
  uint8_t r2 = Wire.read();
  (void)Wire.read();
  uint8_t r4 = Wire.read();
  uint8_t r5 = Wire.read();
  uint8_t r6 = Wire.read();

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
  Wire.beginTransmission(DS1307_ADDR);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)(dec2bcd(ss) & 0x7F));
  Wire.write(dec2bcd(mm));
  Wire.write((uint8_t)(dec2bcd(hh) & 0x3F));
  Wire.write((uint8_t)1);
  Wire.write(dec2bcd(dy));
  Wire.write(dec2bcd(mo));
  Wire.write(dec2bcd((uint8_t)(yr % 100)));
  if (Wire.endTransmission() != 0) {
    g_rtcStatus = RTC_ABSENT;
    return false;
  }
  readRtcReal();
  return (g_rtcStatus == RTC_OK);
}

static bool writeRtcSqw(bool enable1Hz) {
  Wire.beginTransmission(DS1307_ADDR);
  Wire.write((uint8_t)0x07);
  Wire.write(enable1Hz ? (uint8_t)0x10 : (uint8_t)0x00);
  return (Wire.endTransmission() == 0);
}

static bool hourInNightWindow(uint8_t h) {
  if (g_winStartH == g_winEndH) return false;
  if (g_winStartH > g_winEndH) return (h >= g_winStartH) || (h < g_winEndH);
  return (h >= g_winStartH) && (h < g_winEndH);
}

static void updateSensorsAndNight() {
  g_ldrVal = (g_simLdr >= 0) ? (uint16_t)g_simLdr : readLdrReal();
  if (g_isDark) {
    if (g_ldrVal >= g_ldrLightTh) g_isDark = false;
  } else {
    if (g_ldrVal <= g_ldrDarkTh)  g_isDark = true;
  }

  bool rtcValid = false;
  if (g_simHour >= 0) {
    rtcValid   = true;
    g_rtcNight = hourInNightWindow((uint8_t)g_simHour);
  } else {
    readRtcReal();
    if (g_rtcStatus == RTC_OK) {
      rtcValid   = true;
      g_rtcNight = hourInNightWindow(g_rtcTime.hour);
    } else {
      g_rtcNight = false;
    }
  }

  switch (g_policy) {
    case POL_AND: g_isNight = rtcValid ? (g_isDark && g_rtcNight) : g_isDark; break;
    case POL_OR:  g_isNight = g_isDark || g_rtcNight; break;
    case POL_LDR: g_isNight = g_isDark;               break;
    case POL_RTC: g_isNight = g_rtcNight;             break;
  }
}

static bool shouldSleepNow() {
  if (g_opMode == OP_NIGHT) return true;
  if (g_opMode == OP_SMART) return g_isNight;
  return false;
}

// ===================== Отчёты UART0 =====================
static void reportState() {
  uint32_t t = readMsAtomic();
  Serial.print(F("STATE "));
  Serial.print(opModeName(g_opMode));
  Serial.write(' ');
  Serial.print(runStateName(g_runState));
  Serial.write(' ');
  Serial.print(phaseName(g_phase));
  Serial.write(' ');
  printBits3(g_bits);
  Serial.print(F(" SLP="));
  Serial.print((g_sleepType == SLP_PWRDOWN) ? F("PWRDOWN") : F("IDLE"));
  Serial.print(F(" POL="));
  Serial.print(policyName(g_policy));
  Serial.print(F(" NIGHT=")); Serial.print(g_isNight ? 1 : 0);
  Serial.print(F(" DARK="));  Serial.print(g_isDark ? 1 : 0);
  Serial.print(F(" RTCN="));  Serial.print(g_rtcNight ? 1 : 0);
  Serial.print(F(" LDR="));   Serial.print(g_ldrVal);
  Serial.print(F(" TH="));    Serial.print(g_ldrDarkTh);
  Serial.write('/');          Serial.print(g_ldrLightTh);
  Serial.print(F(" RTC="));
  if (g_simHour >= 0) {
    Serial.print(F("SIM:"));
    print2d((uint8_t)g_simHour);
    Serial.print(F(":00:00"));
  } else if (g_rtcStatus == RTC_ABSENT) {
    Serial.print(F("ABSENT"));
  } else if (g_rtcStatus == RTC_HALTED) {
    Serial.print(F("HALTED"));
  } else {
    print2d(g_rtcTime.hour);   Serial.write(':');
    print2d(g_rtcTime.minute); Serial.write(':');
    print2d(g_rtcTime.second);
  }
  Serial.print(F(" WIN="));   Serial.print(g_winStartH);
  Serial.write('-');          Serial.print(g_winEndH);
  Serial.print(F(" CYC="));   Serial.print(g_cyclesDone);
  Serial.write('/');          Serial.print(g_wakeCycles);
  Serial.print(F(" BASE="));  Serial.print(g_baseMs);
  Serial.print(F(" BEEP="));  Serial.print(g_beepEn ? 1 : 0);
  Serial.print(F(" WDT="));   Serial.print(g_wdtCount);
  Serial.print(F(" WAKES=")); Serial.print(g_wakeCount);
  Serial.print(F(" T="));     Serial.println(t);
}

static void reportSensor() {
  uint16_t rawLdr = readLdrReal();
  updateSensorsAndNight();
  uint32_t t = readMsAtomic();
  Serial.print(F("SENSOR RAW="));   Serial.print(rawLdr);
  Serial.print(F(" LDR="));         Serial.print(g_ldrVal);
  Serial.print(F(" SIMLDR="));      Serial.print(g_simLdr);
  Serial.print(F(" DARK="));        Serial.print(g_isDark ? 1 : 0);
  Serial.print(F(" TH="));          Serial.print(g_ldrDarkTh);
  Serial.write('/');                Serial.print(g_ldrLightTh);
  Serial.print(F(" RTC="));
  if (g_rtcStatus == RTC_ABSENT) {
    Serial.print(F("ABSENT 0000-00-00 00:00:00"));
  } else {
    Serial.print((g_rtcStatus == RTC_HALTED) ? F("HALTED ") : F("OK "));
    Serial.print(g_rtcTime.year);   Serial.write('-');
    print2d(g_rtcTime.month);       Serial.write('-');
    print2d(g_rtcTime.day);         Serial.write(' ');
    print2d(g_rtcTime.hour);        Serial.write(':');
    print2d(g_rtcTime.minute);      Serial.write(':');
    print2d(g_rtcTime.second);
  }
  Serial.print(F(" SIMH="));        Serial.print((int)g_simHour);
  Serial.print(F(" RTCN="));        Serial.print(g_rtcNight ? 1 : 0);
  Serial.print(F(" WIN="));         Serial.print(g_winStartH);
  Serial.write('-');                Serial.print(g_winEndH);
  Serial.print(F(" POL="));         Serial.print(policyName(g_policy));
  Serial.print(F(" NIGHT="));       Serial.print(g_isNight ? 1 : 0);
  Serial.print(F(" T="));           Serial.println(t);
}

static void reportRegs() {
  uint8_t s = SREG; cli();
  uint8_t  smcr = SMCR, wdtcsr = WDTCSR;
  uint8_t  t1a = TCCR1A, t1b = TCCR1B, tim1 = TIMSK1;
  uint16_t ocr1 = OCR1A;
  uint8_t  t2a = TCCR2A, t2b = TCCR2B, ocr2 = OCR2A, tim2 = TIMSK2;
  uint8_t  pcicr = PCICR, pcmsk2 = PCMSK2, adcsra = ADCSRA;
  uint8_t  acsr = ACSR, didr0 = DIDR0;
#ifdef PRR0
  uint8_t prr0 = PRR0;
#else
  uint8_t prr0 = PRR;
#endif
#ifdef PRR1
  uint8_t prr1 = PRR1;
#else
  uint8_t prr1 = 0xFF;
#endif
#ifdef XFDCSR
  uint8_t xfdcsr = XFDCSR;
#else
  uint8_t xfdcsr = 0xFF;
#endif
  SREG = s;

  Serial.print(F("REGS MCUSR=")); printHex2(g_mcusrBoot);
  Serial.print(F(" SMCR="));      printHex2(smcr);
  Serial.print(F(" PRR0="));      printHex2(prr0);
  Serial.print(F(" PRR1="));      printHex2(prr1);
  Serial.print(F(" WDTCSR="));    printHex2(wdtcsr);
  Serial.print(F(" | TCCR1A="));  printHex2(t1a);
  Serial.print(F(" TCCR1B="));    printHex2(t1b);
  Serial.print(F(" OCR1A="));     printHex4(ocr1);
  Serial.print(F(" TIMSK1="));    printHex2(tim1);
  Serial.print(F(" | TCCR2A="));  printHex2(t2a);
  Serial.print(F(" TCCR2B="));    printHex2(t2b);
  Serial.print(F(" OCR2A="));     Serial.print(ocr2);
  Serial.print(F(" TIMSK2="));    printHex2(tim2);
  Serial.print(F(" | PCICR="));   printHex2(pcicr);
  Serial.print(F(" PCMSK2="));    printHex2(pcmsk2);
  Serial.print(F(" ADCSRA="));    printHex2(adcsra);
  Serial.print(F(" ACSR="));      printHex2(acsr);
  Serial.print(F(" DIDR0="));     printHex2(didr0);
  Serial.print(F(" XFDCSR="));    printHex2(xfdcsr);
  Serial.println();
}

static void drainEvents() {
  while (true) {
    EventItem ev;
    uint8_t s = SREG; cli();
    if (g_evHead == g_evTail) { SREG = s; break; }
    ev.type  = g_evBuf[g_evTail].type;
    ev.phase = g_evBuf[g_evTail].phase;
    ev.bits  = g_evBuf[g_evTail].bits;
    ev.a     = g_evBuf[g_evTail].a;
    ev.b     = g_evBuf[g_evTail].b;
    ev.tMs   = g_evBuf[g_evTail].tMs;
    g_evTail = (uint8_t)((g_evTail + 1) % EV_CAP);
    SREG = s;

    if (ev.type == 0) {
      Serial.print(F("EV "));
      Serial.print(phaseName((Phase)ev.phase));
      Serial.write(' ');
      printBits3(ev.bits);
      Serial.print(F(" STEP=")); Serial.print(ev.a);
      Serial.write('/');         Serial.print(ev.b);
      Serial.print(F(" T="));    Serial.println(ev.tMs);
    } else {
      Serial.print(F("EV CYCLE "));
      Serial.print(ev.a); Serial.write('/'); Serial.print(ev.b);
      Serial.print(F(" T=")); Serial.println(ev.tMs);
    }
  }
}

// ===================== Переходы состояний и цикл сна =====================
static void enterNightStandby() {
  noInterrupts();
  stopTimer1Locked();
  g_runState       = RUN_NIGHT_SLEEP;
  g_phase          = PH_NIGHT_ON;
  g_nightPending   = false;
  g_nightCycleDone = false;
  writeLeds(0x02);
  g_holdBlinkMs    = g_ms;
  interrupts();
}

static void enterDayAuto() {
  noInterrupts();
  g_runState           = RUN_DAY_AUTO;
  g_cyclesDone         = 0;
  g_cyclesJustFinished = false;
  g_nightPending       = false;
  g_nightCycleDone     = false;
  startTimer1AutoPhaseLocked(PH_GREEN);
  interrupts();
}

static void enterWakeAuto() {
  noInterrupts();
  g_runState           = RUN_WAKE_AUTO;
  g_cyclesDone         = 0;
  g_cyclesJustFinished = false;
  g_nightPending       = false;
  g_nightCycleDone     = false;
  startTimer1AutoPhaseLocked(PH_GREEN);
  interrupts();
}

static void enterManual() {
  noInterrupts();
  g_runState           = RUN_MANUAL;
  g_nightPending       = false;
  g_nightCycleDone     = false;
  stopTimer1Locked();
  g_phase   = PH_RED;
  g_stepCur = 0;
  g_stepTgt = 1;
  writeLeds(0x04);
  interrupts();
}

static void handleButtonPress(bool isPhysical) {
  g_btnCount++;
  chirpOptional(60);
  if (g_runState == RUN_NIGHT_SLEEP) {
    g_wakeCount++;
    if (isPhysical) {
      // Физическое нажатие SW1: после N циклов сразу возвращаемся в сон без задержки HOLD
      g_uartHoldUntil = 0;
    }
    Serial.print(F("EV WAKE BTN CYC="));
    Serial.print(g_wakeCycles);
    Serial.print(F(" T="));
    Serial.println(readMsAtomic());
    enterWakeAuto();
    reportState();
    return;
  }
  if (g_runState == RUN_MANUAL) {
    Phase nxt = PH_GREEN;
    switch (g_phase) {
      case PH_GREEN:      nxt = PH_YELLOW; break;
      case PH_YELLOW:     nxt = PH_RED; break;
      case PH_RED:        nxt = PH_RED_YELLOW; break;
      case PH_RED_YELLOW: nxt = PH_GREEN; break;
      default:            nxt = PH_GREEN; break;
    }
    g_phase = nxt;
    writeLeds(bitsForPhase(nxt, 0));
    Serial.print(F("EV MANUAL "));
    Serial.print(phaseName(nxt));
    Serial.write(' ');
    printBits3(g_bits);
    Serial.print(F(" T="));
    Serial.println(readMsAtomic());
    return;
  }
  if (g_runState == RUN_WAKE_AUTO) {
    g_cyclesDone = 0;
    Serial.print(F("EV BTN EXTEND CYC=0/"));
    Serial.print(g_wakeCycles);
    Serial.print(F(" T="));
    Serial.println(readMsAtomic());
  }
}

// Выполняет реальный сон в NIGHT_SLEEP до пробуждения по SW1, UART или наступлению дня
static void runNightSleepLoop() {
  g_runState = RUN_NIGHT_SLEEP;
  g_phase    = PH_NIGHT_ON;
  g_sleepEntries++;

  Serial.print(F("EV SLEEP_ENTER "));
  Serial.print((g_sleepType == SLP_PWRDOWN) ? F("PWRDOWN") : F("IDLE"));
  Serial.print(F(" LDR="));   Serial.print(g_ldrVal);
  Serial.print(F(" NIGHT=")); Serial.print(g_isNight ? 1 : 0);
  Serial.print(F(" T="));     Serial.println(readMsAtomic());

  noInterrupts();
  g_btnWakeFlag  = false;
  g_uartWakeFlag = false;
  g_wdtFlag      = false;
  g_sleepingNow  = true;

  if (g_sleepType == SLP_IDLE) {
    stopTimer2();
    startTimer1HardwareYellowBlinkLocked();
    TIMSK0 &= (uint8_t)~_BV(TOIE0); // не будить CPU прерыванием millis()
  } else {
    stopTimer1Locked();
    stopTimer2();
    writeLeds(0x02); // жёлтый ON (первый полупериод 500 мс)
  }

  // Защита от немедленного ложного пробуждения, если SW1 ещё удерживается пальцем
  uint8_t waitRel = 0;
  while (!(PIND & MASK_BTN) && waitRel < 50) { _delay_ms(5); waitRel++; }
  PCIFR  = _BV(PCIF2);
  PCMSK2 = (g_sleepType == SLP_PWRDOWN) ? (uint8_t)(MASK_BTN | MASK_RX) : MASK_BTN;
  PCICR |= _BV(PCIE2);
  interrupts();

  if (g_sleepType == SLP_IDLE) {
    reportRegs();
    Serial.flush();
    startWdtIrq(true);  // WDT 2 с только для редкой проверки наступления дня
  } else {
    Serial.flush();
    startWdtIrq(false); // WDT 500 мс для ровного меандра жёлтого в Power-down
  }

  uint8_t sensorDiv = 0;
  bool yellowOn = true;

  while (true) {
    adcPowerOff();

    set_sleep_mode((g_sleepType == SLP_PWRDOWN) ? SLEEP_MODE_PWR_DOWN : SLEEP_MODE_IDLE);
    noInterrupts();
    if (!g_btnWakeFlag && !g_uartWakeFlag && !g_wdtFlag && (Serial.available() == 0)) {
      sleep_enable();
#if defined(sleep_bod_disable)
      if (g_sleepType == SLP_PWRDOWN) sleep_bod_disable();
#endif
      interrupts();
      sleep_cpu();
      sleep_disable();
    } else {
      interrupts();
    }

    // 1. Пробуждение физической кнопкой SW1
    if (g_btnWakeFlag) {
      g_btnWakeFlag = false;
      break;
    }

    // 2. Пробуждение по UART (RX PCINT16 в PWRDOWN или USART0_RX_vect в IDLE)
    if (g_uartWakeFlag || (Serial.available() > 0)) {
      g_uartWakeFlag = false;
      stopWdt();
      noInterrupts();
      g_sleepingNow = false;
      TCCR1A = 0;
      stopTimer1Locked();
      TIMSK0 |= _BV(TOIE0);
      startTimer2_1ms();
      PCMSK2 = MASK_BTN;
      interrupts();

      if (g_sleepType == SLP_PWRDOWN) {
        // Ждём окончания импульса UART Break (возврат PD0/RX в HIGH, до 60 мс) и чистим мусорный байт
        uint8_t brkWait = 0;
        while (!(PIND & MASK_RX) && brkWait < 60) { _delay_ms(1); brkWait++; }
        _delay_ms(8);
        while (Serial.available()) (void)Serial.read();
      }
      g_wakeCount++;
      g_uartHoldUntil = readMsAtomic() + g_uartHoldMs;
      enterNightStandby();
      Serial.print(F("EV WAKE UART HOLD="));
      Serial.print(g_uartHoldMs);
      Serial.print(F(" T="));
      Serial.println(readMsAtomic());
      return;
    }

    // 3. Тик WDT (без сброса, только WDIE)
    if (g_wdtFlag) {
      g_wdtFlag = false;
      g_wdtCount++;
      if (g_sleepType == SLP_PWRDOWN) {
        g_ms += 500;
        yellowOn = !yellowOn;
        g_phase  = yellowOn ? PH_NIGHT_ON : PH_NIGHT_OFF;
        writeLeds(yellowOn ? 0x02 : 0x00);
        sensorDiv++;
        if (sensorDiv >= 4) { // проверка RG1 + DS1307Z раз в ~2 с
          sensorDiv = 0;
          updateSensorsAndNight();
          if (!shouldSleepNow()) {
            stopWdt();
            noInterrupts();
            g_sleepingNow = false;
            TIMSK0 |= _BV(TOIE0);
            startTimer2_1ms();
            PCMSK2 = MASK_BTN;
            interrupts();
            g_wakeCount++;
            Serial.print(F("EV WAKE DAY LDR="));
            Serial.print(g_ldrVal);
            Serial.print(F(" T="));
            Serial.println(readMsAtomic());
            enterDayAuto();
            reportState();
            return;
          }
        }
      } else {
        // SLEEP IDLE: D9 (OC1A) мигает аппаратно, здесь только опрос датчиков раз в 2 с
        g_ms += 2000;
        updateSensorsAndNight();
        if (!shouldSleepNow()) {
          stopWdt();
          noInterrupts();
          g_sleepingNow = false;
          TCCR1A = 0;
          stopTimer1Locked();
          TIMSK0 |= _BV(TOIE0);
          startTimer2_1ms();
          PCMSK2 = MASK_BTN;
          interrupts();
          g_wakeCount++;
          Serial.print(F("EV WAKE DAY LDR="));
          Serial.print(g_ldrVal);
          Serial.print(F(" T="));
          Serial.println(readMsAtomic());
          enterDayAuto();
          reportState();
          return;
        }
      }
    }
  }

  // Выход по физической кнопке SW1
  stopWdt();
  noInterrupts();
  g_sleepingNow = false;
  TCCR1A = 0;
  stopTimer1Locked();
  TIMSK0 |= _BV(TOIE0);
  startTimer2_1ms();
  PCMSK2 = MASK_BTN;
  interrupts();

  handleButtonPress(true);
}

// ===================== Парсер команд NIGHT/1 =====================
static bool parseU32(const char *s, uint32_t mn, uint32_t mx, uint32_t &out) {
  if (!s || !*s) return false;
  uint32_t v = 0;
  for (const char *p = s; *p; ++p) {
    if (*p < '0' || *p > '9') return false;
    v = v * 10UL + (uint32_t)(*p - '0');
    if (v > mx) return false;
  }
  if (v < mn) return false;
  out = v;
  return true;
}

static void handleCommand(char *line) {
  char *cmd = strtok(line, " ");
  if (!cmd) return;

  // Пассивный телеметрический опрос SENSOR не продлевает окно удержания HOLD,
  // чтобы автоопрос в GUI не мешал плате уйти в реальный сон при наступлении ночи.
  if (strcmp(cmd, "SENSOR") != 0) {
    g_uartHoldUntil = readMsAtomic() + g_uartHoldMs;
  }

  if (!strcmp(cmd, "GET")) {
    updateSensorsAndNight();
    reportState();
  } else if (!strcmp(cmd, "SENSOR")) {
    reportSensor();
  } else if (!strcmp(cmd, "REGS")) {
    reportRegs();
  } else if (!strcmp(cmd, "MODE")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    if (!strcmp(a, "SMART")) {
      g_opMode = OP_SMART;
      updateSensorsAndNight();
      if (g_isNight) enterNightStandby();
      else           enterDayAuto();
    } else if (!strcmp(a, "AUTO")) {
      g_opMode = OP_AUTO;
      enterDayAuto();
    } else if (!strcmp(a, "NIGHT")) {
      g_opMode = OP_NIGHT;
      enterNightStandby();
    } else if (!strcmp(a, "MANUAL")) {
      g_opMode = OP_MANUAL;
      enterManual();
    } else {
      Serial.println(F("ERR MODE"));
      return;
    }
    reportState();
  } else if (!strcmp(cmd, "SLEEP")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    if (!strcmp(a, "PWRDOWN")) {
      g_sleepType = SLP_PWRDOWN;
      reportState();
    } else if (!strcmp(a, "IDLE")) {
      g_sleepType = SLP_IDLE;
      reportState();
    } else if (!strcmp(a, "NOW")) {
      updateSensorsAndNight();
      if (!shouldSleepNow()) {
        Serial.println(F("ERR NOT_NIGHT"));
        return;
      }
      enterNightStandby();
      g_uartHoldUntil = 0;
      Serial.println(F("OK SLEEP_NOW"));
    } else {
      Serial.println(F("ERR SLEEP"));
    }
  } else if (!strcmp(cmd, "CYCLES")) {
    uint32_t v = 0;
    if (!parseU32(strtok(nullptr, " "), 1, 10, v) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_1_10")); return;
    }
    g_wakeCycles = (uint8_t)v;
    reportState();
  } else if (!strcmp(cmd, "BASE")) {
    uint32_t v = 0;
    if (!parseU32(strtok(nullptr, " "), 50, 1000, v) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_50_1000")); return;
    }
    g_baseMs  = (uint16_t)v;
    g_ocrBase = calcOcr256(g_baseMs);
    if (g_runState == RUN_DAY_AUTO || g_runState == RUN_WAKE_AUTO) {
      noInterrupts(); startTimer1AutoPhaseLocked(g_phase); interrupts();
    }
    reportState();
  } else if (!strcmp(cmd, "BLINK")) {
    uint32_t en = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 1, en) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_0_1")); return;
    }
    g_blinkEn = (en != 0);
    reportState();
  } else if (!strcmp(cmd, "POLICY")) {
    char *a = strtok(nullptr, " ");
    if (!a || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    if (!strcmp(a, "AND"))      g_policy = POL_AND;
    else if (!strcmp(a, "OR"))  g_policy = POL_OR;
    else if (!strcmp(a, "LDR")) g_policy = POL_LDR;
    else if (!strcmp(a, "RTC")) g_policy = POL_RTC;
    else { Serial.println(F("ERR POLICY")); return; }
    updateSensorsAndNight();
    reportState();
  } else if (!strcmp(cmd, "THRESH")) {
    uint32_t d = 0, l = 0;
    char *sd = strtok(nullptr, " "), *sl = strtok(nullptr, " ");
    if (!parseU32(sd, 0, 1022, d) || !parseU32(sl, 1, 1023, l) || d >= l || strtok(nullptr, " ")) {
      Serial.println(F("ERR THRESH")); return;
    }
    g_ldrDarkTh  = (uint16_t)d;
    g_ldrLightTh = (uint16_t)l;
    updateSensorsAndNight();
    reportState();
  } else if (!strcmp(cmd, "WINDOW")) {
    uint32_t h1 = 0, h2 = 0;
    char *s1 = strtok(nullptr, " "), *s2 = strtok(nullptr, " ");
    if (!parseU32(s1, 0, 23, h1) || !parseU32(s2, 0, 23, h2) || strtok(nullptr, " ")) {
      Serial.println(F("ERR WINDOW")); return;
    }
    g_winStartH = (uint8_t)h1;
    g_winEndH   = (uint8_t)h2;
    updateSensorsAndNight();
    reportState();
  } else if (!strcmp(cmd, "SIM")) {
    char *what = strtok(nullptr, " ");
    char *val  = strtok(nullptr, " ");
    if (!what || !val || strtok(nullptr, " ")) { Serial.println(F("ERR SIM_FMT")); return; }
    if (!strcmp(what, "LDR")) {
      if (!strcmp(val, "OFF")) { g_simLdr = -1; }
      else {
        uint32_t v = 0;
        if (!parseU32(val, 0, 1023, v)) { Serial.println(F("ERR RANGE_0_1023")); return; }
        g_simLdr = (int16_t)v;
      }
    } else if (!strcmp(what, "HOUR")) {
      if (!strcmp(val, "OFF")) { g_simHour = -1; }
      else {
        uint32_t v = 0;
        if (!parseU32(val, 0, 23, v)) { Serial.println(F("ERR RANGE_0_23")); return; }
        g_simHour = (int8_t)v;
      }
    } else {
      Serial.println(F("ERR SIM_TARGET"));
      return;
    }
    updateSensorsAndNight();
    reportState();
  } else if (!strcmp(cmd, "RTC")) {
    char *sub = strtok(nullptr, " ");
    if (!sub) { Serial.println(F("ERR RTC_FMT")); return; }
    if (!strcmp(sub, "GET")) {
      readRtcReal();
      Serial.print(F("RTC "));
      if (g_rtcStatus == RTC_ABSENT) Serial.println(F("ABSENT"));
      else {
        Serial.print((g_rtcStatus == RTC_HALTED) ? F("HALTED ") : F("OK "));
        Serial.print(g_rtcTime.year); Serial.write('-');
        print2d(g_rtcTime.month);     Serial.write('-');
        print2d(g_rtcTime.day);       Serial.write(' ');
        print2d(g_rtcTime.hour);      Serial.write(':');
        print2d(g_rtcTime.minute);    Serial.write(':');
        print2d(g_rtcTime.second);    Serial.println();
      }
    } else if (!strcmp(sub, "SET")) {
      uint32_t yr, mo, dy, hh, mm, ss;
      if (!parseU32(strtok(nullptr, " "), 2000, 2099, yr) ||
          !parseU32(strtok(nullptr, " "), 1, 12, mo) ||
          !parseU32(strtok(nullptr, " "), 1, 31, dy) ||
          !parseU32(strtok(nullptr, " "), 0, 23, hh) ||
          !parseU32(strtok(nullptr, " "), 0, 59, mm) ||
          !parseU32(strtok(nullptr, " "), 0, 59, ss) ||
          strtok(nullptr, " ")) {
        Serial.println(F("ERR RTC_SET_FMT")); return;
      }
      if (!writeRtcTime((uint16_t)yr, (uint8_t)mo, (uint8_t)dy, (uint8_t)hh, (uint8_t)mm, (uint8_t)ss)) {
        Serial.println(F("ERR RTC_IO")); return;
      }
      updateSensorsAndNight();
      reportState();
    } else if (!strcmp(sub, "SQW")) {
      uint32_t en = 0;
      if (!parseU32(strtok(nullptr, " "), 0, 1, en) || strtok(nullptr, " ")) {
        Serial.println(F("ERR RANGE_0_1")); return;
      }
      if (!writeRtcSqw(en != 0)) { Serial.println(F("ERR RTC_IO")); return; }
      Serial.print(F("OK RTC_SQW ")); Serial.println(en);
    } else {
      Serial.println(F("ERR RTC_FMT"));
    }
  } else if (!strcmp(cmd, "BTN")) {
    handleButtonPress(false);
  } else if (!strcmp(cmd, "NEXT")) {
    if (g_runState != RUN_MANUAL) { Serial.println(F("ERR NOT_MANUAL")); return; }
    handleButtonPress(false);
    reportState();
  } else if (!strcmp(cmd, "BEEP")) {
    uint32_t en = 0;
    if (!parseU32(strtok(nullptr, " "), 0, 1, en) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_0_1")); return;
    }
    g_beepEn = (en != 0);
    if (g_beepEn) chirpOptional(60);
    reportState();
  } else if (!strcmp(cmd, "HOLD")) {
    uint32_t ms = 0;
    if (!parseU32(strtok(nullptr, " "), 500, 30000, ms) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_500_30000")); return;
    }
    g_uartHoldMs    = (uint16_t)ms;
    g_uartHoldUntil = readMsAtomic() + g_uartHoldMs;
    reportState();
  } else if (!strcmp(cmd, "RESETCNT")) {
    g_wdtCount = 0; g_wakeCount = 0; g_btnCount = 0; g_sleepEntries = 0; g_evDrop = 0;
    reportState();
  } else {
    Serial.println(F("ERR COMMAND"));
  }
}

static void pollSerial() {
  while (Serial.available() > 0) {
    int ch = Serial.read();
    if (ch < 0) break;
    if (ch == '\r' || ch == '\0') continue;
    if (ch == '\n') {
      if (g_rxOverflow) {
        g_rxOverflow = false;
        g_rxLen = 0;
        Serial.println(F("ERR LONG_LINE"));
      } else if (g_rxLen > 0) {
        g_rxBuf[g_rxLen] = '\0';
        g_rxLen = 0;
        handleCommand(g_rxBuf);
      }
    } else if (g_rxLen < sizeof(g_rxBuf) - 1) {
      g_rxBuf[g_rxLen++] = (char)ch;
    } else {
      g_rxOverflow = true;
    }
  }
}

// Захват флагов сброса MCUSR, переданных загрузчиком MiniCore Urboot в регистре r2
extern "C" {
  volatile uint8_t g_urbootR2 __attribute__((section(".noinit"), used, externally_visible));
  void captureUrbootResetFlags(void) __attribute__((naked, used, section(".init0")));
  void captureUrbootResetFlags(void) {
    __asm__ __volatile__("sts g_urbootR2, r2" ::: "memory");
  }
}

// ===================== setup() и loop() =====================
void setup() {
  // 1. Захватываем причину сброса (MCUSR при ISP или r2 от Urboot) и гарантированно гасим WDT
  uint8_t rawMcusr = MCUSR;
  stopWdt();
  g_mcusrBoot = (rawMcusr != 0) ? rawMcusr : (uint8_t)(g_urbootR2 & 0x0F);

  // 2. Безопасная инициализация выходов (зуммер, светофор и бортовой LED L на D13 выключены)
  DDRD  |= (MASK_G | MASK_BEEP);
  PORTD &= (uint8_t)~(MASK_G | MASK_BEEP);
  DDRD  &= (uint8_t)~MASK_BTN;
  PORTD &= (uint8_t)~MASK_BTN;
  DDRB  |= (MASK_R | MASK_Y | MASK_LED_L);
  PORTB &= (uint8_t)~(MASK_R | MASK_Y | MASK_LED_L);

  // Паркуем свободные выводы PORTE (ATmega328PB: PE0/PE1, A6/PE2, A7/PE3)
#ifdef DDRE
  DDRE &= (uint8_t)~0x0F;
#if NANO_328PB_PORTE_BROKEN_OUT
  PORTE |= 0x0F;
#else
  PORTE = (uint8_t)((PORTE & ~0x03) | 0x0C);
#endif
#endif

  // 3. Отключаем цифровой буфер на A0 (делитель RG1) и аналоговый компаратор (сброс ACI)
  DIDR0 |= _BV(ADC0D);
  ACSR   = _BV(ACD) | _BV(ACI);

  // 4. Отключаем неиспользуемую периферию ATmega328PB (PRR0 / PRR1) и чистим Timer1
  configurePowerReduction();
  noInterrupts();
  stopTimer1Locked();
  interrupts();

  // 5. UART0 + I2C (с защитным таймаутом)
  Serial.begin(115200);
  Wire.begin();
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif

  g_ocrBase  = calcOcr256(g_baseMs);
  g_ocrBlink = calcOcr256(g_blinkMs);

  // 6. Разрешаем PCINT18 на SW1 (D2) и запускаем 1.000 мс Timer2
  PCIFR  = _BV(PCIF2);
  PCMSK2 = MASK_BTN;
  PCICR |= _BV(PCIE2);
  startTimer2_1ms();

  // 7. Первичное чтение датчиков и стартовое состояние
  updateSensorsAndNight();
  g_uartHoldUntil = readMsAtomic() + g_uartHoldMs;

  if (shouldSleepNow()) {
    enterNightStandby();
  } else {
    enterDayAuto();
  }

  Serial.println(F("NIGHT/1"));
  reportState();
  reportRegs();
}

void loop() {
  pollSerial();
  drainEvents();

  // Обработка нажатий физической кнопки SW1 в активных режимах
  while (true) {
    uint8_t cnt = 0;
    uint8_t s = SREG; cli();
    if (g_btnPending > 0) { cnt = 1; g_btnPending--; }
    SREG = s;
    if (!cnt) break;
    handleButtonPress(true);
  }

  // Завершение N полных циклов WAKE_AUTO строго после RED_YELLOW (без обрыва фаз!)
  if (g_cyclesJustFinished) {
    g_cyclesJustFinished = false;
    updateSensorsAndNight();
    if (shouldSleepNow()) {
      Serial.print(F("EV CYCLES_DONE NIGHT T="));
      Serial.println(readMsAtomic());
      enterNightStandby();
      if ((g_uartHoldUntil == 0) || ((int32_t)(readMsAtomic() - g_uartHoldUntil) >= 0)) {
        runNightSleepLoop();
      } else {
        reportState();
      }
    } else {
      Serial.print(F("EV CYCLES_DONE DAY T="));
      Serial.println(readMsAtomic());
      enterDayAuto();
      reportState();
    }
  }

  // Завершение текущего дневного цикла после обнаружения ночи в DAY_AUTO
  if (g_nightCycleDone) {
    g_nightCycleDone = false;
    updateSensorsAndNight();
    if (shouldSleepNow()) {
      Serial.print(F("EV NIGHT_CYCLE_END LDR="));
      Serial.print(g_ldrVal);
      Serial.print(F(" T="));
      Serial.println(readMsAtomic());
      enterNightStandby();
      if ((g_uartHoldUntil == 0) || ((int32_t)(readMsAtomic() - g_uartHoldUntil) >= 0)) {
        runNightSleepLoop();
      } else {
        reportState();
      }
    } else {
      enterDayAuto();
    }
  }

  // Периодический опрос датчиков в дневном режиме SMART (раз в 1 с)
  uint32_t now = readMsAtomic();
  if ((g_opMode == OP_SMART) && (g_runState == RUN_DAY_AUTO) && ((uint32_t)(now - g_lastSensorPollMs) >= 1000UL)) {
    g_lastSensorPollMs = now;
    updateSensorsAndNight();
    if (g_isNight) {
      if (!g_nightPending) {
        g_nightPending = true;
        Serial.print(F("EV NIGHT_PENDING LDR="));
        Serial.print(g_ldrVal);
        Serial.print(F(" T="));
        Serial.println(now);
      }
    } else {
      g_nightPending = false;
    }
  }

  // Во время UART HOLD в NIGHT_SLEEP продолжаем ровно мигать жёлтым (500/500 мс) и следить за днём
  if (g_runState == RUN_NIGHT_SLEEP) {
    now = readMsAtomic();
    if ((uint32_t)(now - g_holdBlinkMs) >= NIGHT_HALF_MS) {
      g_holdBlinkMs = now;
      bool nextOn = (g_phase != PH_NIGHT_ON);
      g_phase = nextOn ? PH_NIGHT_ON : PH_NIGHT_OFF;
      writeLeds(nextOn ? 0x02 : 0x00);
      if (g_opMode == OP_SMART) {
        updateSensorsAndNight();
        if (!g_isNight) {
          Serial.print(F("EV WAKE DAY LDR="));
          Serial.print(g_ldrVal);
          Serial.print(F(" T="));
          Serial.println(now);
          enterDayAuto();
          reportState();
          return;
        }
      }
    }
    if (shouldSleepNow() && ((g_uartHoldUntil == 0) || ((int32_t)(now - g_uartHoldUntil) >= 0))) {
      runNightSleepLoop();
    }
  }
}
