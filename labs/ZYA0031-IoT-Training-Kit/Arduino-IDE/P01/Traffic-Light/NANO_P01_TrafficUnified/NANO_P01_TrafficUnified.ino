/*
 * Автор: А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196
 * Работа: NANO-P01 (единый скетч v0.2, протокол TRAFFIC/2)
 * Платформа: ZYA0031 IoT Training Kit + Nano ATmega328PB (MiniCore, 16 MHz)
 *
 * Что объединяет и исправляет:
 *   1. Автономный FSM светофора на Timer1 CTC (WGM1=4) без delay()/millis():
 *        - ENGINE TICK   : /256 (16 мкс/тик), фиксированный OCR1A + счётчик соотношений.
 *        - ENGINE DIRECT : /1024 (64 мкс/тик), динамический OCR1A без счётчика (<=4194 мс).
 *   2. Точный системный тик 1.000 мс на Timer2 CTC (/64, OCR2A=249) вместо Timer0.
 *   3. ГОСТ-мигание зелёного (GREEN_BLINK) прямо на Timer1 (включается BLINK 1|0).
 *   4. Кнопка SW1 (JP1-1 -> D2 / INT0):
 *        - INPUT IRQ  : мгновенный захват спада INT0 (работает даже при STALL)
 *                       + подтверждение отпускания в Timer2 (50 мс стабильного HIGH).
 *        - INPUT POLL : программный антидребезг (нажатие + отпускание) для сравнения с IRQ.
 *   5. Телеметрия дребезга с точными метками времени ISR (RAW / IGN / DT / REL).
 *   6. Прямая запись PORTD/PORTB (или атомарная PORTC при TRAFFIC_PORTC_ATOMIC=1).
 *   7. Кольцевой буфер событий ISR -> loop() (DROP= счётчик переполнений).
 *
 * Подключение ZYA0031 (по умолчанию TRAFFIC_PORTC_ATOMIC=0):
 *   JP1-1  (SW1, активный LOW, внешний R3=10K)  -> D2 (PD2 / INT0)
 *   JP12-1 (LED2 зелёный, R6=330R, активный HI) -> D4 (PD4)
 *   JP12-2 (LED3 жёлтый,  R9=330R, активный HI) -> D7 (PD7)
 *   JP12-3 (LED4 красный, R12=330R, активный HI)-> D8 (PB0)
 *   UART0 (D0/D1) и JP35-1 (D3) не заняты.
 *
 * Альтернатива (TRAFFIC_PORTC_ATOMIC=1, нулевой перекос между всеми 3 LED):
 *   JP12-1 (G) -> A0 (PC0), JP12-2 (Y) -> A1 (PC1), JP12-3 (R) -> A2 (PC2).
 */

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#define TRAFFIC_PORTC_ATOMIC 0

#include <Arduino.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdint.h>
#include <string.h>

static constexpr uint8_t  PIN_BTN             = 2;  // D2 / PD2 / INT0
static constexpr uint32_t DEBOUNCE_PRESS_MS   = 40;
static constexpr uint16_t DEBOUNCE_RELEASE_MS = 50;
static constexpr uint16_t NIGHT_HALF_MS       = 500;
static constexpr uint16_t FAULT_HALF_MS       = 250;

#if TRAFFIC_PORTC_ATOMIC
static constexpr uint8_t MASK_C = _BV(PC0) | _BV(PC1) | _BV(PC2); // 0x07
#else
static constexpr uint8_t MASK_G = _BV(PD4);
static constexpr uint8_t MASK_Y = _BV(PD7);
static constexpr uint8_t MASK_D = MASK_G | MASK_Y;                // 0x90
static constexpr uint8_t MASK_R = _BV(PB0);                       // 0x01
#endif

enum Engine : uint8_t    { ENG_TICK = 0, ENG_DIRECT };
enum Mode : uint8_t      { MODE_AUTO = 0, MODE_MANUAL, MODE_NIGHT, MODE_FAULT };
enum InputMode : uint8_t { IN_POLL = 0, IN_IRQ };
enum Phase : uint8_t {
  PH_GREEN = 0, PH_YELLOW, PH_RED, PH_RED_YELLOW,
  PH_GREEN_BLINK, PH_NIGHT_ON, PH_NIGHT_OFF, PH_FAULT_ON, PH_FAULT_OFF
};

struct PhaseEvent {
  uint8_t  phase;
  uint8_t  bits;      // биты: 2=R, 1=Y, 0=G
  uint8_t  step;      // номер шага (для GREEN_BLINK: 0..2*pairs-1)
  uint8_t  target;    // целевое число тиков (или шагов для GREEN_BLINK)
  uint16_t ocr;       // активный OCR1A после перехода
  uint32_t tsMs;      // точная метка Timer2 (1.000 мс)
};

// Кольцевой буфер событий ISR -> loop() (ёмкость 15 записей).
static constexpr uint8_t EV_CAP  = 16;
static constexpr uint8_t EV_MASK = EV_CAP - 1;
static volatile PhaseEvent evBuf[EV_CAP];
static volatile uint8_t  evHead    = 0;
static volatile uint8_t  evTail    = 0;
static volatile uint32_t evDropped = 0;

