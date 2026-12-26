# NANO-P03-AS-G v0.1 — Универсальный терморегулятор и PID-регулятор (Atmel Studio 7 / Bare-Metal C)

Реализация раздела **P03** в рамках **Прохода 2** курса `ZYA0031 IoT Training Kit` (`Arduino-Nano`, **ATmega328PB**, `16 МГц`) — **чистый модульный C99 (`AVR-GCC`) без `Arduino Core`, без `Wire.h`, без `HardwareSerial` и без `EEPROM.h`**.

Прошивка подтверждена на реальном стенде (**`PASS=26 | FAIL=0 | SKIP=0`**), сокращает расход **`SRAM` на 44% (`683` Б против `1219` Б)** и **`Flash` на 1844 Б (`28236` Б против `30080` Б)**, аппаратно отключает `Timer0` (`PRR0=0x34`) и **работает напрямую с единым набором настольных GUI (`Python` / `C#` / `C++ Qt`) из `Arduino-IDE/P03/GUI/` без единой правки**.

## Документация, отчёты и подтверждённые результаты

* [**Сравнительный инженерный отчёт (`COMPARISON.md`)**](COMPARISON.md) / [**Word A4 с графиками (`docs/NANO-P03_Arduino_vs_BareMetal_Comparison.docx`)**](docs/NANO-P03_Arduino_vs_BareMetal_Comparison.docx) — детальное сравнение `Arduino IDE (P03 v0.3)` vs `Atmel Studio Bare-Metal C (AS-G v0.1)` и разбор архитектуры **«Протокол как контракт: один GUI для разных прошивок»**.
* [**Журнал результатов (`RESULTS.md`)**](RESULTS.md) и [**подтверждённый лог стенда (`logs/p03_as_g_20261226_054030.log`)**](logs/p03_as_g_20261226_054030.log) — `PASS=26 | FAIL=0 | SKIP=0`.
* [**Воспроизведение (`REPRODUCE.md`)**](REPRODUCE.md) — сборка в Atmel/Microchip Studio 7, `Build-And-Test-AS.cmd`, `Makefile` и запуск единого GUI.
* **Спецификация протокола `THERM/1` и руководства GUI:** в соседней папке [`../../Arduino-IDE/P03/`](../../Arduino-IDE/P03/README.md).

## Структура папки `NANO-P03-AS-G/`

```text
NANO-P03-AS-G/
├── README.md                                          # этот обзор, таблица сравнения и перемычки ZYA0031
├── COMPARISON.md                                      # инженерное сравнение Arduino IDE vs Bare-Metal C + единый GUI
├── REPRODUCE.md                                       # воспроизведение в Atmel Studio 7, Makefile, PowerShell и GUI
├── RESULTS.md                                         # подтверждённые замеры Flash/SRAM, регистры и статус 26/26 PASS
├── .gitignore
├── NANO-P03-AS-G.atsln                                # решение Atmel Studio 7 / Microchip Studio 7
├── Build-And-Test-AS.cmd                              # двойной клик (Windows): сборка + avr-size + прошивка + 26 тестов
├── Build-And-Test-AS.ps1                              # PowerShell-скрипт сборки и автотеста
├── docs/
│   ├── NANO-P03_Arduino_vs_BareMetal_Comparison.docx  # сравнительный отчёт (Word A4, графики 300 DPI)
│   └── img/
│       ├── p03_arduino_vs_baremetal_chart.png         # диаграмма Flash / SRAM / свободного стека
│       └── p03_therm1_contract_architecture.png       # схема «Протокол как контракт THERM/1»
├── logs/
│   └── p03_as_g_20261226_054030.log                   # реальный лог стенда (COM4, PASS=26 | FAIL=0 | SKIP=0)
└── NANO-P03-AS-G/
    ├── NANO-P03-AS-G.cproj                            # проект Atmel Studio 7 (ATmega328PB, C99, -Os -flto -lm)
    ├── Makefile                                       # автономная сборка avr-gcc + avrdude
    ├── config.h                                       # пины ZYA0031, ConfigData и перечисления
    ├── hal_328pb.h / hal_328pb.c                      # Urboot r2 (.init0), PRR0/PRR1=0x34, ACSR=0x80, PORTE, WDT (sts), T1..T4, INT0, EEPROM CRC8
    ├── uart0.h / uart0.c                              # bare-metal USART0 115200 + PROGMEM + форматтеры без printf
    ├── twi0_rtc.h / twi0_rtc.c                        # bare-metal TWI0 100 кГц + DS1307Z с таймаутом
    ├── adc_sensors.h / adc_sensors.c                  # ADC1 (RN1 NTC), 1.1 В Bandgap (VCC), ADC8 (30 мс AREF + DS40001906)
    ├── controller.h / controller.c                    # PLANT, ONOFF, PID, AUTOTUNE (ZN/TL), задержки, SOAK/RAMP/SCHED, Runaway
    ├── protocol.h / protocol.c                        # парсер THERM/1 + бонусы TONOFF / THRESH / INFO
    └── main.c                                         # bare-metal main()
```

