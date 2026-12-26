# Руководство программиста — NANO-P02 (`NANO_P02_NightSleep`, протокол `NIGHT/1`)

**Проект:** KONTAKTS — Education · Research · Engineering (`ZYA0031 IoT Training Kit`)  
**Версия:** `v0.6` (`NIGHT/1`)  
**Целевой МК:** Microchip **ATmega328PB** (`16 МГц` внешний кварц, `MiniCore:avr:328`, `LTO=Os_flto`, `Urboot UART0 115200`)  
**Ресурсы базовой сборки (`arduino-cli 1.5.2-rc.1`, v0.5/v0.6):** Flash ~`16.7 КБ` (`~51%` от `32384` Б), SRAM ~`871 Б` (`42%` от `2048` Б).

---

## 1. Аппаратная архитектура и особенности `ATmega328PB` на Nano

### 1.1. Карта выводов и прямое управление портами

В прошивке не используются `digitalWrite()` / `delay()` в критических трактах — переключение светодиодов и зуммера идёт прямой записью в `PORTB`/`PORTD`:

| Макрос | Регистр / бит | Пин Nano | Внешняя цепь `ZYA0031` | Настройка в `setup()` |
|---|---|---|---|---|
| `MASK_RX` | `PD0` (`PCINT16`) | `D0` | `UART0 RX` (CH340) | Управляется `USART0`; `PCMSK2` включает `PCINT16` **только** в `PWR_DOWN` |
| `MASK_BTN` | `PD2` (`PCINT18`) | `D2` | `JP1-1` (`SW1`, активный `LOW`, `R3 = 10 кОм`) | `INPUT` без внутреннего pull-up; `PCINT18` активен всегда |
| `MASK_BEEP` | `PD3` | `D3` | `JP7-1` (`R4 = 1 кОм → Q1 SS8050 → LS1 + LED1`) | `OUTPUT LOW` сразу при старте (нет подтяжки базы на плате) |
| `MASK_G` | `PD4` | `D4` | `JP12-1` (`LED2`, зелёный, `330 Ом`) | `OUTPUT LOW` |
| `MASK_R` | `PB0` | `D8` | `JP12-3` (`LED4`, красный, `330 Ом`) | `OUTPUT LOW` |
| `MASK_Y` | `PB1` (`OC1A`) | `D9` | `JP12-2` (`LED3`, жёлтый, `330 Ом`) | `OUTPUT LOW`; в `SLEEP IDLE` переключается аппаратно через `COM1A0` |
| `MASK_LED_L` | `PB5` | `D13` | Бортовой светодиод `L` платы Nano | `OUTPUT LOW` против паразитной подсветки во сне |
| `ADC0` | `PC0` | `A0` | `JP14-1` (`RG1 10K5516` + `R11 10 кОм`) | `DIDR0 \|= _BV(ADC0D)` — цифровой входной буфер отключён |
| `SDA0 / SCL0` | `PC4 / PC5` | `A4 / A5` | `JP23-3 / JP23-2` (`DS1307Z`, `R22/R24 = 4.7 кОм`) | Аппаратный `TWI0` (`Wire`) с таймаутом `25 мс` |

### 1.2. Специфика `ATmega328PB`

1. **Два регистра управления питанием периферии (`PRR0` и `PRR1`):**
   - В `configurePowerReduction()` при старте отключаются неиспользуемые блоки `328PB`: `PRSPI0` в `PRR0` (`0x04`) и `PRUSART1 | PRTIM3 | PRTIM4 | PRSPI1 | PRTWI1 | PRPTC` в `PRR1` (`0x3D`).
   - Вторая шина `TWI1` (`PE0/PE1`) намеренно выключена и свободна для расширения.
2. **Порт `PORTE` (`NANO_328PB_PORTE_BROKEN_OUT`):**
   - При `#define NANO_328PB_PORTE_BROKEN_OUT 1` (платы Nano `328PB` с раздельно выведенными `PE0/PE1`) все четыре вывода `PE0..PE3` (включая `A6/A7`, ставшие цифровыми на `328PB`) переводятся в `INPUT_PULLUP` (`DDRE &= ~0x0F; PORTE |= 0x0F`), устраняя плавающие КМОП-входы во сне.
   - При `= 0` (клоны Nano по старой топологии `328P`, где `PE0 = GND`, `PE1 = 5V`) `PE0/PE1` удерживаются в `Hi-Z` без pull-up, а подтягиваются только `PE2/PE3`.
