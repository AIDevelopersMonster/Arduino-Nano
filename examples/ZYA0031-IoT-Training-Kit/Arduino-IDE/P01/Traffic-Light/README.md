# NANO-P01 — Светофор и кнопка (`TRAFFIC/2`)

Практическая работа [прикладной лаборатории ZYA0031 IoT Training Kit](../../../README.md) · [Программа P00–P12](../../../COURSE.md) · [Источники](../../../SOURCES.md) · [Подраздел Arduino IDE](../../README.md) · [Корень P01](../README.md) · [Спецификация TRAFFIC/2](../PROTOCOL.md) · [Сборка любым тулчейном](../REPRODUCE.md) · [Настольные GUI](../GUI/README.md).

Второй проход на чистом C/AVR-GCC запланирован отдельно в [Atmel Studio / Microchip Studio](../../../Atmel-Studio/README.md) после завершения маршрута Arduino IDE.

## Статус

| Позиция | Статус | Основание / примечание |
|---|---|---|
| Базовый скетч `TRAFFIC/1` (v0.1) | `USER LOG` | Живая запись UART (`0 → 56299 мс`): [logs/traffic_v1_uart_2026-12.txt](logs/traffic_v1_uart_2026-12.txt) |
| Единый скетч `NANO_P01_TrafficUnified.ino` (`TRAFFIC/2`, v0.2) | `BUILD + HW TEST PASS` | `arduino-cli 1.5.2-rc.1`: **Flash `10392` Б (32%)**, **SRAM `687` Б (33%)** |
| Автотест `Run-P01Tests.ps1` / `.cmd` на реальной Nano (`COM4`) | `PASS 41/41` | `FAIL=0, SKIP=0` ([logs/p01_traffic2_20261224_172232.log](logs/p01_traffic2_20261224_172232.log)), включая 4 режима, `STALL 3000` и физическую `SW1` |
| Настольные клиенты (`../GUI/`) | `QT LIVE PASS / CS+PY UNIT PASS` | Собран и проверен на живой плате `C++/Qt 6.8.3` (`TrafficControl.exe`, 4 режима); см. [../GUI/README.md](../GUI/README.md) |
| Приборные измерения `Saleae Logic 2` (фронты `D2/D4/D7/D8`) | `NOT RUN` | Зафиксирован воспроизводимый чек-лист ниже |

## Состав папки

```text
Arduino-IDE/P01/Traffic-Light/
├── README.md
├── RESULTS.md
├── NANO_P01_TrafficUnified/
│   ├── NANO_P01_TrafficUnified.ino
│   ├── sketch.yaml
│   ├── platformio.ini
│   ├── Makefile
│   ├── arduino-cli.txt
│   ├── Run-P01Tests.ps1
│   └── Run-P01Tests.cmd
└── logs/
    ├── traffic_v1_uart_2026-12.txt
    └── p01_traffic2_20261224_172232.log
```

## Подключение на ZYA0031 (перемычки Dupont)

Проверено по принципиальной схеме `ZYA0031` (`Schematic diagram.pdf`, лист 1, `2021-08-20`):

| Модуль / разъём | Контакт | Цепь Nano (ATmega328PB) | Уровень / особенности |
|---|---|---|---|
| Кнопка `JP1` (`SW1`) | `JP1-1` | `D2` (`PD2 / INT0 / PCINT18`) | Активный `LOW`, внешняя подтяжка `R3 = 10 кОм` к `5V`; аппаратного RC-фильтра нет |
| Светофор `JP12` (`LED2`, зелёный) | `JP12-1` | `D4` (`PD4`) | Активный `HIGH`, `R6 = 330 Ом`, общий катод `GND` |
| Светофор `JP12` (`LED3`, жёлтый) | `JP12-2` | `D7` (`PD7`) | Активный `HIGH`, `R9 = 330 Ом`, общий катод `GND` |
| Светофор `JP12` (`LED4`, красный) | `JP12-3` | `D8` (`PB0`) | Активный `HIGH`, `R12 = 330 Ом`, общий катод `GND` |

Свободными остаются `UART0` (`D0/D1`), жёстко разведённый `JP35-1` (`D3 / INT1 / OC2B`), выходы `PWM/OC` (`D5`, `D6`, `D9`, `D10`, `D11`), `SPI` и `TWI`. `UNO` и `ESP8266` при работе с `Nano` должны быть сняты.