// Точный системный счётчик от Timer2 (1.000 мс/тик).
static volatile uint32_t g_msTicks = 0;

// Параметры автомата (G, Y, R, RY).
static volatile Engine    g_engine       = ENG_TICK;
static volatile Mode      g_mode         = MODE_AUTO;
static volatile InputMode g_inputMode    = IN_IRQ;
static volatile uint16_t  g_baseMs       = 1000;
static volatile uint8_t   g_ratio[4]     = {4, 2, 2, 1}; // G=4, Y=G/2, R=G/2, RY=G/4
static volatile bool      g_blinkEnabled = true;
static volatile uint8_t   g_blinkPairs   = 3;            // 3 пары OFF/ON = 6 шагов
static volatile uint16_t  g_blinkMs      = 400;

// Предрасчитанные значения OCR1A (пересчитываются вне ISR).
static volatile uint16_t g_ocrBaseTick = 62499;                        // /256: 1000.000 мс
static volatile uint16_t g_ocrDir[4]   = {62499, 31249, 31249, 15624}; // /1024
static volatile uint16_t g_ocrBlink    = 24999;                        // /256: 400.000 мс
static volatile uint16_t g_ocrNight    = 31249;                        // /256: 500.000 мс
static volatile uint16_t g_ocrFault    = 15624;                        // /256: 250.000 мс

// Текущее состояние FSM.
static volatile Phase    g_phase       = PH_GREEN;
static volatile uint8_t  g_bits        = 0b001;
static volatile uint8_t  g_tickInPhase = 0;
static volatile uint8_t  g_blinkStep   = 0;
static volatile uint8_t  g_phaseTarget = 4;
static volatile uint16_t g_activeOcr   = 62499;

// Кнопка (INT0 + подтверждение отпускания в Timer2).
static volatile bool     g_btnArmed        = true;
static volatile uint16_t g_btnHighStableMs = 0;
static volatile bool     g_hasAccepted     = false;
static volatile uint32_t isrLastAcceptMs   = 0;
static volatile uint32_t isrRawEdges       = 0;
static volatile uint32_t isrIgnoredEdges   = 0;
static volatile uint32_t isrLastBounceDt   = 0;
static volatile uint32_t isrLastBounceMs   = 0;
static volatile uint8_t  isrBtnQueue       = 0;
static volatile uint32_t isrBtnTsMs        = 0;
static volatile bool     g_relPending      = false;
static volatile uint32_t g_relTsMs         = 0;

// Кнопка (честный дебаунсер для режима POLL: нажатие + 50 мс отпускания).
static bool     pollArmed        = true;
static bool     pollLastRaw      = true;
static uint32_t pollChangeMs     = 0;
static uint32_t pollHighStableMs = 0;
static uint32_t pollLastTickMs   = 0;

// Телеметрия и UART.
static bool     g_trace          = false;
static uint8_t  lastTracePhase   = 0xFF;
static uint8_t  lastTraceTick    = 0xFF;
static uint32_t acceptedCnt      = 0;
static uint32_t lastReportedIgn  = 0;
static uint32_t lastBouncePrint  = 0;

static char    rxLine[64];
static uint8_t rxUsed     = 0;
static bool    rxOverflow = false;

static inline uint8_t phaseBits(Phase p) {
  switch (p) {
    case PH_GREEN:       return 0b001; // G
    case PH_YELLOW:      return 0b010; // Y
    case PH_RED:         return 0b100; // R
    case PH_RED_YELLOW:  return 0b110; // R+Y
    case PH_GREEN_BLINK: return 0b000; // вход в мигание всегда с гашения
    case PH_NIGHT_ON:    return 0b010; // Y
    case PH_FAULT_ON:    return 0b100; // R
    default:             return 0b000;
  }
}

static inline void applyOutputsFast(uint8_t bits) {
#if TRAFFIC_PORTC_ATOMIC
  PORTC = (PORTC & ~MASK_C) | (bits & MASK_C);
#else
  uint8_t pd = 0;
  if (bits & 0b001) pd |= MASK_G;
  if (bits & 0b010) pd |= MASK_Y;
  PORTD = (PORTD & ~MASK_D) | pd;
  if (bits & 0b100) PORTB |=  MASK_R;
  else              PORTB &= ~MASK_R;
#endif
  g_bits = bits;
}

static inline void evPushISR(Phase p, uint8_t bits, uint8_t step, uint8_t target, uint16_t ocr) {
  uint8_t nxt = (evHead + 1) & EV_MASK;
  if (nxt == evTail) {
    evDropped++;
    return;
  }
  evBuf[evHead].phase  = (uint8_t)p;
  evBuf[evHead].bits   = bits;
  evBuf[evHead].step   = step;
  evBuf[evHead].target = target;
  evBuf[evHead].ocr    = ocr;
  evBuf[evHead].tsMs   = g_msTicks;
  evHead = nxt;
}

static inline Phase nextPhaseOf(Mode m, Phase cur, bool allowBlink) {
  if (m == MODE_NIGHT) return (cur == PH_NIGHT_ON) ? PH_NIGHT_OFF : PH_NIGHT_ON;
  if (m == MODE_FAULT) return (cur == PH_FAULT_ON) ? PH_FAULT_OFF : PH_FAULT_ON;
  switch (cur) {
    case PH_GREEN:       return (m == MODE_AUTO && allowBlink) ? PH_GREEN_BLINK : PH_YELLOW;
    case PH_GREEN_BLINK: return PH_YELLOW;
    case PH_YELLOW:      return PH_RED;
    case PH_RED:         return PH_RED_YELLOW;
    default:             return PH_GREEN;
  }
}

