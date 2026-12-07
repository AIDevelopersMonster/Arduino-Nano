# AVRPL/1 — протокол v0.1

USART0 38400 8N1; ASCII, LF. Запрос: seq (1..65535), пробел, команда, параметры. Числа decimal или 0xHEX. Ответ: seq OK [value] или seq ERR code. FRAME errors могут иметь seq=0. Один запрос в полёте. Максимум 95 байт перед LF. Никаких автоматических повторов W/M/C/F/H/L/P/STOP. При timeout или несовпадении seq закрыть соединение и считать состояние неизвестным.

| Команда | Аргументы | Семантика |
|---|---|---|
| INFO | — | AVRPL/1 ATmega328PB 16000000 |
| VERSION | — | 0.1.1 (версия firmware) |
| R | data address | Возвращает 0xNNNN, ширина из JSON |
| W | address value | Только разрешённые R/W; защитные биты сохранены |
| M | address mask value | Изменение выбранных разрешённых битов конфигурации; value subset mask |
| C | address mask | W1C: прямая запись маски, без read-modify-write |
| F | timer mask | FOC A=0x80, B=0x40; на Timer3/4 A запрещён |
| H | group 1/2/3 | TSM+PSRSYNC / PSRASY / оба, если не удерживается |
| L | — | GTCCR=0, общий запуск |
| P | group 1/2/3 | Сброс предделителя без удержания; запрещён при TSM |
| MARK | 0/1 | D7 LOW/HIGH |
| STOP | — | CS/COM=0, GTCCR=0, контролируемые GPIO входы |

Например 1 INFO; 2 R 0x44; 3 W 0x44 0x42; 4 C 0x35 0x01. Числа адресов данных не равны I/O operand: TIFR0 data 0x35 -> OUT 0x15. Контрпример: W 0x35 1 запрещён, правильная команда C. TCCR0B/TCCR2B FOC — отдельная F, не сохранять как обычный бит.

При W/M ответа с прочитанным значением недостаточно для проверки физического вывода; TCNT может измениться между записью и чтением. ICR writable только при CTC12 и CS=0. TIMSK/PRR/ASSR read-only. D0/D1/D7 защищены. Не допускается одновременный COM3B/COM4B. Неподдерживаемые modes/PE external reject. Защита действует в прошивке, а не только GUI.

CRC, BATCH, SNAPSHOT как единственная MCU-команда, IRQ, PWM и OCM explicit arming — будущие расширения, не заявлять реализованными.
