#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

static bool running = false, led = false;
static unsigned long onMs = 500, offMs = 500, changed = 0;
static char line[48];
static uint8_t used = 0;
static bool overflow = false;

void setLed(bool value) {
  led = value;
  digitalWrite(LED_BUILTIN, value ? HIGH : LOW);
  changed = millis();
}
void report() {
  Serial.print(F("STATE "));
  Serial.print(running ? F("RUN ") : F("STOP "));
  Serial.print(onMs);
  Serial.print(' ');
  Serial.print(offMs);
  Serial.print(' ');
  Serial.println(led ? F("ON") : F("OFF"));
}
bool duration(const char *s, unsigned long &out) {
  if (!s || !*s) return false;
  unsigned long n = 0;
  while (*s) {
    if (*s < '0' || *s > '9') return false;
    n = n * 10 + (*s++ - '0');
    if (n > 60000) return false;
  }
  if (n < 100) return false;
  out = n;
  return true;
}
void command(char *s) {
  char *cmd = strtok(s, " ");
  if (!cmd) return;
  if (!strcmp(cmd, "SET")) {
    unsigned long a, b;
    char *x = strtok(nullptr, " "), *y = strtok(nullptr, " ");
    if (!duration(x, a) || !duration(y, b) || strtok(nullptr, " ")) {
      Serial.println(F("ERR RANGE_OR_FORMAT"));
      return;
    }
    onMs = a; offMs = b;
    // Keep the current phase; the next edge uses the updated duration.
  } else {
    if (strtok(nullptr, " ")) { Serial.println(F("ERR FORMAT")); return; }
    if (!strcmp(cmd, "RUN")) {
      if (!running) { running = true; setLed(true); }
    } else if (!strcmp(cmd, "STOP")) {
      running = false; setLed(false);
    } else if (strcmp(cmd, "GET")) {
      Serial.println(F("ERR COMMAND")); return;
    }
  }
  report();
}
void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  setLed(false);
  Serial.begin(115200);
  Serial.println(F("BLINKCTRL/1"));
  report();
}
void loop() {
  // Bound serial work so that timing continues even under sustained input.
  for (uint8_t i = 0; i < 32 && Serial.available(); ++i) {
    char c = Serial.read();
    if (c == '\n') {
      if (overflow) Serial.println(F("ERR LONG_LINE"));
      else { line[used] = 0; command(line); }
      used = 0; overflow = false;
    } else if (c != '\r') {
      if (used < sizeof(line) - 1) line[used++] = c;
      else overflow = true;
    }
  }
  if (running && (unsigned long)(millis() - changed) >= (led ? onMs : offMs)) {
    setLed(!led);
    Serial.println(led ? F("LED ON") : F("LED OFF"));
  }
}