3. **Защита от утечек аналоговой части:**
   - `DIDR0 |= _BV(ADC0D)` устраняет сквозной ток цифрового входного триггера на `PC0`, когда напряжение делителя `RG1/R11` в сумерках держится около `VCC/2`.
   - `ACSR = _BV(ACD) | _BV(ACI)` полностью отключает аналоговый компаратор и сбрасывает его флаг прерывания (`ACSR = 0x80`).
   - Перед сном выполняется `adcPowerOff()` в строгом порядке даташита: сначала `ADCSRA &= ~_BV(ADEN)`, затем `PRR0 |= _BV(PRADC)`.
4. **Детектор отказа кварца `XFDCSR`:** выводится в `REGS` (в норме `0x00` при исправном внешнем кварце `16 МГц`).
5. **Захват `MCUSR` при работе под загрузчиком `Urboot`:**
   - Загрузчик MiniCore `Urboot` очищает `MCUSR` до передачи управления приложению, но сохраняет исходные флаги сброса в регистре `r2`.
   - Функция `captureUrbootResetFlags()` помещена в секцию `.init0` (`naked`, `used`) и сохраняет `r2` в переменную `g_urbootR2` в секции `.noinit` (`used`, `externally_visible` — обязательно для сохранности при `-flto`).
   - **Важно для Arduino-препроцессора:** блок `extern "C" { ... captureUrbootResetFlags ... }` размещён **после всех `enum`/`struct` перед `setup()`**, чтобы автогенератор прототипов `arduino-cli` не вставлял прототипы функций выше объявлений пользовательских типов.

---

## 2. Архитектура прошивки `NANO_P02_NightSleep.ino`

### 2.1. Конечный автомат (`OpMode` × `RunState` × `Phase`)

* **`OpMode`** (управляемый режим верхнего уровня): `OP_SMART`, `OP_AUTO`, `OP_NIGHT`, `OP_MANUAL`.
* **`RunState`** (текущее состояние исполнения):
  - `RUN_DAY_AUTO` — непрерывный цикл `AUTO` на `Timer1`, периодический опрос датчиков раз в `1000 мс`.
  - `RUN_WAKE_AUTO` — отработка `g_wakeCycles` полных циклов после пробуждения кнопкой `SW1`/`BTN`.
  - `RUN_NIGHT_SLEEP` — ночное мигание жёлтым (`500/500 мс`) в `HOLD`-ожидании либо внутри `runNightSleepLoop()`.
  - `RUN_MANUAL` — `Timer1` остановлен (`TCCR1B = 0`, `TIMSK1 = 0`), ручное пошаговое переключение.

### 2.2. Переходы строго на границе полного цикла

Чтобы светофор никогда не засыпал посреди горящего зелёного или красного и не давал ложной вспышки следующего `GREEN`:

1. **Из `DAY_AUTO` в ночь (`OP_SMART`):** опрос в `loop()` при `g_isNight == true` лишь взводит `g_nightPending = true` и печатает `EV NIGHT_PENDING`. В конце фазы `PH_RED_YELLOW` обработчик `ISR(TIMER1_COMPA_vect)` видит `g_nightPending`, **немедленно останавливает `Timer1`** (`stopTimer1Locked()`) и выставляет `g_nightCycleDone = true`. В `loop()` печатается `EV NIGHT_CYCLE_END` и выполняется вход в ночной сон.
2. **Из `WAKE_AUTO` после `N` циклов:** по завершении `PH_RED_YELLOW` в `ISR(TIMER1_COMPA_vect)` инкрементируется `g_cyclesDone`; при `g_cyclesDone >= g_wakeCycles` таймер сразу останавливается (без запуска следующего `PH_GREEN`), выставляется `g_cyclesJustFinished = true`, и `loop()` принимает решение `EV CYCLES_DONE NIGHT` или `EV CYCLES_DONE DAY`.

### 2.3. Распределение таймеров и прерываний

