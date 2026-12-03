# AVR-11B — preliminary Port E observation, 2026-12-03

Operator supplied the InfoBlink UART output below and confirmed that PE0 and PE1 are separately exposed on this board.

```text
PIN  INPUT (HIGH samples)  INPUT_PULLUP (HIGH samples)
PE0  HIGH(16/16)  HIGH(16/16)
PE1  HIGH(16/16)  HIGH(16/16)
PE2  HIGH(16/16)  HIGH(16/16)
PE3  HIGH(16/16)  HIGH(16/16)
BOARD_HINT=EXTENDED_CANDIDATE
```

This is a successful passive read on the observed extended-layout board. The routing confirmation is the operator's observation, not an electrical continuity measurement. HIGH with pull-up does not prove a free pin. Active GPIO tests and a corresponding classic-layout test are pending. Full InfoBlink passport and independent Flash readback have not yet been supplied.

InfoBlink 1.2 simplifies presentation without changing the input-only sampling algorithm. It retains a warning about possible PE0/GND and PE1/VCC connections and the five-line startup heartbeat. Version 1.2 still requires a board test.