static inline uint8_t targetFor(Mode m, Phase p) {
  if (p == PH_GREEN_BLINK) return (uint8_t)(g_blinkPairs * 2);
  if (p == PH_NIGHT_ON || p == PH_NIGHT_OFF || p == PH_FAULT_ON || p == PH_FAULT_OFF) return 1;
  if (g_engine == ENG_DIRECT) return 1;
  if (m == MODE_MANUAL) return 1;
  return (p <= PH_RED_YELLOW) ? g_ratio[(uint8_t)p] : 1;
}

static inline uint16_t ocrFor(Phase p) {
  if (p == PH_GREEN_BLINK) return g_ocrBlink;
  if (p == PH_NIGHT_ON || p == PH_NIGHT_OFF) return g_ocrNight;
  if (p == PH_FAULT_ON || p == PH_FAULT_OFF) return g_ocrFault;
  if (g_engine == ENG_TICK) return g_ocrBaseTick;
  return (p <= PH_RED_YELLOW) ? g_ocrDir[(uint8_t)p] : g_ocrBaseTick;
}

static inline uint32_t readMsAtomic() {
  uint32_t v;
  noInterrupts();
  v = g_msTicks;
  interrupts();
  return v;
}

static uint16_t calcOcr(Engine eng, uint32_t ms) {
  uint32_t ticks = (eng == ENG_TICK)
      ? ((62500UL * ms + 500UL) / 1000UL)   // /256 -> 62500 тик/с (16 мкс)
      : ((15625UL * ms + 500UL) / 1000UL);  // /1024 -> 15625 тик/с (64 мкс)
  if (ticks < 1) ticks = 1;
  if (ticks > 65536UL) ticks = 65536UL;
  return (uint16_t)(ticks - 1);
}

static bool calcAllTimings(Engine eng, uint16_t baseMs, const uint8_t r[4], uint16_t blinkMs,
                           uint16_t &ocrBaseOut, uint16_t ocrDirOut[4],
                           uint16_t &ocrBlinkOut, uint16_t &ocrNightOut, uint16_t &ocrFaultOut) {
  if (baseMs < 10 || baseMs > 1000) return false;
  if (blinkMs < 100 || blinkMs > 1000) return false;
  ocrBaseOut  = calcOcr(ENG_TICK, baseMs);
  ocrBlinkOut = calcOcr(eng, blinkMs);
  ocrNightOut = calcOcr(eng, NIGHT_HALF_MS);
  ocrFaultOut = calcOcr(eng, FAULT_HALF_MS);

  for (uint8_t i = 0; i < 4; ++i) {
    uint32_t ms = (uint32_t)r[i] * (uint32_t)baseMs;
    if (eng == ENG_DIRECT && ms > 4194UL) return false;
    ocrDirOut[i] = (ms <= 4194UL) ? calcOcr(ENG_DIRECT, ms) : 65535;
  }
  return true;
}

// ---------- Аппаратные прерывания ----------

// Timer2 CTC (/64, OCR2A=249) -> ровно 1.000 мс + контроль устойчивого отпускания SW1.
ISR(TIMER2_COMPA_vect) {
  g_msTicks++;
  if (g_inputMode == IN_IRQ && !g_btnArmed) {
    if ((PIND & _BV(PD2)) != 0) {
      if (++g_btnHighStableMs >= DEBOUNCE_RELEASE_MS) {
        g_btnArmed        = true;
        g_btnHighStableMs = 0;
        g_relPending      = true;
        g_relTsMs         = g_msTicks;
      }
    } else {
      g_btnHighStableMs = 0;
    }
  }
}

// Timer1 CTC (WGM1=4) -> полностью автономный конечный автомат светофора.
ISR(TIMER1_COMPA_vect) {
  Mode m = g_mode;
  if (m == MODE_MANUAL) return;

  Phase cur = g_phase;

  // Внутренние шаги ГОСТ-мигания зелёного.
  if (cur == PH_GREEN_BLINK) {
    uint8_t step  = g_blinkStep + 1;
    uint8_t total = (uint8_t)(g_blinkPairs * 2);
    if (step < total) {
      g_blinkStep = step;
      uint8_t b = (step & 1) ? 0b001 : 0b000;
      applyOutputsFast(b);
      evPushISR(PH_GREEN_BLINK, b, step, total, g_activeOcr);
      return;
    }
    g_blinkStep = 0;
  } else if (g_engine == ENG_TICK && cur <= PH_RED_YELLOW) {
    uint8_t t = g_tickInPhase + 1;
    if (t < g_phaseTarget) {
      g_tickInPhase = t;
      return;
    }
    g_tickInPhase = 0;
  }

  Phase    nxt = nextPhaseOf(m, cur, g_blinkEnabled);
  uint8_t  b   = phaseBits(nxt);
  uint8_t  tgt = targetFor(m, nxt);
  uint16_t ocr = ocrFor(nxt);

  g_phase       = nxt;
  g_tickInPhase = 0;
  g_blinkStep   = 0;
  g_phaseTarget = tgt;

  // Внутри ISR TCNT1 только что аппаратно сброшен в 0 -> обновление OCR1A без гонки.
  if (ocr != g_activeOcr) {
    OCR1A       = ocr;
    g_activeOcr = ocr;
  }

  applyOutputsFast(b);
  evPushISR(nxt, b, 0, tgt, ocr);
}