| Ресурс | Конфигурация | Назначение |
|---|---|---|
| **`Timer1`** (16-бит) | Активный цикл: CTC `WGM1=4`, `/256` (`16 мкс/тик`), `OCIE1A=1`<br>`SLEEP IDLE`: CTC `WGM1=4`, `/256`, **`COM1A0=1`**, `OCR1A=31249`, **`TIMSK1=0`** | Движок фаз `AUTO` / чисто аппаратный меандр `1.000 Гц` на `D9` без пробуждения CPU |
| **`Timer2`** (8-бит) | CTC `WGM2=2`, `/64`, `OCR2A=249`, `OCIE2A=1` | Точный тик `g_ms` (`1.000 мс`) + таймер подтверждения отпускания `SW1` (`50 мс` устойчивого `HIGH`) |
| **`Timer0`** (8-бит) | Системный тик Arduino Core | В `SLEEP IDLE` временно сбрасывается `TIMSK0 &= ~_BV(TOIE0)`, иначе `millis()` будит CPU каждую `1.024 мс` |
| **`WDT`** (`128 кГц` RC) | Только прерывание `WDIE=1, WDE=0`: `500 мс` (`PWRDOWN`) или `2.0 с` (`IDLE`) | Мигание жёлтым в `PWRDOWN` и редкая проверка наступления дня |
| **`PCINT2`** (`PCIE2`) | `PCMSK2 = MASK_BTN` (`0x04`); в `PWRDOWN` добавляется `MASK_RX` (`0x05`) | Асинхронное пробуждение из `Power-down` и захват спада `SW1` |

### 2.4. Кольцевой буфер событий `g_evBuf[16]`

Внутри `ISR` никогда не вызывается `Serial.print()`. Все события (`EV <PHASE>` и `EV CYCLE`) кладутся в `g_evBuf[16]` под запрещёнными прерываниями (`pushEventLocked()`) и выгружаются в `loop()` через `drainEvents()` с побайтовым копированием полей (без невалидного приведения `volatile`-структур). Переполнения учитываются в `g_evDrop`.

---

## 3. Критические низкоуровневые механизмы (подводные камни и решения)

### 3.1. Атомарная запись `WDTCSR` за 2 такта (`-Os -flto`)

Даташит ATmega328PB требует записать новое значение в `WDTCSR` строго в течение **4 тактов** после установки `WDCE | WDE`. Обычный C-код вида `WDTCSR |= WDCE | WDE; if (twoSec) WDTCSR = ...;` под `-Os -flto` легко превышает 4 такта — вторая запись игнорируется, и сторожевой таймер остаётся в режиме аппаратного сброса через `16 мс` (`WDE=1, WDP=000`).

В `startWdtIrq()` и `stopWdt()` значение `val` вычисляется **заранее**, а обе записи выполняются двумя подряд идущими инструкциями `sts` в inline-ассемблере (ровно 2 такта, с очисткой `WDIF` и `WDRF`):

```cpp
__asm__ __volatile__ (
  "sts %[wdt], %[wdce]\n\t"
  "sts %[wdt], %[val]\n\t"
  :
  : [wdt]  "i" (_SFR_MEM_ADDR(WDTCSR)),
    [wdce] "r" (wdce),
    [val]  "r" (val)
  : "memory"
);
```

### 3.2. Физика пробуждения по `UART0 RX` из `SLEEP_MODE_PWR_DOWN`

* В `SLEEP_MODE_PWR_DOWN` кварц `16 МГц` полностью остановлен; при спаде на `PD0 (PCINT16)` сначала отрабатывает задержка старта кварца (единицы миллисекунд), и только затем запускается `clk_IO`.
* Одиночный байт на `115200` бод длится **`87 мкс`** — к моменту запуска тактирования линия `RX` уже вернулась в `HIGH`, поэтому синхронизатор `PCINT16` может не зафиксировать событие, а `USART0` байт не примет.
* **Решение в `v0.6`:**
  1. Хост (GUI и `Run-P02Tests.ps1`) посылает **25-миллисекундный `UART Break`** (удержание `RX` в `LOW`: `BreakState = true` / `break_condition = True` / `setBreakEnabled(true)`).
  2. В `ISR(PCINT2_vect)` во сне при отпущенной `SW1` и активном `MASK_RX` однозначно выставляется `g_uartWakeFlag = true`.
  3. После выхода из `sleep_cpu()` функция `runNightSleepLoop()` дожидается возврата `PD0` в `HIGH` (окончания импульса Break, таймаут `60 мс`), выдерживает `8 мс` и очищает буфер `Serial` от возможного мусорного байта `0x00` (framing error); дополнительно `pollSerial()` отбрасывает символы `'\0'`.
  4. В режиме **`SLEEP IDLE`** кварц и `USART0` не останавливаются: `MASK_RX` не включается в `PCMSK2` (`0x04`), и процессор нативно просыпается по `USART0_RX_vect` без потери первого байта.

