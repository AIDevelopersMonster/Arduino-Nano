/*
 * KONTAKTS Nano PB | InfoBlink 1.1 | AVR-11B candidate
 * Arduino IDE + MiniCore 3.1.3, ATmega328PB, external 16 MHz, UART0 Urboot.
 * No external libraries. No EEPROM/fuse writes. PE0..PE3 are INPUT only.
 * Sources: Microchip AT15007 section 2.6; ATmega328PB port multiplexing;
 * MiniCore 3.1.3 pb-variant/pins_arduino.h; AVR-11A hardware results.
 */
#include <Arduino.h>
#include <avr/boot.h>
#include <avr/pgmspace.h>
#include <avr/eeprom.h>
#include <util/atomic.h>
#include <string.h>

#if !defined(__AVR_ATmega328PB__)
#error "Select ATmega328PB in MiniCore, not Arduino Nano ATmega328P"
#endif
#if F_CPU != 16000000UL
#error "Select the external 16 MHz factory profile"
#endif

static const uint8_t PE_MASK = 0x0F;
static const uint8_t SAMPLES = 16;
static const uint32_t URBOOT_CRC32 = 0x4422E520UL;
static uint8_t uid[10], sig[3], noPull[4], pullUp[4];
static uint8_t lf, hf, ef, lockBits;
static uint32_t cycle = 0, lastCycle = 0;
static bool ledOn = false;
static char command[16];
static uint8_t cmdLen = 0;
static bool cmdOverflow = false;

