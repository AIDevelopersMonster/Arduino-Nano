# NANO-P03 — Универсальный термостат и PID-регулятор (`ZYA0031`, ATmega328PB, `THERM/1`)

**Редакция v0.4 (26.12.2026) — кандидат на аппаратную проверку.** Исходники исправлены; регрессионные тесты на ПК пройдены. AVR-сборка и повторный аппаратный прогон ещё не выполнены. Результаты 24/24, Flash/SRAM и DOCX относятся к исторической v0.3. См. [изменения и критерии приёмки](V04-REGRESSION.md).

Практическая работа раздела **P03** курса `ZYA0031 IoT Training Kit` (`Arduino-Nano`, **ATmega328PB**, `16 МГц`, MiniCore, Urboot `UART0 115200`).  
Впервые одновременно задействует **все 4 пользовательских таймера `ATmega328PB`** (`Timer1`, `Timer2`, **`Timer3`**, **`Timer4`**), `ADC1` (`RN1 10K/NTC`), самодиагностику (`VCC` через `1.1 В Bandgap` + температуру кристалла `ADC8`), `EEPROM` с `CRC8`, часы `DS1307Z` (`TWI0`) и сторожевой `WDT` Fail-Safe (`2 с`).

Репозиторий содержит **только исходники, файлы тулчейнов, автотест, текстовые логи и документацию** — без кэшей сборки и бинарных артефактов.

## Структура папки `P03/`

```text
P03/
├── README.md                                  # этот обзор, карта перемычек ZYA0031 и статус
├── PROTOCOL.md                                # полная спецификация протокола THERM/1 (v0.4)
├── REPRODUCE.md                               # воспроизведение любым тулчейном (IDE / CLI / PlatformIO / Make / CMake / .NET / Python)
├── RESULTS.md                                 # журнал результатов (24/24 PASS), хронология отладки v0.1 → v0.3 и чек-лист Saleae
├── USER_GUIDE.md                              # руководство пользователя (Python GUI, кнопки, 7 примеров, ограничения v0.3)
├── PROGRAMMER_GUIDE.md                        # руководство программиста (архитектура 328PB, T1..T4, ADC8/AREF, PID/AUTOTUNE)
├── V04-REGRESSION.md                          # изменения, host-тест и повторная аппаратная проверка
├── tests/test_control_logic.py                 # тест функций прошивки на ПК
├── .gitignore
├── docs/
│   ├── NANO-P03_USER_GUIDE.docx               # руководство пользователя (Word A4)
│   └── NANO-P03_PROGRAMMER_GUIDE.docx         # руководство программиста (Word A4)
├── logs/
│   ├── p03_therm1_20261225_161925.log         # прогон v0.1 (диагностика AREF/ADC8, ACSR, EEPROM)
│   ├── p03_therm1_20261225_162958.log         # прогон v0.2 (оптимизация Flash, EEPROM + SW1 PASS)
│   └── p03_therm1_20261225_182635.log         # финальный прогон v0.3 (PASS=24 | FAIL=0 | SKIP=0)
├── NANO_P03_ThermostatPID/
│   ├── NANO_P03_ThermostatPID.ino             # единый скетч THERM/1 v0.4 (AVR-сборка NOT RUN)
│   ├── sketch.yaml                            # профиль arduino-cli (default_fqbn)
│   ├── platformio.ini                         # сборка в PlatformIO (UART + USBasp)
│   ├── Makefile                               # сборка/прошивка через arduino-cli + avrdude
│   ├── arduino-cli.txt                        # однострочник PowerShell
│   ├── Run-P03Tests.ps1                       # автотест 24 проверок по UART0
│   └── Run-P03Tests.cmd                       # лаунчер автотеста для Windows
└── GUI/
    ├── README.md                              # сравнение клиентов и известные ограничения v0.3
    ├── .gitignore
    ├── Python/                                # Python 3 + Tkinter (3 вкладки, живой график, unittest 5/5 OK)
    ├── CSharp/                                # WinForms (PowerShell 5.1 / csc.exe / .NET 8 .csproj)
    └── Qt/                                    # C++17 / Qt 5–6 (CMakePresets, qmake, MSVC packaging, protocol_test PASS)
```

## Быстрый старт

