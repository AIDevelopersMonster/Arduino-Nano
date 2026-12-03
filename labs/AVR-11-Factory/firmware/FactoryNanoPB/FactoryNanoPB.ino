#include <avr/boot.h>
#include <util/atomic.h>
#include <Arduino.h>

// MiniCore 3.1.3, ATmega328PB, external 16 MHz, UART0 Urboot.
// Microchip AT15007 section 2.6: ten serial bytes at Z=0x0E..0x17.
static uint8_t uid[10];
static unsigned long cycle=0;

static void readUID() {
  for (uint8_t i=0; i<10; ++i) {
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      uid[i]=boot_signature_byte_get(0x0E+i);
    }
  }
}
static void printUID() {
  Serial.print(F("UID="));
  for (uint8_t i=0; i<10; ++i) {
    if (uid[i]<16) Serial.print('0');
    Serial.print(uid[i], HEX);
  }
}
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  readUID();
  Serial.print(F("KONTAKTS NANO PB v1.0 | "));
  printUID();
  Serial.println(F(" | READY"));
}
void loop() {
  digitalWrite(LED_BUILTIN,HIGH);
  delay(100);
  digitalWrite(LED_BUILTIN,LOW);
  delay(900);
  Serial.print(F("KONTAKTS NANO PB v1.0 | "));
  printUID();
  Serial.print(F(" | Cycle="));
  Serial.println(++cycle);
}