## Сводка сравнения с Arduino IDE (`P03 v0.3`)

| Показатель | Arduino IDE (`P03 v0.3`, `avr-gcc 7.3.0`) | Atmel Studio (`AS-G v0.1`, `avr-gcc 5.4.0`) | Выигрыш Bare-Metal |
|---|---|---|---|
| **Flash (`text + data`)** | `30 080` Б (`92.9%`) | **`28 236` Б (`87.2%`)** | **−1 844 Б** (+3 новых команды) |
| **SRAM (`data + bss`)** | `1 219` Б (`59.5%`) | **`683` Б (`33.3%`)** | **−536 Б (−44%)**, стек **`1 365` Б** |
| **Аппаратный `Timer0`** | Включён (`PRR0=0x04`) | **Выключен (`PRTIM0=1`, `PRR0=0x34`)** | `0` фоновых `TIMER0_OVF` |
| **Бонусы `THERM/1`** | `SP + HYST` | **`TONOFF <t_on> <t_off>`**, **`THRESH`**, **`INFO`** | Прямой ввод $T_{\text{вкл}}/T_{\text{выкл}}$ |
| **Настольные GUI** | `P03/GUI/` (`Python`, `C#`, `Qt`) | **Те же `P03/GUI/` (0 правок)** | Единый контракт **`THERM/1`** |
| **Автотест на железе** | `PASS=24 \| FAIL=0 \| SKIP=0` | **`PASS=26 \| FAIL=0 \| SKIP=0`** | `100%` подтверждение |

## Карта перемычек Dupont на `ZYA0031` (идентична `P03`)

| Модуль `ZYA0031` | Разъём | Пин Nano (`ATmega328PB`) | Роль |
|---|---|---|---|
| **Термистор `RN1 10K/NTC`** | **`JP21-1`** | **`A1`** (`PC1 / ADC1`) | Датчик температуры (`DIDR0 \|= ADC1D`) |
| **Красный `LED4`** | **`JP12-3`** | **`D9`** (`PB1 / OC1A`) | **`OUT1` — Нагрев** (`Timer1` Fast PWM `250 Гц` / `SLOW` / `RELAY`) |
| **Зелёный `LED2`** | **`JP12-1`** | **`D10`** (`PB2 / OC1B`) | **`OUT2` — Охлаждение** (`1C`/`2HC`) или **Ступень 2** (`2ST`) |
| **Жёлтый `LED3`** | **`JP12-2`** | **`D8`** (`PB0`) | **Активный элемент / статус** (ровно = `ACT`, `500 мс` = задержка/`ATUNE`, `150 мс` = `FAULT`) |
| **Кнопка `SW1`** | **`JP1-1`** | **`D2`** (`PD2 / INT0`) | `RUN/STOP` или квитирование аварии `ACK` |
| *(Опц.)* `DS1307Z` / `LS1` | `JP23-3/2`, `JP7-1` | `A4/A5`, `D3` | Суточное расписание `SCHED` / зуммер `BEEP 0\|1` |