1. **Руководство пользователя (Python GUI, все кнопки, 7 примеров, ограничения `v0.3`):** [`USER_GUIDE.md`](USER_GUIDE.md) / [`docs/NANO-P03_USER_GUIDE.docx`](docs/NANO-P03_USER_GUIDE.docx).
2. **Воспроизведение любым тулчейном:** [`REPRODUCE.md`](REPRODUCE.md).
3. **Архитектура `ATmega328PB` и прошивки:** [`PROGRAMMER_GUIDE.md`](PROGRAMMER_GUIDE.md) / [`docs/NANO-P03_PROGRAMMER_GUIDE.docx`](docs/NANO-P03_PROGRAMMER_GUIDE.docx) и [`PROTOCOL.md`](PROTOCOL.md).
4. **Подтверждённые результаты (`PASS=24 | FAIL=0 | SKIP=0`):** [`RESULTS.md`](RESULTS.md) и [`logs/`](logs/).
5. **Инструкции для каждого GUI-клиента:** [`GUI/README.md`](GUI/README.md), [`GUI/Python/README.md`](GUI/Python/README.md), [`GUI/CSharp/README.md`](GUI/CSharp/README.md), [`GUI/Qt/README.md`](GUI/Qt/README.md).

## Карта перемычек Dupont на `ZYA0031` (и индикация светофора)

| Модуль `ZYA0031` | Разъём | Пин Nano (`ATmega328PB`) | Роль и индикация |
|---|---|---|---|
| **Термистор `RN1 10K/NTC`** | **`JP21-1`** | **`A1`** (`PC1 / ADC1`) | Датчик температуры (`5V → RN1 → R17 10K → GND`, `DIDR0 \|= ADC1D`) |
| **Светофор `LED4` (красный)** | **`JP12-3`** | **`D9`** (`PB1 / OC1A`) | **`OUT1` — Нагрев** (16-бит аппаратный ШИМ `250 Гц` / `SLOW_PWM` / `RELAY`) |
| **Светофор `LED2` (зелёный)** | **`JP12-1`** | **`D10`** (`PB2 / OC1B`) | **`OUT2` — Охлаждение** (`1C`/`2HC`) или **Ступень 2 / Форсаж** (`2ST`) |
| **Светофор `LED3` (жёлтый)** | **`JP12-2`** | **`D8`** (`PB0`) | **Включение активного элемента:** ровно при `ACT=1`; медл. `500 мс` при задержке/`AUTOTUNE`; быстро `150 мс` при `FAULT` |
| **Кнопка `SW1`** | **`JP1-1`** | **`D2`** (`PD2 / INT0`) | Пуск / Стоп (`RUN/STOP`) или квитирование аварии `FAULT` |
| *(Опц.)* Часы `DS1307Z` | `JP23-3 / 2` | `A4 / A5` (`TWI0`) | Суточное расписание уставок `PROG SCHED` |
| *(Опц.)* Зуммер `LS1` | `JP7-1` | `D3` (`PD3`) | Звуковая тревога / окончание выдержки (`BEEP 0\|1`) |

## Ключевые аппаратные и функциональные возможности

* **4 аппаратных таймера `ATmega328PB` одновременно:** `Timer1` (`ICR1=999`, `250 Гц` Fast PWM), `Timer2` (`1.000 мс`), **`Timer3`** (`Ts = 100..2000 мс`), **`Timer4`** (`10.000 мс` сетка `SLOW_PWM`, окно `1..30 с`).
* **Топологии и каскады:** `1H`, `1C`, `2HC` (`DEADBAND` + `INTERLOCK`), `2ST` (`BOOST`); `PWM`, `SLOW`, `RELAY`.
* **Алгоритмы:** `ONOFF`, `PID` (Derivative-on-Measurement, D-фильтр, Anti-Windup, Bumpless Transfer), `MANUAL`, релейный **`AUTOTUNE`** (Острёма–Хегглунда, ZN & Tyreus–Luyben).
* **Временны́е и защитные функции:** `START_DELAY`, `MIN_OFF`, `MIN_ON`, `INTERLOCK`, `PROG SOAK`, 4-шаговый `RAMP`, `PROG SCHED` (`DS1307Z`), Thermal Runaway, `EEPROM` с `CRC8`, `WDT` Fail-Safe (`2 с`), встроенная 2-порядковая тепловая модель `PLANT`.
* **Известные ограничения `v0.3`:** подробно зафиксированы в [`USER_GUIDE.md`](USER_GUIDE.md) (раздел 7) и [`GUI/README.md`](GUI/README.md).