Альтернатива без межпортового перекоса: установить `#define TRAFFIC_PORTC_ATOMIC 1` и переставить `JP12` на `A0 (PC0)` / `A1 (PC1)` / `A2 (PC2)` — все три светодиода обновятся одной записью `PORTC`.

## Архитектура `TRAFFIC/2`

1. **`Timer1` (16-битный, CTC `WGM1=4`, TOP=`OCR1A`)** — автономный движок фаз (работает даже при блокировке CPU в `STALL`):
   - `ENGINE TICK` (`/256`, `16 мкс/тик`): фиксированный `OCR1A` (`BASE` 10–1000 мс) + программный счётчик соотношений `RATIO g y r ry` (до `255 с` на фазу).
   - `ENGINE DIRECT` (`/1024`, `64 мкс/тик`): динамическая запись `OCR1A` прямо в ISR без счётчика тиков (жёсткий предел фазы `4194 мс`).
   - Встроенное ГОСТ-мигание зелёного (`GREEN_BLINK`) также тактируется `Timer1`.
2. **`Timer2` (8-битный, CTC `WGM2=2`, `/64`, `OCR2A=249`)** — точный тик **`1.000 мс`** (`1000.000 Гц`) для меток времени и антидребезга, независимо от `Timer0` / `millis()`.
3. **`INT0` (`D2`, `FALLING`) + подтверждение отпускания в `Timer2`** — фронт нажатия ловится мгновенно даже внутри `STALL`, но повторный взвод кнопки (`ARMED`) происходит только после **`50 мс` устойчивого `HIGH`**, что устраняет ложное двойное срабатывание на отпускании.
4. **Прямой вывод `PORTD`/`PORTB` (или `PORTC`) и кольцевой буфер `evBuf[16]`** — никакого `Serial.print()` внутри ISR; переполнения считаются в `DROP=`.

Полная спецификация команд и ответов вынесена в [`../PROTOCOL.md`](../PROTOCOL.md).

## Сборка, загрузка и автотест

Подробные команды под **Arduino IDE**, **`arduino-cli` (`sketch.yaml`)**, **PlatformIO (`platformio.ini`)** и **`Makefile` / `avrdude`** собраны в [`../REPRODUCE.md`](../REPRODUCE.md).

Быстрая сборка и прошивка через `arduino-cli` из папки `NANO_P01_TrafficUnified/`:

```bash
arduino-cli compile .
arduino-cli upload -p COM4 .
```

Полный автопрогон 41 проверки (`Run-P01Tests.cmd` или PowerShell):

```powershell
.\Run-P01Tests.cmd -Port COM4
```

## Чек-лист приборной проверки (`Saleae Logic 2` — `NOT RUN`)

Физические измерения на выводах `D2/D4/D7/D8` логическим анализатором в рамках данной публикации не проводились; воспроизводимые контрольные точки:

1. **Пропорции и периоды (`Saleae Logic 2`, `2 MS/s`, `CH0=D2`, `CH1=D4`, `CH2=D7`, `CH3=D8`):** проверить соотношение `G:Y:R:RY` в `ENGINE TICK` (`±16 мкс` квант) и `ENGINE DIRECT` (`±64 мкс` квант), включая `RATIO 4 2 2 1` и `RATIO 2 1 4 1` при `BASE 250` / `BASE 1000`.
2. **Перекос фронтов:** сравнить переход `RED → RED_YELLOW` на `PORTD/PORTB` с `TRAFFIC_PORTC_ATOMIC=1` (`PORTC`).
3. **Дребезг `SW1`:** зафиксировать на `CH0 (D2)` пачки фронтов при нажатии и отпускании; убедиться в отсутствии ложного второго `BTN ACC` (ожидаются `BOUNCE RAW=... IGN=... DT=...MS T=...` и `BTN REL`).
4. **Автономность (`STALL 3000` при `BASE 250`):** подтвердить физическое переключение светодиодов во время паузы `loop()`, сохранённый захват `INT0` и выгрузку `EV` с `DROP=0` после `STALL END`.

## Видеоматериалы

- `NANO-P01.1` (Arduino IDE, `arduino-cli`, автотест `.cmd` и лог `41/41 PASS`): https://youtube.com/shorts/wa3_-ScBSR0
- Все видео курса: https://aidevelopersmonster.github.io/Arduino-Nano/videos/