// INT0 (D2 / FALLING): мгновенная реакция + защита от дребезга нажатия И отпускания.
void onBtnFall() {
  uint32_t now = g_msTicks; // I=0 внутри ISR
  isrRawEdges++;
  uint32_t dt = g_hasAccepted ? (uint32_t)(now - isrLastAcceptMs) : 0;

  if (g_btnArmed && (!g_hasAccepted || dt >= DEBOUNCE_PRESS_MS)) {
    g_btnArmed        = false;
    g_btnHighStableMs = 0;
    g_hasAccepted     = true;
    isrLastAcceptMs   = now;
    isrBtnTsMs        = now;
    if (isrBtnQueue < 255) isrBtnQueue++;
  } else {
    isrIgnoredEdges++;
    isrLastBounceDt = dt;
    isrLastBounceMs = now;
  }
}

// ---------- Инициализация периферии ----------

static void initTimer2_1ms() {
  noInterrupts();
  TIMSK2 = 0;
  ASSR   = 0;                                   // clkIO = 16 МГц
  TCCR2A = 0;                                   // сброс WGM20 от Arduino init()
  TCCR2B = 0;
  TCNT2  = 0;
  OCR2A  = 249;                                 // 16 МГц / 64 / 250 = 1000.000 Гц
  TIFR2  = _BV(OCF2A) | _BV(OCF2B) | _BV(TOV2); // W1C
  TCCR2A = _BV(WGM21);                          // CTC
  TCCR2B = _BV(CS22);                           // /64
  TIMSK2 = _BV(OCIE2A);
  interrupts();
}

// Вызывать строго под noInterrupts()!
static void startOrStopTimer1Locked(Phase startPhase) {
  TCCR1A = 0;                                   // сброс WGM10 от Arduino init(), COM1A/B=0
  TCCR1B = 0;
  TCCR1C = 0;
  TIMSK1 = 0;

  uint8_t  b   = phaseBits(startPhase);
  uint8_t  tgt = targetFor(g_mode, startPhase);
  uint16_t ocr = ocrFor(startPhase);

  g_phase       = startPhase;
  g_tickInPhase = 0;
  g_blinkStep   = 0;
  g_phaseTarget = tgt;
  g_activeOcr   = ocr;
  applyOutputsFast(b);
  evPushISR(startPhase, b, 0, tgt, ocr);

  TCNT1 = 0;
  TIFR1 = _BV(OCF1A) | _BV(OCF1B) | _BV(ICF1) | _BV(TOV1); // W1C
  if (g_mode == MODE_MANUAL) return;

  OCR1A  = ocr;
  TCCR1B = (g_engine == ENG_TICK)
      ? (_BV(WGM12) | _BV(CS12))                // CTC /256 (0x0C)
      : (_BV(WGM12) | _BV(CS12) | _BV(CS10));   // CTC /1024 (0x0D)
  TIMSK1 = _BV(OCIE1A);
}

static void setInputMode(InputMode next) {
  if (next == IN_POLL) {
    detachInterrupt(digitalPinToInterrupt(PIN_BTN));
    noInterrupts();
    g_inputMode  = IN_POLL;
    isrBtnQueue  = 0;
    g_relPending = false;
    interrupts();
    bool hi          = (PIND & _BV(PD2)) != 0;
    pollArmed        = hi;
    pollLastRaw      = hi;
    pollChangeMs     = readMsAtomic();
    pollHighStableMs = 0;
    pollLastTickMs   = pollChangeMs;
  } else {
    noInterrupts();
    bool hi           = (PIND & _BV(PD2)) != 0;
    g_btnArmed        = hi;
    g_btnHighStableMs = 0;
    isrBtnQueue       = 0;
    g_relPending      = false;
    g_inputMode       = IN_IRQ;
    EIFR              = _BV(INTF0); // W1C: сброс зависшего флага перед включением
    attachInterrupt(digitalPinToInterrupt(PIN_BTN), onBtnFall, FALLING);
    interrupts();
  }
}

// ---------- Форматирование UART ----------

static const __FlashStringHelper* modeName(Mode m) {
  switch (m) {
    case MODE_AUTO:   return F("AUTO");
    case MODE_MANUAL: return F("MANUAL");
    case MODE_NIGHT:  return F("NIGHT");
    default:          return F("FAULT");
  }
}

static const __FlashStringHelper* phaseName(uint8_t p) {
  switch ((Phase)p) {
    case PH_GREEN:       return F("GREEN");
    case PH_GREEN_BLINK: return F("GREEN_BLINK");
    case PH_YELLOW:      return F("YELLOW");
    case PH_RED:         return F("RED");
    case PH_RED_YELLOW:  return F("RED_YELLOW");
    case PH_NIGHT_ON:    return F("NIGHT_ON");
    case PH_NIGHT_OFF:   return F("NIGHT_OFF");
    case PH_FAULT_ON:    return F("FAULT_ON");
    default:             return F("FAULT_OFF");
  }
}

