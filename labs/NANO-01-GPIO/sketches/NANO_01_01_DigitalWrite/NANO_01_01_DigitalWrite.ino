#define TEST_PIN 9
#define HALF_DELAY_US 500

void setup() {
    pinMode(TEST_PIN, OUTPUT);
    digitalWrite(TEST_PIN, LOW);
    noInterrupts();
}

void loop() {
    for (;;) {
        digitalWrite(TEST_PIN, HIGH);
#if HALF_DELAY_US > 0
        delayMicroseconds(HALF_DELAY_US);
#endif
        digitalWrite(TEST_PIN, LOW);
#if HALF_DELAY_US > 0
        delayMicroseconds(HALF_DELAY_US);
#endif
    }
}
