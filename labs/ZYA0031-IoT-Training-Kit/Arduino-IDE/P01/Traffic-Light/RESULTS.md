# NANO-P01 — журнал результатов и границы проверки

## 1. Сводка статусов

| Этап | Статус | Основание |
|---|---|---|
| Прогон `TRAFFIC/1` (v0.1, `millis()` + `INT0 FALLING`) | `USER LOG` | [logs/traffic_v1_uart_2026-12.txt](logs/traffic_v1_uart_2026-12.txt) (`0 → 56299 мс`) |
| Компиляция `NANO_P01_TrafficUnified.ino` (`TRAFFIC/2`, v0.2) | `BUILD PASS` | `arduino-cli 1.5.2-rc.1`: **Flash `10392` Б (32% / 32384 Б)**, **SRAM `687` Б (33% / 2048 Б, свободно 1361 Б)** |
| Автотест `Run-P01Tests.ps1` на реальной плате (`COM4`, `115200`) | `PASS 41/41` | [logs/p01_traffic2_20261224_172232.log](logs/p01_traffic2_20261224_172232.log) (`PASS=41 \| FAIL=0 \| SKIP=0`) |
| Нативный GUI `C++/Qt 6.8.3` (`TrafficControl.exe`, MSVC x64) | `BUILD + CTEST + HW PASS` | Собрано через `CMake` + `Package-TrafficControl.ps1`; проверены 4 режима (`AUTO`, `MANUAL`, `NIGHT`, `FAULT`) на реальной Nano |
| Клиенты `C# WinForms` и `Python / Tkinter` | `UNIT TEST PASS` | C# self-test на PowerShell 5.1; Python `unittest` (`5/5 OK`); см. [../GUI/README.md](../GUI/README.md) |
| Измерения `Saleae Logic 2` (фронты `D2/D4/D7/D8`, перекос, дребезг) | `NOT RUN` | Контрольные точки зафиксированы в [README.md](README.md) |

---

## 2. Разбор реального автотеста `TRAFFIC/2` (v0.2, `PASS=41 | FAIL=0 | SKIP=0`)

Исходный файл: [logs/p01_traffic2_20261224_172232.log](logs/p01_traffic2_20261224_172232.log) (`2026-12-24 17:22:40 +03:00`, PowerShell `7.6.11`, `arduino-cli 1.5.2-rc.1`, `COM4 @ 115200 8N1`).

### Ресурсы компиляции (`MiniCore:avr:328`, `variant=modelPB`, `16 MHz`, `LTO=Os_flto`, `Urboot UART0`)
- **Flash:** `10392` байт (32% из `32384` байт)
- **SRAM:** `687` байт (33% из `2048` байт; остаток `1361` байт для стека и локальных переменных)

