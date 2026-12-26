# THERM/1 — NANO-P03-AS v0.1

Базовая спецификация NANO-P03 v0.4. Сохранены команды и форматы ответов.
Дополнения AS: `ID` возвращает `ID NANO-P03-AS 0.1 THERM/1 ATmega328PB 16000000`; состояние при сбросе STOP; `ERR RX_OVERFLOW` при потере байтов USART, повреждённая строка отбрасывается до LF (возможен `ERR LONG_LINE`). После ошибки повторить команду. TX CRLF, UART 115200 8N1. Никаких изменений Arduino-версии.

ASCII-протокол (`UART0`, `115200 8N1`, `LF`/`CRLF`, длина строки `<= 79` байт) для универсального термостата и PID-регулятора `firmware/main.cpp` (`ATmega328PB`, `16 МГц`).

## 1. Команды (`Host → MCU`)

| Команда | Аргументы | Назначение |
|---|---|---|
| `GET` / `DIAG` / `REGS` | — | Текущее состояние (`STATE`), самодиагностика (`VCC` Bandgap + `MCUT`/`ADC8` + `ADC1` + параметры), дамп регистров `T1/T2/T3/T4`, `PRR0/PRR1`, `DIDR0`, `ACSR`, `WDT` |
| `RUN <0\|1>` / `BTN` / `ACK` | `0\|1` / — | Пуск/стоп контура / имитация `SW1` / квитирование аварии `FLT=NONE` |
| `TOPOLOGY <T>` | `1H` \| `1C` \| `2HC` \| `2ST` | 1 выход нагрев / 1 выход охлаждение / 2 выхода нагрев+охлаждение (`DEADBAND` + `INTERLOCK`) / 2-ступенчатый нагрев (`BOOST`) |
| `OUTTYPE <O>` | `PWM` \| `SLOW` \| `RELAY` | Аппаратный 16-бит ШИМ `Timer1` (`250 Гц`) / временно-пропорциональный `Timer4` (`1..30 с`) / дискретное реле |
| `CTRL <C>` | `ONOFF` \| `PID` \| `MANUAL` | Закон регулирования (для `AUTOTUNE` используйте команду `AUTOTUNE START`) |
| `SP <c>` | `-45.0..150.0` | Уставка температуры, °C |
| `HYST <lo> <hi>` | `0.1..20.0` | Гистерезис включения/выключения для `ONOFF`, °C |
| `DEADBAND <db>` / `BOOST <d>` | `0.0..20.0` / `0.5..50.0` | Мёртвая зона (`2HC`) / порог 2-й ступени (`2ST`), °C |
| `PID <Kp> <Ki> <Kd>` | `0..500`, `0..100`, `0..500` | Коэффициенты ПИД-регулятора (Derivative-on-Measurement + Anti-Windup) |
| `PIDOPT <Ts> <dAlpha> <winS> <minP>` | `100..2000`, `0.05..1.0`, `1..30`, `50..2000` | Период `Timer3` (мс), фильтр D-канала, окно `Timer4 SLOW_PWM` (с), мин. импульс (мс) |
| `DELAY <start> <minOff> <minOn> <ilk>` | `0..600`, `0..600`, `0..600`, `0..60` | Задержки пуска, защиты компрессора, мин. удержания и переключения нагрев↔охлаждение (с) |
| `MAN <out1> <out2>` | `0..100` `0..100` | Ручная мощность `OUT1`/`OUT2` в режиме `MANUAL` (с bumpless transfer в `PID`) |
| `AUTOTUNE START [amp] [hyst]` | `20..100`, `0.1..5.0` | Релейная автонастройка Острёма–Хегглунда (3 цикла → `EV ATUNE_DONE Ku Tu ZN TL`) |
| `AUTOTUNE STOP` / `AUTOTUNE APPLY [ZN\|TL]` | — / `ZN` \| `TL` | Остановка автотюнера / применение рассчитанных коэффициентов Зиглера–Никольса или Tyreus–Luyben |
| `PROG OFF` | — | Обычное постоянное поддержание уставки `SP` |
| `PROG SOAK <sp> <sec> <band>` | `-45..150`, `1..36000`, `0.1..10` | Гарантированная выдержка (таймер стартует только внутри `±band`, в v0.4 сбрасывается при выходе, STOP, аварии или пропущенном измерении, по окончании `RUN=0` + `BEEP`) |
| `PROG RAMP` / `RAMPSTEP <i 0..3> <t> <rate> <hold>` | шаги `0..3`, °C, °C/мин, с | Запуск и настройка 4-шагового термопрофиля `RAMP / SOAK` |
| `PROG SCHED <hDay> <hNight> <spD> <spN>` | `0..23`, `0..23`, °C, °C | Суточное расписание уставок по часам `DS1307Z` |
| `SENSOR <S>` | `NTC` \| `PLANT` \| `SIM` | Реальный термистор `A1` / встроенная 2-порядковая тепловая модель / ручная симуляция |
| `PLANT <amb> <tau> <gH> <gC>` | параметры модели | Настройка встроенного объекта (среда °C, постоянная времени с, коэф. нагрева/охлаждения) |
| `SIM TEMP <c>` / `SIM FAULT <NONE\|OPEN\|SHORT>` | — | Ручная температура / имитация обрыва или КЗ датчика |
| `LIMITS <tMin> <tMax> <runS> <runDc>` | пределы и runaway | Аварийные пороги и Thermal Runaway Protection (`runS=0` — выкл.) |
| `NTC <Beta> <R0> <Rser> <offC>` | калибровка NTC | Параметры термистора `RN1` (`3950 10000 10000 0.0`) |
| `RTC GET` / `RTC SET <Y M D h m s>` | дата и время | Чтение и синхронизация часов `DS1307Z` (`0x68`) |
| `EEPROM SAVE \| LOAD \| DEFAULTS` | — | Сохранение и загрузка всех настроек с проверкой `CRC8` |
| `STREAM <0\|100..5000>` / `BEEP <0\|1>` / `WDTFS <0\|1>` | — | Поток телеметрии для графиков / зуммер `D3` / сторожевой Fail-Safe `2 с` |

