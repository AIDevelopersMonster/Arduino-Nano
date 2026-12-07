# Functional model checks — Timer2 v1.0

The exact JavaScript core embedded in index.html was executed without a DOM before publication. 12/12 assertions PASS. Browser interaction and real hardware not tested. No timing certification.

- PASS: Normal wrap and W1C
- PASS: /32: 1 kHz
- PASS: /128: 250 Hz
- PASS: Dual compare /64 and phase
- PASS: Async one second
- PASS: ASSR independent pending + two raw edges
- PASS: Async busy progresses with CS=0
- PASS: PSRASY leaves synchronous reference untouched
- PASS: CS stop and resume
- PASS: Unreachable OCR2B
- PASS: GPIO and DDR
- PASS: External oscillator selection is not T2 event count

Limitations: Normal/CTC only; asynchronous transfers idealized at two source edges; invalid busy writes rejected (hardware outcome unspecified); exact register/compare timing, oscillator start-up, PRR/TSM, PWM/IRQ, and asynchronous PSRASY latency excluded. Reference prescaler is a teaching state only.