### Пройденные этапы (все 41 проверка — `PASS`)
1. **Сборка и загрузка (`Шаг 0`):** компиляция `exit code = 0`, прошивка на `COM4` `exit code = 0`.
2. **Старт и регистры (`Шаг 1`):** баннер `TRAFFIC/2`, стартовый `STATE TICK AUTO GREEN 001 CNT=0/4 OCR1A=62499 BASE=1000 R=4:2:2:1 BLINK=3x400`, регистры `TCCR1A=0x00 TCCR1B=0x0C OCR1A=0xF423 TIMSK1=0x02 | TCCR2A=0x02 TCCR2B=0x04 OCR2A=249 TIMSK2=0x02 | EICRA=0x02 EIMSK=0x01`.
3. **`ENGINE TICK` 4:2:2:1 + `GREEN_BLINK` + `TRACE 1` (`Шаг 2`):** при `BASE 250` получено 12 строк `TICK`; длительности `GREEN = 1000 мс`, `YELLOW = 500 мс`, `RED = 500 мс`, `RED_YELLOW = 250 мс` (все с допуском `±3 мс`, `OCR1A=15624`); `GREEN_BLINK` — 6 полушагов (`OCR1A=24999`).
4. **`ENGINE TICK` 2:1:4:1, `BLINK 0` (`Шаг 3`):** `GREEN = 500 мс`, `YELLOW = 250 мс`, `RED = 1000 мс`, `RED_YELLOW = 250 мс`.
5. **`ENGINE DIRECT` 2:1:4:1 (`/1024`, `Шаг 4`):** `TCCR1B=0x0D`, без субсчётчика (`TGT=1`), динамическая смена `OCR1A`: `GREEN=7812` (`500 мс`), `YELLOW=3905` (`250 мс`), `RED=15624` (`1000 мс`), `RED_YELLOW=3905` (`250 мс`).
6. **Защита 16-битного предела `DIRECT <= 4194 мс` (`Шаг 5`):** `BASE 1000` при `2:1:4:1` (`4000 мс`) принято; `RATIO 8 4 4 2` (`8000 мс`) отклонено с `ERR RANGE_OR_DIRECT_MAX_4194MS`.
7. **Автономность `STALL 3000` (`Шаг 6`):** зафиксированы `STALL BEGIN` / `STALL END`, после разблокировки выгружено `EV = 6` событий переключения с **`DROP=0`**.
8. **Режимы `NIGHT`, `FAULT`, `MANUAL`, `NEXT`, `BTN` (`Шаг 7`):**
   - `NIGHT`: полупериод `500 мс`, `OCR1A=31249`.
   - `FAULT`: полупериод `250 мс`, `OCR1A=15624`.
   - `MANUAL`: аппаратный `Timer1` остановлен (`TCCR1B=0x00`, `TIMSK1=0x00`); `NEXT` перевёл `RED → RED_YELLOW`, программный `BTN` перевёл `RED_YELLOW → GREEN`.
9. **Защита UART-парсера (`Шаг 8`, 10 негативных тестов):** корректные `ERR RANGE_10_1000`, `ERR RANGE_1_255`, `ERR MODE`, `ERR INPUT`, `ERR ENGINE`, `ERR BLINK_FMT`, `ERR BLINK_RANGE`, `ERR RANGE_0_3000`, `ERR COMMAND`, `ERR LONG_LINE` (строка 70 байт).
10. **Физическая кнопка `SW1` (`Шаг 9`):** зафиксированы 2 нажатия и 2 подтверждённых отпускания (`BTN ACC=2`, `BTN REL=2`, `BOUNCE=0`), ложного двойного срабатывания на отпускании нет.

> **Граница проверки:** все временные интервалы в этом логе измерены по меткам аппаратного `Timer2` (`1.000 мс`, 16 МГц кварц), переданным по UART0, и не заменяют прямой захват электрических фронтов на выводах `D2/D4/D7/D8` анализатором `Saleae Logic 2` (`NOT RUN`).

---

## 3. Разбор раннего UART-лога `TRAFFIC/1` (v0.1, предпосылка для v0.2)

Исходный файл: [logs/traffic_v1_uart_2026-12.txt](logs/traffic_v1_uart_2026-12.txt) (110 строк).

- Два полных цикла `AUTO` без пропусков по меткам `millis()`: `0 → 13400 мс` и `13400 → 26800 мс`; `NIGHT` (`500 мс`), `FAULT` (`250 мс`).
- Наблюдения по кнопке `SW1` (`RAW = 7`, `ACC = 6`):
  1. `RAW 7` без `BTN ACC 7` (после `49899 мс`) — сработало окно подавления дребезга нажатия (`40 мс`).
  2. `BTN ACC 3 → BTN ACC 4` через `145 мс` (`39072 → 39217 мс`) — проскок `AUTO → NIGHT` из-за дребезга **отпускания** `SW1` (нет RC-цепочки на `ZYA0031`).
- В **`TRAFFIC/2` (v0.2)** это закрыто подтверждением отпускания (`50 мс` стабильного `HIGH` в `Timer2`), переносом таймингов на `Timer1` + `Timer2` (`1.000 мс`) и прямой записью `PORTD`/`PORTB` (плюс опция атомарного `PORTC`).