static void printBits(uint8_t b) {
  Serial.print((b & 0b100) ? '1' : '0');
  Serial.print((b & 0b010) ? '1' : '0');
  Serial.print((b & 0b001) ? '1' : '0');
}

static void printHex8(uint8_t v) {
  if (v < 0x10) Serial.print('0');
  Serial.print(v, HEX);
}

static void printHex16(uint16_t v) {
  printHex8((uint8_t)(v >> 8));
  printHex8((uint8_t)(v & 0xFF));
}

static void reportState() {
  Engine eng; Mode m; Phase p; InputMode im;
  uint8_t b, tCur, tTgt, rCopy[4], bPairs;
  uint16_t baseMs, activeOcr, bMs;
  uint32_t raw, ign, drop, ts;
  bool blinkEn;

  noInterrupts();
  eng = g_engine; m = g_mode; p = g_phase; im = g_inputMode; b = g_bits;
  tCur = (p == PH_GREEN_BLINK) ? g_blinkStep : g_tickInPhase;
  tTgt = g_phaseTarget;
  baseMs = g_baseMs; activeOcr = g_activeOcr;
  blinkEn = g_blinkEnabled; bPairs = g_blinkPairs; bMs = g_blinkMs;
  for (uint8_t i = 0; i < 4; ++i) rCopy[i] = g_ratio[i];
  raw = isrRawEdges; ign = isrIgnoredEdges; drop = evDropped; ts = g_msTicks;
  interrupts();

  Serial.print(F("STATE "));
  Serial.print(eng == ENG_TICK ? F("TICK ") : F("DIRECT "));
  Serial.print(modeName(m));
  Serial.print(' ');
  Serial.print(phaseName((uint8_t)p));
  Serial.print(' ');
  printBits(b);
  Serial.print(F(" CNT="));   Serial.print(tCur); Serial.print('/'); Serial.print(tTgt);
  Serial.print(F(" OCR1A=")); Serial.print(activeOcr);
  Serial.print(F(" BASE="));  Serial.print(baseMs);
  Serial.print(F(" R="));
  Serial.print(rCopy[0]); Serial.print(':'); Serial.print(rCopy[1]); Serial.print(':');
  Serial.print(rCopy[2]); Serial.print(':'); Serial.print(rCopy[3]);
  Serial.print(F(" BLINK=")); Serial.print(blinkEn ? bPairs : 0);
  Serial.print('x'); Serial.print(bMs);
  Serial.print(im == IN_IRQ ? F(" IRQ") : F(" POLL"));
  Serial.print(F(" RAW="));   Serial.print(raw);
  Serial.print(F(" IGN="));   Serial.print(ign);
  Serial.print(F(" ACC="));   Serial.print(acceptedCnt);
  Serial.print(F(" DROP="));  Serial.print(drop);
  Serial.print(F(" T="));     Serial.println(ts);
}

static void reportRegs() {
  uint8_t t1a, t1b, ti1, tf1, t2a, t2b, o2a, ti2, tf2, eic, eim, eif;
  uint16_t cnt1, ocr1;
  noInterrupts();
  t1a = TCCR1A; t1b = TCCR1B; cnt1 = TCNT1; ocr1 = OCR1A;
  ti1 = TIMSK1; tf1 = TIFR1;
  t2a = TCCR2A; t2b = TCCR2B; o2a = OCR2A; ti2 = TIMSK2; tf2 = TIFR2;
  eic = EICRA;  eim = EIMSK;  eif = EIFR;
  interrupts();

  Serial.print(F("REGS TCCR1A=0x")); printHex8(t1a);
  Serial.print(F(" TCCR1B=0x"));     printHex8(t1b);
  Serial.print(F(" TCNT1=0x"));      printHex16(cnt1);
  Serial.print(F(" OCR1A=0x"));      printHex16(ocr1);
  Serial.print(F(" TIMSK1=0x"));     printHex8(ti1);
  Serial.print(F(" TIFR1=0x"));      printHex8(tf1);
  Serial.print(F(" | TCCR2A=0x"));   printHex8(t2a);
  Serial.print(F(" TCCR2B=0x"));     printHex8(t2b);
  Serial.print(F(" OCR2A="));        Serial.print(o2a);
  Serial.print(F(" TIMSK2=0x"));     printHex8(ti2);
  Serial.print(F(" TIFR2=0x"));      printHex8(tf2);
  Serial.print(F(" | EICRA=0x"));    printHex8(eic);
  Serial.print(F(" EIMSK=0x"));      printHex8(eim);
  Serial.print(F(" EIFR=0x"));       printHex8(eif);
  Serial.println();
}

static Phase firstPhaseFor(Mode m) {
  if (m == MODE_MANUAL) return PH_RED;
  if (m == MODE_NIGHT)  return PH_NIGHT_ON;
  if (m == MODE_FAULT)  return PH_FAULT_ON;
  return PH_GREEN;
}