static void hex8(uint8_t n) {
  if (n < 16) Serial.print('0');
  Serial.print(n, HEX);
}
static void hex32(uint32_t n) {
  for (int8_t shift = 28; shift >= 0; shift -= 4)
    Serial.print((uint8_t)((n >> shift) & 0x0F), HEX);
}
static void printUID() {
  for (uint8_t i = 0; i < sizeof(uid); ++i) hex8(uid[i]);
}
static uint8_t signatureByte(uint16_t address) {
  uint8_t value;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    value = boot_signature_byte_get(address);
  }
  return value;
}
static void readIdentity() {
  for (uint8_t i = 0; i < 3; ++i) sig[i] = signatureByte(2U * i);
  for (uint8_t i = 0; i < sizeof(uid); ++i) uid[i] = signatureByte(0x0E + i);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    lf = boot_lock_fuse_bits_get(GET_LOW_FUSE_BITS);
    hf = boot_lock_fuse_bits_get(GET_HIGH_FUSE_BITS);
    ef = boot_lock_fuse_bits_get(GET_EXTENDED_FUSE_BITS);
    lockBits = boot_lock_fuse_bits_get(GET_LOCK_BITS);
  }
}
static bool uidSane() {
  bool allZero = true, allFF = true;
  for (uint8_t i = 0; i < sizeof(uid); ++i) {
    allZero &= uid[i] == 0;
    allFF &= uid[i] == 0xFF;
  }
  return !allZero && !allFF;
}
static uint32_t bootCRC32() {
  uint32_t crc = 0xFFFFFFFFUL;
  for (uint16_t address = 0x7E80; address < 0x8000U; ++address) {
    crc ^= pgm_read_byte_near(address);
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320UL : 0UL);
  }
  return crc ^ 0xFFFFFFFFUL;
}
static void samplePE(uint8_t *count) {
  for (uint8_t i = 0; i < 4; ++i) count[i] = 0;
  for (uint8_t n = 0; n < SAMPLES; ++n) {
    uint8_t value = PINE & PE_MASK;
    for (uint8_t i = 0; i < 4; ++i) count[i] += (value >> i) & 1;
    delayMicroseconds(250);
  }
}
static void scanPE() {
  DDRE &= (uint8_t)~PE_MASK;  // never drive PE as outputs
  PORTE &= (uint8_t)~PE_MASK;
  delay(10);
  samplePE(noPull);

  const uint8_t oldPUD = MCUCR & _BV(PUD);
  MCUCR &= (uint8_t)~_BV(PUD);
  PORTE |= PE_MASK;  // weak pull-ups only
  delay(10);
  samplePE(pullUp);

  PORTE &= (uint8_t)~PE_MASK; // leave all four pins high impedance
  if (oldPUD) MCUCR |= _BV(PUD);
}
static const __FlashStringHelper* boardHint() {
  if (pullUp[1] != SAMPLES) return F("UNKNOWN");
  if (pullUp[0] == 0) return F("CLASSIC_CANDIDATE");
  if (pullUp[0] == SAMPLES) return F("EXTENDED_CANDIDATE");
  return F("UNKNOWN");
}
static void printLevel(uint8_t n) {
  if (n == 0) Serial.print(F("LOW"));
  else if (n == SAMPLES) Serial.print(F("HIGH"));
  else Serial.print(F("MIXED"));
  Serial.print('('); Serial.print(n);
  Serial.print('/'); Serial.print(SAMPLES); Serial.print(')');
}
static void printPE() {
  scanPE();
  Serial.println(F("--- AUTOMATIC PORT E CHECK ---"));
  Serial.println(F("PIN  INPUT (HIGH samples)  INPUT_PULLUP (HIGH samples)"));
  for (uint8_t i = 0; i < 4; ++i) {
    Serial.print(F("PE")); Serial.print(i); Serial.print(F("  "));
    printLevel(noPull[i]); Serial.print(F("  "));
    printLevel(pullUp[i]); Serial.println();
  }
  Serial.print(F("BOARD_HINT=")); Serial.println(boardHint());
  Serial.println(F("WARNING: automatic input-only test, not PCB routing proof."));
  Serial.println(F("PE0/PE1 may be hardwired to GND/VCC."));
  Serial.println(F("HIGH with pull-up does not prove a free pin."));
  Serial.println(F("Verify board routing before using PE0/PE1 or TWI1."));
  Serial.println(F("Remove external wiring for board classification."));
  Serial.println(F("PE0..PE3 left INPUT, pull-ups OFF."));
}
static void printPassport() {
  readIdentity();
  const bool sigOK = sig[0] == 0x1E && sig[1] == 0x95 && sig[2] == 0x16;
  const bool fuseOK = lf == 0xFF && hf == 0xD7 &&
      (ef & 0x0F) == 5 && (lockBits & 0x3F) == 0x3F;
  const uint32_t crc = bootCRC32();
  uint16_t nonFF = 0;
  for (uint16_t i = 0; i < E2END + 1U; ++i)
    if (eeprom_read_byte((const uint8_t*)(uintptr_t)i) != 0xFF) ++nonFF;

  Serial.println();
  Serial.println(F("========================================"));
  Serial.println(F("KONTAKTS NANO PB | InfoBlink 1.1"));
  Serial.println(F("AVR-11B | Arduino IDE / MiniCore"));
  Serial.println(F("========================================"));
  Serial.println(F("--- READ FROM THIS DEVICE ---"));
  Serial.print(F("SIGNATURE=")); for (uint8_t i=0; i<3; ++i) hex8(sig[i]); Serial.println();
  Serial.print(F("UID=")); printUID(); Serial.println();
  Serial.print(F("UID_FORMAT=")); Serial.println(uidSane()?F("OK"):F("CHECK_REQUIRED"));
  Serial.print(F("LFUSE=")); hex8(lf);
  Serial.print(F(" HFUSE=")); hex8(hf);
  Serial.print(F(" EFUSE=")); hex8(ef);
  Serial.print(F(" LOCK=")); hex8(lockBits); Serial.println();
  Serial.print(F("FUSE_PROFILE=")); Serial.println(fuseOK?F("MATCH"):F("MISMATCH"));
  Serial.print(F("BOOT_CRC32=")); hex32(crc);
  Serial.print(F(" EXPECTED=")); hex32(URBOOT_CRC32);
  Serial.println(crc==URBOOT_CRC32?F(" MATCH"):F(" MISMATCH"));
  Serial.print(F("RESET_VECTOR=")); for (uint8_t i=0; i<4; ++i) hex8(pgm_read_byte_near(i)); Serial.println();
  Serial.print(F("EEPROM_NON_FF=")); Serial.print(nonFF); Serial.print('/');
  Serial.println((unsigned int)(E2END + 1U));
  Serial.print(F("PROFILE_CHECK="));
  Serial.println(sigOK && uidSane() && fuseOK && crc==URBOOT_CRC32?F("MATCH"):F("CHECK_REQUIRED"));
  Serial.println(F("EEPROM read only; not a write test."));

  printPE();

  Serial.println(F("--- MCU SPECIFICATION / PIN MAP ---"));
  Serial.println(F("ATmega328PB: AVR 8-bit, Flash 32768 B, SRAM 2048 B, EEPROM 1024 B"));
  Serial.println(F("Clock: external 16 MHz configured, not measured."));
  Serial.println(F("Reference: Urboot UART0, 384 B at 0x7E80..0x7FFF."));
  Serial.println(F("Reference fuses: FF D7 F5 FF, BOD 2.7V, EEPROM retain."));
  Serial.println(F("D0..D7 = PD0..PD7 | D8..D13 = PB0..PB5"));
  Serial.println(F("A0..A5 = PC0..PC5 | A6=PE2/D25 | A7=PE3/D26"));
  Serial.println(F("PE0=D23 | PE1=D24 | PCB routing-dependent"));
  Serial.println(F("UART0: D0 RX / D1 TX | UART1: D12 RX / D11 TX"));
  Serial.println(F("SPI0: D10 SS / D11 MOSI / D12 MISO / D13 SCK"));
  Serial.println(F("SPI1: A6 SS / A7 MOSI / A0 MISO / A1 SCK"));
  Serial.println(F("TWI0: A4 SDA / A5 SCL | TWI1: PE0 SDA / PE1 SCL"));
  Serial.println(F("ADC: 8 channels, 10-bit | PCINT0..27"));
  Serial.println(F("Timers: 0,2 8-bit; 1,3,4 16-bit"));
  Serial.println(F("PWM: D0,D1,D2,D3,D5,D6,D9,D10,D11 (mux conflicts possible)"));
  Serial.println(F("PE0: SDA1/ICP4/ACO/PCINT24 | PE1: SCL1/T4/PCINT25"));
  Serial.println(F("PE2: ADC6/SS1/ICP3/PCINT26 | PE3: ADC7/MOSI1/T3/PCINT27"));
  Serial.println(F("Additional peripheral functions are not electrically tested."));
  Serial.println(F("--- LIVE DIAGNOSTICS ---"));
  Serial.println(F("PB5/D13 LED: 100 ms ON, 900 ms OFF requested. Five startup reports only."));
  Serial.println(F("Observe LED visually. UART RX: send INFO or PE."));
  Serial.println(F("INFO=passport | PE=rescan | HELP=commands"));
  Serial.println(F("READY"));
}
static void runCommand() {
  command[cmdLen] = '\0';
  if (cmdOverflow) Serial.println(F("Command too long."));
  else if (!strcmp(command, "INFO") || !strcmp(command, "?")) printPassport();
  else if (!strcmp(command, "PE")) printPE();
  else if (!strcmp(command, "HELP")) Serial.println(F("INFO | PE | HELP"));
  else if (cmdLen) Serial.println(F("Unknown command. Type HELP."));
  cmdLen = 0; cmdOverflow = false;
}
void setup() {
  DDRE &= (uint8_t)~PE_MASK;
  PORTE &= (uint8_t)~PE_MASK;
  digitalWrite(LED_BUILTIN, LOW);
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  printPassport();
  lastCycle = millis();
}
void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (cmdLen || cmdOverflow) runCommand();
    } else {
      if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
      if (cmdLen < sizeof(command)-1) command[cmdLen++] = c;
      else cmdOverflow = true;
    }
  }
  const uint32_t now = millis();
  if (now - lastCycle >= 1000UL) {
    lastCycle = now;
    digitalWrite(LED_BUILTIN, HIGH); ledOn = true;
    if (cycle < 5) {
      Serial.print(F("ALIVE | UID=")); printUID();
      Serial.print(F(" | Cycle=")); Serial.print(++cycle);
      Serial.print(F(" | BOARD_HINT=")); Serial.println(boardHint());
      if (cycle == 5) {
        Serial.println(F("Startup check complete. LED continues blinking."));
        Serial.println(F("INFO=passport | PE=rescan | HELP=commands"));
      }
    }
  }
  if (ledOn && now - lastCycle >= 100UL) {
    digitalWrite(LED_BUILTIN, LOW); ledOn = false;
  }
}