### 3.3. Разделение `HOLD` для управляющих команд и пассивного `SENSOR`

* Команды управления (`MODE`, `THRESH`, `RTC SET` и др.) сдвигают `g_uartHoldUntil = now + g_uartHoldMs`, не давая плате уснуть посреди диалога с оператором.
* Команда **`SENSOR`** является пассивным телеметрическим чтением и **`g_uartHoldUntil` не продлевает** — благодаря этому включённый автоопрос `SENSOR` (500 мс) в GUI не блокирует переход в реальный сон (`PWRDOWN` / `IDLE`) при затемнении фоторезистора `RG1`.
* Физическое нажатие `SW1` (аргумент `isPhysical = true` в `handleButtonPress()`) обнуляет `g_uartHoldUntil = 0`, обеспечивая немедленный возврат в сон после `N` циклов; программная команда `BTN` (`isPhysical = false`) сохраняет `HOLD` для детерминированных автотестов.

### 3.4. Работа с `ADC0` и `I2C / DS1307Z`

* **`readLdrReal()`:** включает `PRADC=0` и `ADEN=1` (делитель `/128` → `125 кГц`, опора `AVCC`), отбрасывает первое преобразование после включения АЦП, затем усредняет 4 выборки (`acc >> 2`).
* **Гистерезис:** переход `0 → 1` при `ldrVal <= g_ldrDarkTh`, обратный переход `1 → 0` при `ldrVal >= g_ldrLightTh`.
* **`DS1307Z` (`0x68`):** `Wire.setWireTimeout(25000, true)` предотвращает зависание при обрыве шины или отсутствии `CR2032`. Поддерживается чтение как 24-часового, так и 12-часового формата (`AM/PM`), проверка флага останова осциллятора `CH` (бит 7 регистра `0x00`), запись с запуском `CH=0` и управление регистром `0x07` (`0x10` = `1 Гц` `SQW/OUT`). При `RTC_ABSENT`/`RTC_HALTED` политика `POL_AND` автоматически деградирует до `g_isDark`.

---

## 4. Протокол `NIGHT/1` и алгоритм калибровки

Полная таблица всех 20 команд и форматов ответов вынесена в [`PROTOCOL.md`](PROTOCOL.md).

### Ключевые регулярные форматы (для парсеров клиентов)
* **`STATE` (20 токенов):**
  `STATE <OP> <RUN> <PHASE> <RYG> SLP=<S> POL=<P> NIGHT=<0|1> DARK=<0|1> RTCN=<0|1> LDR=<n> TH=<d>/<l> RTC=<t> WIN=<h1>-<h2> CYC=<c>/<n> BASE=<ms> BEEP=<0|1> WDT=<n> WAKES=<n> T=<ms>`
* **`SENSOR` (15 токенов):**
  `SENSOR RAW=<raw> LDR=<eff> SIMLDR=<v|-1> DARK=<0|1> TH=<d>/<l> RTC=<ST> <YYYY-MM-DD> <HH:MM:SS> SIMH=<h|-1> RTCN=<0|1> WIN=<h1>-<h2> POL=<P> NIGHT=<0|1> T=<ms>`
* **`EV`:** `EV <PHASE> <RYG> STEP=<a>/<b> T=<ms>`, `EV CYCLE <a>/<b> T=<ms>`, `EV CYCLES_DONE NIGHT|DAY T=<ms>`, `EV NIGHT_PENDING LDR=<n> T=<ms>`, `EV NIGHT_CYCLE_END LDR=<n> T=<ms>`, `EV SLEEP_ENTER PWRDOWN|IDLE LDR=<n> NIGHT=<0|1> T=<ms>`, `EV WAKE BTN|UART|DAY ...`.