static void handleButtonEvent(uint32_t ts) {
  acceptedCnt++;
  Serial.print(F("BTN ACC "));
  Serial.print(acceptedCnt);
  Serial.print(' ');
  Serial.println(ts);

  noInterrupts();
  if (g_mode == MODE_MANUAL) {
    startOrStopTimer1Locked(nextPhaseOf(MODE_MANUAL, g_phase, false));
  } else if (g_mode == MODE_AUTO) {
    g_mode = MODE_NIGHT;
    startOrStopTimer1Locked(PH_NIGHT_ON);
  } else if (g_mode == MODE_NIGHT) {
    g_mode = MODE_FAULT;
    startOrStopTimer1Locked(PH_FAULT_ON);
  } else {
    g_mode = MODE_AUTO;
    startOrStopTimer1Locked(PH_GREEN);
  }
  interrupts();
}

static bool parseRange(const char *s, uint32_t lo, uint32_t hi, uint32_t &out) {
  if (!s || !*s) return false;
  uint32_t n = 0;
  while (*s) {
    if (*s < '0' || *s > '9') return false;
    uint32_t d = (uint32_t)(*s++ - '0');
    if (n > (hi - d) / 10) return false;
    n = n * 10 + d;
  }
  if (n < lo || n > hi) return false;
  out = n;
  return true;
}

static void applyConfigAndRestart(Engine eng, uint16_t baseMs, const uint8_t r[4],
                                  bool blinkEn, uint8_t blinkPairs, uint16_t blinkMs) {
  uint16_t ocrB, ocrD[4], ocrBl, ocrN, ocrF;
  if (!calcAllTimings(eng, baseMs, r, blinkMs, ocrB, ocrD, ocrBl, ocrN, ocrF)) {
    Serial.println(F("ERR RANGE_OR_DIRECT_MAX_4194MS"));
    return;
  }
  noInterrupts();
  g_engine       = eng;
  g_baseMs       = baseMs;
  g_blinkEnabled = blinkEn;
  g_blinkPairs   = blinkPairs;
  g_blinkMs      = blinkMs;
  g_ocrBaseTick  = ocrB;
  g_ocrBlink     = ocrBl;
  g_ocrNight     = ocrN;
  g_ocrFault     = ocrF;
  for (uint8_t i = 0; i < 4; ++i) { g_ratio[i] = r[i]; g_ocrDir[i] = ocrD[i]; }
  startOrStopTimer1Locked(firstPhaseFor(g_mode));
  interrupts();
  reportState();
}