## 2. Форматы ответов (`MCU → Host`)

* **`STATE` (21 токен):**
  ```text
  STATE <RUN|STOP> <CTRL> <TOP> <OUT> SRC=<S> PROG=<P> FLT=<F> TEMP=<c> SP=<c> OUT1=<pct> OUT2=<pct> P1=<0..1000> P2=<0..1000> ACT=<0|1> BLK=<0|1> P=<v> I=<v> D=<v> ADC=<0..1023> T=<ms>
  ```
* **`DIAG` (17 токенов, `v0.3`):**
  ```text
  DIAG VCC=<mV>mV MCUT=<c>C ADC8=<raw> ADC1=<raw> B=<beta> R0=<r0> KP=<v> KI=<v> KD=<v> TS=<ms> WIN=<s> DEL=<st>/<moff>/<mon>/<ilk> RTC=<HH:MM:SS|HALTED|ABSENT> STEPS=<n>
  ```
  *(Примечание `v0.3`: поля `HYST`, `DEADBAND` и `BOOST` в `DIAG` не возвращаются — см. раздел ограничений в [исходном USER_GUIDE.md](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/dae6738bfa701035766179b8ccfe4252915f0b81/labs/ZYA0031-IoT-Training-Kit/Arduino-IDE/P03/USER_GUIDE.md).)*
* **`EV`:** `EV ATUNE_START ...`, `EV ATUNE_DONE Ku=<v> Tu=<s> ZN=<kp>/<ki>/<kd> TL=<kp>/<ki>/<kd>`, `EV SOAK_START ...`, `EV SOAK_RESET`, `EV CONTROL_GAP` (v0.4), `EV SOAK_DONE T=<ms>`, `EV RAMP_HOLD ...`, `EV RAMP_STEP <i>`, `EV RAMP_DONE T=<ms>`, `EV FAULT <CODE> T=<ms>`, `EV BTN_RUN <0|1> T=<ms>`, `EV BTN_ACK T=<ms>`.