### Формула автокалибровки гистерезиса `RG1` (едина во всех трёх GUI)
При замеренных точках `darkSample` и `lightSample` (при условии `lightSample - darkSample >= 20`):

$$\text{thDark} = \text{round}(\text{darkSample} + 0.35 \cdot (\text{lightSample} - \text{darkSample}))$$
$$\text{thLight} = \text{round}(\text{darkSample} + 0.65 \cdot (\text{lightSample} - \text{darkSample}))$$

Ширина окна гистерезиса составляет `30%` рабочего диапазона освещённости, симметрично защищая от дребезга как при наступлении сумерек, так и при рассвете.

---

## 5. Структура и сборка GUI-клиентов (`P02/GUI/`)

Все три клиента отделяют **чистый слой протокола** (покрытый автономными юнит-тестами без железа) от слоя UI и последовательного порта:

| Клиент | Слой протокола | Юнит-тест | Сборка / запуск |
|---|---|---|---|
| **Python / Tkinter** | `GUI/Python/night_gui.py` (`parse_line`, `calc_ldr_thresholds`, `normalize_port`, `find_sketch_dir`) | `python -m unittest discover -s GUI/Python/tests -v` (`6/6 OK`) | `python night_gui.py` (зависимость: `pyserial>=3.5`) |
| **C# WinForms** | `GUI/CSharp/NightControl.cs` (`NightProtocol`, `NightApp.SelfTest()`) | `powershell.exe -STA -File Start-NightControl.ps1 -SelfTest` | PowerShell 5.1 (без SDK), `Build-CSharp-Exe.cmd` (`csc.exe`) или `dotnet build` (`NightControl.csproj`) |
| **C++17 / Qt 5–6** | `GUI/Qt/protocol.h` (header-only, не зависит от Qt) | `g++ -std=c++17 protocol_test.cpp -o protocol_test && ./protocol_test` (`PASS`) или `ctest` | `CMakePresets.json` (`msvc-x64`, `mingw-release`, `linux-release`, `macos-release`), `Build-NightControl-MSVC.cmd`, `NightControl.pro` |

### Особенности взаимодействия GUI со спящей платой
1. При получении `EV SLEEP_ENTER ...` клиент выставляет флаг `sleeping = true` и **снимает чекбокс «Автоопрос SENSOR»**.
2. При отправке любой команды пользователем в состоянии `sleeping && sleepType == "PWRDOWN"` клиент сам генерирует `25 мс` `UART Break`, сбрасывает `sleeping = false` и отправляет команду через `90 мс`.
3. В Python и Qt клиентах вкладка «Прошивка» автоматически закрывает открытый COM-порт перед вызовом `arduino-cli` / `avrdude` и переподключает его при `exit code == 0`.

---

## 6. Расширение и сопровождение

### Добавление новой команды `NIGHT/1`
1. Добавить разбор в `handleCommand()` (`NANO_P02_NightSleep.ino`), соблюдая ограничение длины строки `63` байта и возврат `ERR ...` при неверных аргументах; если команда пассивная (read-only), исключить её из продления `g_uartHoldUntil`.
2. Обновить [`PROTOCOL.md`](PROTOCOL.md).
3. Добавить позитивный и негативный тесты в `Run-P02Tests.ps1`.
4. При изменении формата `STATE`/`SENSOR` синхронно обновить регулярные выражения и юнит-тесты в `Python/night_gui.py`, `CSharp/NightControl.cs` и `Qt/protocol.h`.

### Правила публикации в Git и GitHub Releases
* В ветку `main` коммитятся только исходники, профили сборки (`sketch.yaml`, `platformio.ini`, `Makefile`, `CMakePresets.json`, `.csproj`), документация и текстовые логи (`.gitignore` исключает `build*/`, `dist/`, `*.hex`, `*.exe`, `*.dll`, `*.zip`).
* Готовый автономный пакет Windows x64 (`NightControl-win64-*.zip` + `.sha256.txt`), собранный через `GUI/Qt/Package-NightControl.ps1`, публикуется в **GitHub Releases** с сохранением `THIRD-PARTY-NOTICES.txt` и `Qt-LICENSES/` (требования LGPLv3 для динамической линковки Qt).