static void handleCommand(char *s) {
  char *cmd = strtok(s, " ");
  if (!cmd) return;

  if (!strcmp(cmd, "GET")) {
    if (strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    reportState();
    return;
  } else if (!strcmp(cmd, "REGS")) {
    if (strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    reportRegs();
    return;
  } else if (!strcmp(cmd, "NEXT")) {
    if (strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    noInterrupts();
    startOrStopTimer1Locked(nextPhaseOf(g_mode, g_phase, g_blinkEnabled));
    interrupts();
    reportState();
    return;
  } else if (!strcmp(cmd, "BTN")) {
    if (strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    handleButtonEvent(readMsAtomic());
    reportState();
    return;
  } else if (!strcmp(cmd, "RESETCNT")) {
    if (strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    noInterrupts();
    isrRawEdges = 0; isrIgnoredEdges = 0; isrBtnQueue = 0;
    isrLastBounceDt = 0; isrLastBounceMs = 0;
    g_relPending = false; evDropped = 0;
    interrupts();
    acceptedCnt = 0; lastReportedIgn = 0;
    reportState();
    return;
  } else if (!strcmp(cmd, "TRACE")) {
    char *arg = strtok(nullptr, " ");
    if (!arg || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    if (!strcmp(arg, "1")) g_trace = true;
    else if (!strcmp(arg, "0")) g_trace = false;
    else { Serial.println(F("ERR TRACE")); return; }
    reportState();
    return;
  } else if (!strcmp(cmd, "INPUT")) {
    char *arg = strtok(nullptr, " ");
    if (!arg || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    if (!strcmp(arg, "POLL"))     setInputMode(IN_POLL);
    else if (!strcmp(arg, "IRQ")) setInputMode(IN_IRQ);
    else { Serial.println(F("ERR INPUT")); return; }
    reportState();
    return;
  } else if (!strcmp(cmd, "MODE")) {
    char *arg = strtok(nullptr, " ");
    if (!arg || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    Mode next;
    if (!strcmp(arg, "AUTO"))        next = MODE_AUTO;
    else if (!strcmp(arg, "MANUAL")) next = MODE_MANUAL;
    else if (!strcmp(arg, "NIGHT"))  next = MODE_NIGHT;
    else if (!strcmp(arg, "FAULT"))  next = MODE_FAULT;
    else { Serial.println(F("ERR MODE")); return; }
    noInterrupts();
    g_mode = next;
    startOrStopTimer1Locked(firstPhaseFor(next));
    interrupts();
    reportState();
    return;
  } else if (!strcmp(cmd, "ENGINE")) {
    char *arg = strtok(nullptr, " ");
    if (!arg || strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    Engine next;
    if (!strcmp(arg, "TICK"))        next = ENG_TICK;
    else if (!strcmp(arg, "DIRECT")) next = ENG_DIRECT;
    else { Serial.println(F("ERR ENGINE")); return; }
    uint8_t rCur[4]; uint16_t bCur, blMs; uint8_t blP; bool blEn;
    noInterrupts();
    bCur = g_baseMs; blEn = g_blinkEnabled; blP = g_blinkPairs; blMs = g_blinkMs;
    for (uint8_t i = 0; i < 4; ++i) rCur[i] = g_ratio[i];
    interrupts();
    applyConfigAndRestart(next, bCur, rCur, blEn, blP, blMs);
    return;
  } else if (!strcmp(cmd, "BASE")) {
    uint32_t ms = 0;
    char *arg = strtok(nullptr, " ");
    if (!parseRange(arg, 10, 1000, ms) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_10_1000"));
      return;
    }
    Engine eCur; uint8_t rCur[4], blP; uint16_t blMs; bool blEn;
    noInterrupts();
    eCur = g_engine; blEn = g_blinkEnabled; blP = g_blinkPairs; blMs = g_blinkMs;
    for (uint8_t i = 0; i < 4; ++i) rCur[i] = g_ratio[i];
    interrupts();
    applyConfigAndRestart(eCur, (uint16_t)ms, rCur, blEn, blP, blMs);
    return;
  } else if (!strcmp(cmd, "RATIO")) {
    uint32_t g, y, r, ry;
    char *sg = strtok(nullptr, " "), *sy = strtok(nullptr, " ");
    char *sr = strtok(nullptr, " "), *sry = strtok(nullptr, " ");
    if (!parseRange(sg, 1, 255, g) || !parseRange(sy, 1, 255, y) ||
        !parseRange(sr, 1, 255, r) || !parseRange(sry, 1, 255, ry) ||
        strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_1_255"));
      return;
    }
    uint8_t rNew[4] = {(uint8_t)g, (uint8_t)y, (uint8_t)r, (uint8_t)ry};
    Engine eCur; uint16_t bCur, blMs; uint8_t blP; bool blEn;
    noInterrupts();
    eCur = g_engine; bCur = g_baseMs; blEn = g_blinkEnabled; blP = g_blinkPairs; blMs = g_blinkMs;
    interrupts();
    applyConfigAndRestart(eCur, bCur, rNew, blEn, blP, blMs);
    return;
  } else if (!strcmp(cmd, "BLINK")) {
    uint32_t en = 0, pairs = g_blinkPairs, ms = g_blinkMs;
    char *se = strtok(nullptr, " ");
    if (!parseRange(se, 0, 1, en)) { Serial.println(F("ERR BLINK_FMT")); return; }
    char *sp = strtok(nullptr, " ");
    if (sp) {
      char *sm = strtok(nullptr, " ");
      if (!parseRange(sp, 1, 10, pairs) || !parseRange(sm, 100, 1000, ms) || strtok(nullptr, " ")) {
        Serial.println(F("ERR BLINK_RANGE"));
        return;
      }
    }
    Engine eCur; uint16_t bCur; uint8_t rCur[4];
    noInterrupts();
    eCur = g_engine; bCur = g_baseMs;
    for (uint8_t i = 0; i < 4; ++i) rCur[i] = g_ratio[i];
    interrupts();
    applyConfigAndRestart(eCur, bCur, rCur, en != 0, (uint8_t)pairs, (uint16_t)ms);
    return;
  } else if (!strcmp(cmd, "STALL")) {
    uint32_t ms = 0;
    char *arg = strtok(nullptr, " ");
    if (!parseRange(arg, 0, 3000, ms) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_0_3000"));
      return;
    }
    Serial.print(F("STALL BEGIN "));
    Serial.println(ms);
    Serial.flush();
    // Блокируем только loop(); прерывания I=1 остаются активными.
    for (uint32_t i = 0; i < ms; ++i) _delay_ms(1);
    Serial.println(F("STALL END"));
    return;
  } else {
    Serial.println(F("ERR COMMAND"));
  }
}

void setup() {
#if TRAFFIC_PORTC_ATOMIC
  DDRC  |= MASK_C;
  PORTC &= ~MASK_C;
#else
  DDRD  |= MASK_D;
  PORTD &= ~MASK_D;
  DDRB  |= MASK_R;
  PORTB &= ~MASK_R;
#endif
  DDRD  &= ~_BV(PD2);  // PD2 (D2/INT0) = INPUT, внешний R3=10K на ZYA0031
  PORTD &= ~_BV(PD2);

  Serial.begin(115200);
  Serial.println(F("TRAFFIC/2"));

  initTimer2_1ms();
  setInputMode(IN_IRQ);

  uint8_t rInit[4] = {4, 2, 2, 1};
  uint16_t ocrB, ocrD[4], ocrBl, ocrN, ocrF;
  calcAllTimings(ENG_TICK, 1000, rInit, 400, ocrB, ocrD, ocrBl, ocrN, ocrF);

  noInterrupts();
  g_ocrBaseTick = ocrB; g_ocrBlink = ocrBl; g_ocrNight = ocrN; g_ocrFault = ocrF;
  for (uint8_t i = 0; i < 4; ++i) g_ocrDir[i] = ocrD[i];
  g_engine = ENG_TICK;
  g_mode   = MODE_AUTO;
  startOrStopTimer1Locked(PH_GREEN);
  interrupts();

  reportState();
  reportRegs();
}

void loop() {
  // 1. Ограниченный разбор UART (<=32 байта/итерацию).
  for (uint8_t i = 0; i < 32 && Serial.available(); ++i) {
    char c = Serial.read();
    if (c == '\n') {
      if (rxOverflow) Serial.println(F("ERR LONG_LINE"));
      else { rxLine[rxUsed] = 0; handleCommand(rxLine); }
      rxUsed = 0; rxOverflow = false;
    } else if (c != '\r') {
      if (rxUsed < sizeof(rxLine) - 1) rxLine[rxUsed++] = c;
      else rxOverflow = true;
    }
  }

  // 2. Выгрузка событий переходов Timer1 из кольцевого буфера.
  for (uint8_t k = 0; k < EV_CAP; ++k) {
    PhaseEvent ev;
    bool has = false;
    noInterrupts();
    if (evTail != evHead) {
      ev.phase  = evBuf[evTail].phase;
      ev.bits   = evBuf[evTail].bits;
      ev.step   = evBuf[evTail].step;
      ev.target = evBuf[evTail].target;
      ev.ocr    = evBuf[evTail].ocr;
      ev.tsMs   = evBuf[evTail].tsMs;
      evTail = (evTail + 1) & EV_MASK;
      has = true;
    }
    interrupts();
    if (!has) break;

    Serial.print(F("EV "));
    Serial.print(phaseName(ev.phase));
    Serial.print(' ');
    printBits(ev.bits);
    Serial.print(F(" STEP="));  Serial.print(ev.step);
    Serial.print('/');          Serial.print(ev.target);
    Serial.print(F(" OCR1A=")); Serial.print(ev.ocr);
    Serial.print(F(" T="));     Serial.println(ev.tsMs);
  }

  // 3. Необязательная трассировка счётчика тиков (TRACE 1).
  if (g_trace) {
    Engine e; Phase p; uint8_t cur, tgt; uint16_t ocr; uint32_t ts;
    noInterrupts();
    e = g_engine; p = g_phase; cur = g_tickInPhase; tgt = g_phaseTarget; ocr = g_activeOcr; ts = g_msTicks;
    interrupts();
    if (e == ENG_TICK && g_mode == MODE_AUTO && p <= PH_RED_YELLOW &&
        (p != (Phase)lastTracePhase || cur != lastTraceTick)) {
      lastTracePhase = (uint8_t)p;
      lastTraceTick  = cur;
      Serial.print(F("TICK "));
      Serial.print(phaseName((uint8_t)p));
      Serial.print(' ');          Serial.print(cur);
      Serial.print('/');          Serial.print(tgt);
      Serial.print(F(" OCR1A=")); Serial.print(ocr);
      Serial.print(F(" T="));     Serial.println(ts);
    }
  }

  // 4. Кнопка: атомарный разбор очереди IRQ или честный POLL (с отпусканием 50 мс).
  uint32_t now = readMsAtomic();
  if (g_inputMode == IN_IRQ) {
    uint8_t q = 0; uint32_t btnTs = 0, rawCopy = 0, ignCopy = 0, bDt = 0, bTs = 0, relTs = 0;
    bool relEvt = false;
    noInterrupts();
    if (isrBtnQueue > 0) { q = 1; isrBtnQueue--; btnTs = isrBtnTsMs; }
    if (g_relPending)    { relEvt = true; relTs = g_relTsMs; g_relPending = false; }
    rawCopy = isrRawEdges; ignCopy = isrIgnoredEdges;
    bDt = isrLastBounceDt; bTs = isrLastBounceMs;
    interrupts();

    if (q)      handleButtonEvent(btnTs);
    if (relEvt) { Serial.print(F("BTN REL ")); Serial.println(relTs); }

    if (ignCopy != lastReportedIgn && (uint32_t)(now - lastBouncePrint) >= 50) {
      lastReportedIgn = ignCopy;
      lastBouncePrint = now;
      Serial.print(F("BOUNCE RAW=")); Serial.print(rawCopy);
      Serial.print(F(" IGN="));       Serial.print(ignCopy);
      Serial.print(F(" DT="));        Serial.print(bDt);
      Serial.print(F("MS T="));       Serial.println(bTs);
    }
  } else {
    bool pinHigh = (PIND & _BV(PD2)) != 0;
    uint32_t dtTick = (uint32_t)(now - pollLastTickMs);
    pollLastTickMs = now;

    if (pollArmed) {
      if (pinHigh != pollLastRaw) {
        pollLastRaw  = pinHigh;
        pollChangeMs = now;
      }
      if (!pinHigh && (uint32_t)(now - pollChangeMs) >= DEBOUNCE_PRESS_MS) {
        pollArmed        = false;
        pollHighStableMs = 0;
        handleButtonEvent(now);
      }
    } else {
      if (pinHigh) {
        pollHighStableMs += dtTick;
        if (pollHighStableMs >= DEBOUNCE_RELEASE_MS) {
          pollArmed        = true;
          pollLastRaw      = true;
          pollHighStableMs = 0;
          Serial.print(F("BTN REL "));
          Serial.println(now);
        }
      } else {
        pollHighStableMs = 0;
      }
    }
  }
}
