# NANO-02 — CLKPR и системное тактирование: практическое руководство

**Публикационные материалы NANO-02:** [DOI / Zenodo](https://doi.org/10.5281/zenodo.24885549) · [NotebookLM (презентационные материалы / presentation materials)](https://notebook.google.com/notebook/a5a4c17c-6777-4afd-9923-076e85ec39f4). Внешние ссылки; локальные копии статьи и презентации пока не подтверждены.

**KONTAKTS · Автор проекта: Малачевский А. А. · ORCID 0009-0008-6009-3196**  
Редакция 1.0, 06.12.2026. Самостоятельная учебная работа по результатам реального занятия 05–06.12.2026 (более двух часов).  
[Результаты исходного эксперимента](README.md) · [Программа курса](../../docs/NANO-COURSE.md) · [NANO-01: GPIO и измерительный стенд](../NANO-01-GPIO/README.md).

**Видео полного занятия:** [NANO-02 — CLKPR и системное тактирование ATmega328PB](https://youtu.be/275291BBSDU). Используйте его вместе с приведёнными ниже пошаговыми заданиями.


Это инструкция для обучающегося, а не отчёт о работе автора. Выполняйте задания по порядку, сравнивайте свои измерения с моделью, сохраняйте собственные положительные результаты. Команды и программы воспроизводят ход занятия с минимальными редакционными улучшениями; пути и COM-порт необходимо адаптировать к своему компьютеру. Числа исходного опыта — ориентир, а не заранее известный результат вашего прибора. Все фрагменты программ приведены целиком. Подготовка среды и все этапы занимают ориентировочно 2–3 часа или больше при первом знакомстве.

## 0. Дорожная карта

| Этап | Что сделать | Что должно получиться |
|---|---|---|
| 02.0 | Подготовить плату, инструменты и рабочую папку | MiniCore поддерживает 328PB, известен COM-порт, анализатор доступен |
| 02.1A | D9, статические CLKPR /1, /2, /4, /8, /16 | Частота пропорциональна 1/D; измерения в Logic 2 |
| 02.1B | D9, D11, D8 одновременно при /1 | Три прямоугольных сигнала 10, 5, около 2.5 кГц |
| 02.2.1–5 | Arduino CLI, сборка /8, ELF/LST, программирование | Проверенная прошивка, две записи CLKPR, расчёт 6406 тактов |
| 02.2.6–9 | sigrok-cli, экспорт, обработка PowerShell, PulseView | SR, CSV, таблица измерений, просмотр записи |
| 02.3 | Logic 2 Python API, анализ временных меток | SAL, CSV, частоты, периоды, разброс и duty |
| 02.4 | Codex CLI + MCP logic2 | Агент управляет настоящим прибором, выдаёт протокол |
| Зачёт | Сравнить модель и измерения, сделать выводы | Самостоятельно повторённый эксперимент и архив |

### 0.1. Теория перед работой

CLKPR (адрес 0x0061 в пространстве данных) — системный предделитель. Сначала записывают CLKPCE=1 (0x80), затем значение CLKPS[3:0] в пределах четырёх тактов. Функция avr-libc clock_prescale_set выполняет защищённую последовательность; её реализацию проверим по листингу.

При номинальном источнике f_src = 16 МГц: f_CPU = f_src/D; D=2^CLKPS, допустимые коды 0…8. Синхронный clk_I/O также зависит от системного делителя; таймеры дополнительно имеют собственные предделители N. В режиме CTC с переключением OCnA при совпадении: f_OCnA = f_src/[2·D·N·(OCRnA+1)]. Множитель 2 нужен потому, что одно совпадение меняет уровень, а полный период содержит два совпадения.

Arduino F_CPU — константа времени компиляции, не показание измерителя. При изменении CLKPR она сама не меняется. Не используйте millis(), delay(), Serial для измерений в этой работе; глобальные прерывания отключены. Асинхронные домены, динамическая смена CLKPR и UART рассматриваются отдельно.

## 1. NANO-02.0 — оборудование и подготовка

- Nano именно **ATmega328PB**, внешнее тактирование 16 МГц, уже работающий загрузчик Urboot UART0, USB–UART. Если плата ещё не подготовлена, сначала пройдите инструментальную серию AVR; не меняйте fuse-биты в этой работе. Сигнатура 1E 95 16 должна соответствовать PB, а не 328P.
- Логический анализатор с 3 или более цифровыми входами. На исходном стенде 8-канальный Logic/FX2 (VID:PID 0925:3881), драйвер WinUSB, Logic 2.4.50, sigrok-cli 0.7.2, PulseView 0.4.2.
- Проверьте допустимый входной уровень конкретного анализатора (Nano может выдавать 5 В). Если прибор не допускает 5 В, необходим согласователь уровней. Соедините GND; не подключайте питание Nano к измерительному входу. Подключайте проводники при отключённом питании.
- Windows + PowerShell 7; Arduino IDE 2; MiniCore 3.1.3, Arduino CLI (на исходном стенде 1.5.2-rc.1); AVR-GCC из MiniCore; Python + logic2-automation; Codex CLI для последнего этапа. Не нужно обновлять уже рабочую среду. Для иного оборудования команды драйвера/порогов могут отличаться.
- Если MiniCore отсутствует, добавьте URL пакета https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json в дополнительные URL менеджера плат Arduino IDE; установите MiniCore, желательно 3.1.3 для сопоставления машинного кода. Официальные загрузки: [Arduino IDE](https://www.arduino.cc/en/software), [Arduino CLI](https://docs.arduino.cc/arduino-cli/installation/), [Logic 2](https://www.saleae.com/downloads/), [sigrok/PulseView](https://sigrok.org/wiki/Downloads), [Codex](https://developers.openai.com/codex/cli/). Устанавливайте только недостающие средства.

Создайте одну временную папку; последующие команды предполагают PowerShell. Если открыли новый терминал, восстановите переменные. Не создавайте отдельные каталоги в корне диска.

~~~powershell
$root = Join-Path ([Environment]::GetFolderPath("Desktop")) "NANO"
$lab = Join-Path $root "NANO-02"
New-Item -ItemType Directory -Path $lab -Force | Out-Null
Set-Location $lab
~~~

### Подключение (вид логических сигналов, не схема питания)

| Канал Logic 2 | sigrok | Nano | AVR | Назначение |
|---|---|---|---|---|
| CH0 | D0 | D9 | PB1 / OC1A | Timer1 |
| CH1 | D1 | D11 | PB3 / OC2A | Timer2 |
| CH2 | D2 | D8 | PB0 | CPU / PINB toggle |
| GND | GND | GND | GND | Общая земля |

Начните только с CH0 и D9. CH1 и CH2 подключите перед 02.1B. Не соединяйте выходы друг с другом. Одновременно запускайте только одну программу, управляющую USB-анализатором.

## 2. NANO-02.1A — Arduino IDE, D9 и системный делитель

### 2.1. Создание скетча

Откройте Arduino IDE. Создайте скетч NANO_02_01_CLKPR и сохраните его в одноимённой подпапке NANO-02. Файл .ino должен называться как папка скетча. Вставьте программу:

~~~cpp
/*
 * KONTAKTS — образовательный цикл NANO
 * Автор проекта: Малачевский А. А. | ORCID 0009-0008-6009-3196
 * NANO-02.1A | CLKPR: статическое деление системной частоты
 * Версия 1.0 | 06.12.2026 | ATmega328PB / MiniCore
 * D9/PB1/OC1A -> CH0; GND -> GND
 * Цель: измерить влияние CLKPR на синхронный Timer1.
 * Источник 16 MHz, OCR1A=799, N=1; при DIV1: 10 kHz.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>

#define CLOCK_DIV clock_div_1
#define COMPARE_VALUE 799

void setup() {
    cli();                         // Исключаем обработчики прерываний
    clock_prescale_set(CLOCK_DIV); // Защищённое изменение CLKPR
    DDRB |= _BV(PB1);              // D9 становится выходом
    PORTB &= ~_BV(PB1);
    TCCR1A = 0;
    TCCR1B = 0;                    // Остановить таймер
    TIMSK1 = 0;                    // Прерывания не используются
    TCNT1 = 0;
    OCR1A = COMPARE_VALUE;
    TCCR1A = _BV(COM1A0);          // Toggle OC1A при сравнении
    TCCR1B = _BV(WGM12) | _BV(CS10); // CTC, N=1
}
void loop() {}                     // Сигнал создаётся аппаратно
~~~

### 2.2. Настройка платы и загрузка

Tools → Board → MiniCore → ATmega328. В меню Tools выберите Variant: 328PB; Clock: External 16 MHz; Bootloader: Yes (UART0); Baud rate: 115200 (для подготовленного Urboot); BOD: 2.7V; EEPROM retained; LTO enabled. Port — фактический COM вашей платы, не обязательно COM4. Эти параметры соответствуют профилю исходной работы. Не нажимайте Burn Bootloader и Upload Using Programmer. Обычная кнопка Upload загружает приложение через имеющийся загрузчик. При использовании иной предварительно подготовленной платы согласуйте скорость загрузки и источник такта с её конфигурацией.

### 2.3. Измерение в Logic 2

1. Откройте Logic 2, выберите физический анализатор. Digital sample rate 2 MS/s, Timer 1 s, без trigger и Glitch Filter.
2. Запустите захват. Увеличьте масштаб на нескольких периодах D9; укажите измеряемый канал. Измерьте время между двумя восходящими фронтами, затем между первым и последним из нескольких десятков одноимённых фронтов. Частота = число полных периодов / время. Не путайте полупериод и период.
3. Сохраните успешную сессию (File → Save Capture, формат SAL), при необходимости скриншот временной диаграммы и Options → Export Raw Data (CSV). Если встроенная команда снимка доступна в вашей версии Logic 2, используйте её, иначе обычный снимок экрана. Указывайте DIV, канал, частоту дискретизации.
4. Измените только CLOCK_DIV; повторно загрузите и измерьте для clock_div_2, clock_div_4, clock_div_8, clock_div_16. Не меняйте OCR1A или собственный делитель таймера. После обычного сброса загрузчик работает в своей штатной конфигурации.

| CLOCK_DIV | clk_CPU номинал | D9 номинал | T номинал |
|---|---:|---:|---:|
| clock_div_1 | 16 МГц | 10 000 Гц | 100 мкс |
| clock_div_2 | 8 МГц | 5 000 Гц | 200 мкс |
| clock_div_4 | 4 МГц | 2 500 Гц | 400 мкс |
| clock_div_8 | 2 МГц | 1 250 Гц | 800 мкс |
| clock_div_16 | 1 МГц | 625 Гц | 1600 мкс |

Контроль: частоты должны масштабироваться как 1/D. Реальные значения могут отличаться от номинала. Для /8 достоверный многоканальный результат получен далее через CLI. Не выдавайте предполагаемое значение за измерение. Заполните собственную таблицу D, T, f, отклонение 100·(f/f_nom−1), имя захвата. Оценка f_src = 1600·D·f_D9, относительно временной базы анализатора.

## 3. NANO-02.1B — параллельный эксперимент

Подключите CH1→D11 и CH2→D8; GND остаётся общим. Сохраните новый скетч в NANO-02/NANO_02_02_Clock_Parallel/NANO_02_02_Clock_Parallel.ino. Он будет использован для всех последующих методов.

~~~cpp
/*
 * ================================================================
 * KONTAKTS — образовательный и исследовательский цикл NANO
 * Автор проекта: Малачевский А. А.
 * ORCID: 0009-0008-6009-3196
 * NANO-02.1B / NANO-02.2 — Clock Parallel
 * Версия 1.0 | 06.12.2026 | ATmega328PB / Arduino IDE / MiniCore
 *
 * Цель: сравнить влияние CLKPR на CPU, Timer1 и Timer2.
 * CH0 -> D9/PB1/OC1A; CH1 -> D11/PB3/OC2A; CH2 -> D8/PB0.
 * GND -> GND. Источник номинально 16 MHz.
 * DIV1: 10 kHz, 5 kHz, около 2.5 kHz.
 * DIV8: 1250 Hz, 625 Hz, около 312.2 Hz.
 * 2 MS/s, Timer 1 s, без trigger и Glitch Filter.
 * ================================================================
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include <util/delay_basic.h>

#define CLOCK_DIV clock_div_1
#define TIMER1_COMPARE 799
#define TIMER2_COMPARE 199
#define CPU_DELAY_CYCLES 800 // Число итераций, не число тактов

void setup() {
    cli();                          // Прерывания отключены весь опыт
    clock_prescale_set(CLOCK_DIV);
    PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB3));
    DDRB |= _BV(PB0) | _BV(PB1) | _BV(PB3);

    // Timer1: 16-битный синхронный таймер, CTC, toggle, N=1.
    TCCR1A = 0;
    TCCR1B = 0;
    TIMSK1 = 0;
    TCNT1 = 0;
    OCR1A = TIMER1_COMPARE;
    TCCR1A = _BV(COM1A0);
    TCCR1B = _BV(WGM12) | _BV(CS10);

    // Timer2: 8-битный таймер, CTC, toggle, N=8.
    TCCR2A = 0;
    TCCR2B = 0;
    TIMSK2 = 0;
    ASSR = 0;                      // Синхронный режим
    TCNT2 = 0;
    OCR2A = TIMER2_COMPARE;
    TCCR2A = _BV(COM2A0) | _BV(WGM21);
    TCCR2B = _BV(CS21);
}
void loop() {
    for (;;) {
        PINB = _BV(PB0);           // Запись 1 инвертирует защёлку PORTB0
        _delay_loop_2(CPU_DELAY_CYCLES);
        // 800 итераций: 4 такта на проход с переходом,
        // последний проход короче; накладные расходы цикла
        // проверяются по фактическому машинному коду.
    }
}
~~~

Загрузите через Arduino IDE при clock_div_1. Выполните один захват CH0–CH2. В Logic 2 увеличьте масштаб до нескольких полных периодов, сравните три частоты. Timer1 переключается каждые 800 тактов clk_I/O, Timer2 — каждые 1600; CPU формирует сигнал программно. Исходный захват дал периоды примерно 100.5, 201 и 401.6 мкс; последнее значение оценивалось вручную. Не делайте выводов о фиксированной фазе между таймерами: их запуск не синхронизирован.

**Контроль:** номинал D9 100 мкс, D11 200 мкс, D8 примерно 400 мкс. Отношения частот около 4:2:1. Следующий вариант /8 загрузим из CLI, не из GUI.

## 4. NANO-02.2 — Arduino CLI: от исходника до машинного кода

### 4.1. Обнаружение инструментов

~~~powershell
$lab = Join-Path ([Environment]::GetFolderPath("Desktop")) "NANO\NANO-02"
$cli = (Get-Command arduino-cli.exe -ErrorAction SilentlyContinue).Source
if (-not $cli) {
    $cli = Get-ChildItem -Path @("$env:ProgramFiles\Arduino IDE", "$env:LOCALAPPDATA\Programs\Arduino IDE", "C:\Tools\arduino-cli") -Filter arduino-cli.exe -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $cli) { throw "Locate Arduino CLI before continuing" }
& $cli version
& $cli core list
& $cli board list
& $cli board listall 328
& $cli board details -b MiniCore:avr:328
& $cli config dump
~~~

В исходном опыте CLI находился в C:\Tools\arduino-cli; MiniCore 3.1.3; AVR-GCC 7.3.0-atmel3.6.1-arduino7; AVRDUDE из MiniCore 8.0-arduino.1. Плата могла обозначаться как Unknown: USB–UART не обязан идентифицировать MCU. COM-порт определите по своей выдаче. Если CLI не видит MiniCore, проверьте его конфигурацию и каталог пакетов, не переустанавливайте автоматически.

### 4.2. Полный FQBN

~~~powershell
$fqbn = "MiniCore:avr:328:clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,variant=modelPB,bootloader=uart0,baudrate=115200"
& $cli board details -b $fqbn
~~~

Ключевой параметр variant=modelPB: базовый MiniCore:avr:328 по умолчанию выбирает 328P. Сопоставьте параметры со своей платой. Настройка FQBN не изменяет fuse автоматически.

### 4.3. Сборка DIV8

В многоканальном скетче измените одну строку на #define CLOCK_DIV clock_div_8, сохраните файл. Никаких изменений таймеров. Выполните:

~~~powershell
$sketch = Join-Path $lab "NANO_02_02_Clock_Parallel"
$build = Join-Path $lab "build"
if (-not (Test-Path "$sketch\NANO_02_02_Clock_Parallel.ino")) { throw "Save sketch first" }
$result = & $cli compile --fqbn $fqbn --build-path $build --verbose $sketch 2>&1
$rc = $LASTEXITCODE
$result | Out-Host
if ($rc -ne 0) { throw "Compilation failed; stop before upload" }
$result | Set-Content "$lab\compile.log" -Encoding utf8
$fqbn | Set-Content "$lab\fqbn.txt" -Encoding utf8
Write-Host "COMPILE PASS"
Get-ChildItem $build -File | Select-Object Name, Length
~~~

Проверьте в выводе -mmcu=atmega328pb, -DF_CPU=16000000L, -Os и -flto. MiniCore автоматически формирует ELF (код, секции, символы), HEX (образ приложения), EEP (EEPROM), LST (дизассемблирование с исходным кодом), а также образы с загрузчиком и compile_commands.json. Исходная сборка: Flash 622 Б, статическая SRAM 9 Б; ELF 13724 Б, HEX 1764 Б, LST 26836 Б. Размеры файлов могут отличаться, это не критерий точного совпадения. Не путайте размер текстового HEX и объём занятых байтов Flash.

### 4.4. Дизассемблирование

~~~powershell
$lst = Get-ChildItem $build -Filter "*.lst" | Select-Object -First 1
notepad.exe $lst.FullName
Select-String -Path $lst.FullName -Pattern '0x0061|0x61' -Context 6,8
Select-String -Path $lst.FullName -Pattern '\bsbiw\b' -Context 8,8
~~~

Если LST отсутствует в другой версии core, найдите avr-objdump.exe в каталоге использованного AVR-GCC (его путь виден в verbose log) и выполните avr-objdump --disassemble --source --line-numbers --demangle --section=.text FILE.elf, сохранив вывод в LST. Не дизассемблируйте полный образ с загрузчиком вместо ELF приложения.

В исходном листинге получены:

~~~asm
ldi r24, 0x80
ldi r18, 0x03
ldi r19, 0x00
in  r0, 0x3f
cli
sts 0x0061, r24
sts 0x0061, r18
out 0x3f, r0
~~~

Найдите запись 0x80, затем 0x03. Адрес 0x61 — CLKPR в пространстве данных; SREG расположен по I/O-адресу 0x3F. Две STS идут подряд; CLKPCE разрешает изменение CLKPS. Код 3 соответствует 2^3=8. Сохранение SREG не включает прерывания, если они уже запрещены.

В реальном машинном цикле использовались r20=1 и r19:r18=0x0320=800:

~~~asm
260: out   0x03, r20
262: movw  r24, r18
264: sbiw  r24, 0x01
266: brne  .-4
268: rjmp  .-10
~~~

| Команда | Исполнений за полупериод | Тактов |
|---|---:|---:|
| OUT | 1 | 1 |
| MOVW | 1 | 1 |
| SBIW | 800 | 1600 |
| BRNE с переходом | 799 | 1598 |
| BRNE без перехода | 1 | 1 |
| RJMP | 1 | 2 |
| Всего | | 3203 |

Полный период D8 равен 6406 тактам (только для подтверждённого машинного цикла). При /8 f_CPU=2 МГц номинально: T=3203 мкс, f=2000000/6406=312.207306 Гц. При ином компиляторе сначала пересчитайте такты по своему листингу. Аппаратные D9 и D11 имеют номиналы 1250 и 625 Гц независимо от накладных расходов программного цикла.

### 4.5. Загрузка приложения

Закройте Serial Monitor. Подставьте **свой** COM-порт в $port. Не используйте файлы with_bootloader, Burn Bootloader или программатор ISP.

~~~powershell
$port = "COM4" # Замените по board list
$hex = Join-Path $build "NANO_02_02_Clock_Parallel.ino.hex"
if (-not (Test-Path $hex)) { throw "Missing application HEX" }
$result = & $cli upload --fqbn $fqbn --port $port --input-file $hex --verify --verbose 2>&1
$rc = $LASTEXITCODE
$result | Out-Host
if ($rc -ne 0) { throw "Upload did not complete" }
$result | Set-Content "$lab\upload.log" -Encoding utf8
Write-Host "UPLOAD PASS"
~~~

В исходном опыте: urclock, COM4, 115200, ATmega328PB, 1E 95 16; 622 Б приложения, 768 Б записаны и проверены с учётом подготовки образа загрузчиком. EEP не содержал данных (0 байт). Проверьте фактический вывод. Если EEPROM содержит нужные для вас данные, до загрузки убедитесь, что приложение не содержит нежелательного образа EEP; профиль исходного скетча не использует EEPROM. Не меняйте сигнатуру принудительно. Fuse и загрузчик не перепрошиваются.

## 5. NANO-02.2 — sigrok-cli и PowerShell

### 5.1. Захват (02.2.6)

Закройте Logic 2 и PulseView, включая фоновые процессы, предварительно сохранив нужные успешные сессии. Подключение Nano и прошивку не меняйте. Проверьте путь программы.

~~~powershell
$sr = "C:\Program Files\sigrok\sigrok-cli\sigrok-cli.exe"
& $sr --version
& $sr --scan
~~~

Ожидается физический fx2lafw — Saleae Logic with 8 channels: D0…D7, не только demo. При смене измерительной программы освободите USB-интерфейс и при необходимости переподключите анализатор в прежний порт. Не меняйте драйверы без проверки. Для другого прибора подставьте его фактический драйвер и названия каналов.

~~~powershell
$capture = Join-Path $lab "DIV8.sr"
& $sr -d fx2lafw -C D0,D1,D2 -c samplerate=2m --time 1000 -o $capture
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $capture)) { throw "No capture" }
Get-Item $capture | Select-Object Name, Length
& $sr -i $capture --show
~~~

Контроль исходного захвата: Samplerate 2000000, Channels 8, Logic unitsize 1, Logic sample count 2000000. SR 20779 Б, объём зависит от записи. На этом приборе аппаратно получены 8 каналов, для анализа выбраны 3.

### 5.2. Экспорт (02.2.7)

~~~powershell
& $sr -i $capture -O csv -o "$lab\DIV8.csv"
if ($LASTEXITCODE -ne 0) { throw "CSV export failed" }
Get-Content "$lab\DIV8.csv" -TotalCount 20
Get-Item "$lab\DIV8.csv" | Select-Object Name, Length
~~~

В версии 0.7.2 ожидаются строки комментариев с ;, заголовок logic,logic,logic и строки 0,1,0 и т. п. — каждый отсчёт, без временной метки. Интервал 0.5 мкс. Исходный CSV 12000143 Б, 2 млн строк данных. Если формат отличается, адаптируйте разбор, не измеряйте по несовпадающей схеме колонок.

### 5.3. Собственный измерительный алгоритм (02.2.8)

Выполните следующий блок PowerShell. При желании сохраните его как analyze_sigrok.ps1 в NANO-02, чтобы повторять отдельно. Алгоритм считает восходящие фронты, среднюю частоту по полным периодам от первого до последнего фронта; duty здесь по всему захвату, включая неполные периоды на краях.

~~~powershell
# KONTAKTS — Малачевский А. А. | ORCID 0009-0008-6009-3196
# NANO-02.2.8 | Анализ равномерно дискретизированного CSV | v1.0
$lab = Join-Path ([Environment]::GetFolderPath("Desktop")) "NANO\NANO-02"
$fs = 2000000
$names = @("Timer1", "Timer2", "CPU")
$expected = @(1250, 625, (2000000 / 6406))
$prev = @(-1, -1, -1)
$first = @(-1L, -1L, -1L)
$last = @(-1L, -1L, -1L)
$edges = @(0L, 0L, 0L)
$high = @(0L, 0L, 0L)
$n = 0L
foreach ($line in [System.IO.File]::ReadLines("$lab\DIV8.csv")) {
    if ($line -notmatch '^[01],[01],[01]$') { continue }
    for ($c = 0; $c -lt 3; $c++) {
        $v = [int]$line[2 * $c] - 48
        if ($prev[$c] -eq 0 -and $v -eq 1) {
            if ($first[$c] -eq -1) { $first[$c] = $n }
            $last[$c] = $n
            $edges[$c]++
        }
        $high[$c] += $v
        $prev[$c] = $v
    }
    $n++
}
if ($n -ne 2000000) { throw "Unexpected sample count; inspect CSV and --show" }
$report = for ($c = 0; $c -lt 3; $c++) {
    if ($edges[$c] -lt 2) { throw "Insufficient edges: D$c" }
    $period = ($last[$c] - $first[$c]) / ($edges[$c] - 1) / $fs
    $freq = 1 / $period
    [PSCustomObject]@{
        Channel = "D$c"
        Source = $names[$c]
        Edges = $edges[$c]
        Expected_Hz = [math]::Round($expected[$c], 3)
        Measured_Hz = [math]::Round($freq, 3)
        Period_us = [math]::Round($period * 1e6, 3)
        Duty_pct = [math]::Round(100 * $high[$c] / $n, 3)
        Error_pct = [math]::Round(100 * ($freq / $expected[$c] - 1), 4)
    }
}
Write-Host "Samples: $n"
$report | Format-Table -AutoSize
$report | Export-Csv "$lab\DIV8-results.csv" -NoTypeInformation -Encoding utf8
$report | ConvertTo-Json | Set-Content "$lab\DIV8-results.json" -Encoding utf8
~~~

Формула: f = (N_rise−1)·fs/(n_last−n_first). Не считайте начальное состояние 1 за обнаруженный фронт. В исходном опыте D0: 1245.32 Гц, 803.01 мкс; D1: 622.66 Гц, 1606.02 мкс; D2: 311.04 Гц, 3215.04 мкс. Все отклонения около −0.37%. Обратите внимание, что CSV со всеми отсчётами восстанавливается из SR; не обязательно архивировать 12 МБ дублирующих данных.

### 5.4. Визуализация (02.2.9)

~~~powershell
$pv = "C:\Program Files (x86)\sigrok\PulseView\pulseview.exe"
Start-Process $pv
~~~

В PulseView откройте DIV8.sr через Open/Load session. Это просмотр уже полученного захвата, а не новое измерение. Приблизьте участок 10–15 мс, найдите три сигнала и сравните периоды. Сохраните иллюстрацию. Закройте PulseView перед этапом API.

## 6. NANO-02.3 — Python API Saleae и обработка CSV

### 6.1. Проверка среды (02.3.0)

На исходном стенде Logic 2.4.50, Python 3.14.4, библиотека logic2-automation 1.0.11 в виртуальной среде. Используйте свой существующий интерпретатор с этой библиотекой.

~~~powershell
$lab = Join-Path ([Environment]::GetFolderPath("Desktop")) "NANO\NANO-02"
$py = "$env:USERPROFILE\Tools\Saleae-Automation\.venv\Scripts\python.exe"
# Если путь другой, укажите свой python.exe
& $py -m pip show logic2-automation
~~~

Если библиотека отсутствует, при наличии Python можно создать отдельную временную виртуальную среду внутри NANO-02 (только на компьютере, где она ещё не установлена): python -m venv "$lab\.venv"; затем $py = "$lab\.venv\Scripts\python.exe"; & $py -m pip install logic2-automation==1.0.11. Проверьте совместимость Python и пакета. Не меняйте чужие рабочие среды.

Полностью закройте обычный Logic 2 и PulseView после сохранения нужных данных. Запустите Logic 2 в режиме автоматизации:

~~~powershell
Start-Process "C:\Program Files\Logic\Logic.exe" -ArgumentList "--automation", "--automationPort", "10430"
Get-NetTCPConnection -LocalPort 10430 -State Listen
~~~

Проверьте фактический путь Logic.exe, дождитесь открытия приложения. Если порт не слушается, проверьте запуск и Settings → Automation. API использует gRPC (10430); MCP — отдельный интерфейс 10530. Официальная документация: https://docs.saleae.com/automation.

### 6.2. Захват через API (02.3.1)

Сохраните следующий файл в NANO-02 как capture_saleae.py. Это полноценная программа, не псевдокод. В редакторе используйте UTF-8. Она управляет реальным Logic 2 через gRPC; захватывает все 8 аппаратных каналов, экспортирует CH0–CH2. Конфигурация относится к исходному 8-канальному прибору.

~~~python
# ============================================================
# KONTAKTS — Малачевский А. А. | ORCID 0009-0008-6009-3196
# NANO-02.3.1 | Saleae Python Automation API | v1.0
# Цель: захват реальных сигналов ATmega328PB при DIV8.
# CH0/D9 Timer1; CH1/D11 Timer2; CH2/D8 CPU.
# 2 MS/s; 1 s; без триггера. API gRPC 10430.
# ============================================================
from pathlib import Path
from saleae import automation

root = Path(__file__).resolve().parent
with automation.Manager.connect(port=10430) as manager:
    devices = manager.get_devices(include_simulation_devices=False)
    print("Devices:", devices)
    if len(devices) != 1:
        raise RuntimeError("Expected one physical device")
    device_config = automation.LogicDeviceConfiguration(
        enabled_digital_channels=list(range(8)),
        digital_sample_rate=2_000_000
    )
    capture_config = automation.CaptureConfiguration(
        capture_mode=automation.TimedCaptureMode(duration_seconds=1.0)
    )
    with manager.start_capture(
        device_id=devices[0].device_id,
        device_configuration=device_config,
        capture_configuration=capture_config
    ) as capture:
        capture.wait()
        output = root / "API-DIV8"
        output.mkdir(exist_ok=True)
        capture.save_capture(filepath=str(output / "capture.sal"))
        capture.export_raw_data_csv(
            directory=str(output), digital_channels=[0, 1, 2]
        )
        print("CAPTURE PASS")
        print("Output:", output)
~~~

~~~powershell
& $py "$lab\capture_saleae.py"
if ($LASTEXITCODE -ne 0) { throw "API capture failed" }
Get-ChildItem "$lab\API-DIV8" -File | Select-Object Name, Length
Get-Content "$lab\API-DIV8\digital.csv" -TotalCount 20
~~~

Проверьте is_simulation=False, CAPTURE PASS, наличие обоих файлов. ID у вашего прибора будет своим. В исходной работе: capture.sal 4594 Б, digital.csv 88200 Б. Saleae CSV представляет изменения состояния с временными отметками (а не все отсчёты); заголовок Time [s],Channel 0,Channel 1,Channel 2. Длительность захвата может немного превышать установленную 1 с, не навязывайте ровно 1 с при расчётах.

### 6.3. Обработка временных отметок (02.3.2)

Сохраните analyze_saleae.py рядом с capture_saleae.py. Используются только стандартные библиотеки. Программа считает полные периоды между восходящими фронтами, находит соответствующий нисходящий, измеряет среднее, min/max, σ (population standard deviation), duty. Сравнивает весь захват и участок после 10 мс. Это исключение начального участка должно быть явно обозначено; не удаляйте исходную запись.

~~~python
# ============================================================
# KONTAKTS — Малачевский А. А. | ORCID 0009-0008-6009-3196
# NANO-02.3.2 | Digital Signal Analysis | v1.0
# Частота, период, min/max, sigma, duty и отклонение.
# ============================================================
import csv
import json
from pathlib import Path
from statistics import mean, pstdev
from bisect import bisect_right

root = Path(__file__).resolve().parent
folder = root / "API-DIV8"
names = ["Timer1", "Timer2", "CPU"]
expected = [1250, 625, 2000000 / 6406]

# Возьмите собственные результаты sigrok из предыдущего этапа.
with (root / "DIV8-results.csv").open(
    encoding="utf-8-sig", newline=""
) as f:
    ref_rows = {r["Channel"]: r for r in csv.DictReader(f)}
reference = [
    float(ref_rows[f"D{c}"]["Measured_Hz"].replace(",", "."))
    for c in range(3)
]

rising = [[], [], []]
falling = [[], [], []]
previous = None
rows = 0
last_time = None
with (folder / "digital.csv").open(
    encoding="utf-8-sig", newline=""
) as file:
    for row in csv.DictReader(file):
        t = float(row["Time [s]"])
        state = [int(row[f"Channel {c}"]) for c in range(3)]
        if last_time is not None and t < last_time:
            raise ValueError("Nonmonotonic timestamps")
        if any(v not in (0, 1) for v in state):
            raise ValueError("Unexpected digital state")
        if previous is not None:
            for c in range(3):
                if previous[c] == 0 and state[c] == 1:
                    rising[c].append(t)
                elif previous[c] == 1 and state[c] == 0:
                    falling[c].append(t)
        previous = state
        last_time = t
        rows += 1

def analyze(c, start_time):
    periods, high_times = [], []
    for a, b in zip(rising[c], rising[c][1:]):
        if a < start_time:
            continue
        j = bisect_right(falling[c], a)
        if b <= a or j >= len(falling[c]) or falling[c][j] >= b:
            raise ValueError(f"Invalid period: Channel {c}")
        periods.append(b - a)
        high_times.append(falling[c][j] - a)
    if not periods:
        raise ValueError(f"No complete periods: Channel {c}")
    period = mean(periods)
    frequency = 1 / period
    return {
        "channel": c,
        "source": names[c],
        "periods": len(periods),
        "expected_hz": expected[c],
        "measured_hz": frequency,
        "min_hz": 1 / max(periods),
        "max_hz": 1 / min(periods),
        "period_us": period * 1e6,
        "min_period_us": min(periods) * 1e6,
        "max_period_us": max(periods) * 1e6,
        "std_period_us": pstdev(periods) * 1e6,
        "duty_pct": 100 * sum(high_times) / sum(periods),
        "error_pct": 100 * (frequency / expected[c] - 1),
        "sigrok_hz": reference[c],
        "delta_sigrok_pct": 100 * (frequency / reference[c] - 1)
    }

report = {
    "csv_rows": rows,
    "last_timestamp_s": last_time,
    "full_capture": [analyze(c, 0) for c in range(3)],
    "after_10ms": [analyze(c, 0.010) for c in range(3)]
}
for mode in ("full_capture", "after_10ms"):
    print(f"\n=== {mode.upper()} ===")
    for r in report[mode]:
        print(
            f"CH{r['channel']} {r['source']:7s} "
            f"F={r['measured_hz']:.3f} Hz "
            f"T={r['period_us']:.3f} us "
            f"Duty={r['duty_pct']:.3f}% "
            f"Error={r['error_pct']:.4f}%"
        )
        print(
            f"  Tmin={r['min_period_us']:.3f} us "
            f"Tmax={r['max_period_us']:.3f} us "
            f"Std={r['std_period_us']:.3f} us "
            f"N={r['periods']}"
        )
        print(f"  Difference from sigrok: {r['delta_sigrok_pct']:.4f}%")
with (folder / "results.json").open("w", encoding="utf-8") as file:
    json.dump(report, file, indent=4, ensure_ascii=False)
print("\nANALYSIS PASS")
~~~

~~~powershell
& $py "$lab\analyze_saleae.py"
~~~

Примечание: PowerShell Export-Csv в приведённой команде использует запятую в качестве разделителя; числовые строки могут использовать точку или запятую как десятичный знак. Python учитывает оба варианта. Не меняйте разделитель CSV на точку с запятой без адаптации DictReader.

Контроль исходного опыта после 10 мс: CH0 1245.324 Гц, T=803.004 мкс, σ=0.046 мкс (1313 периодов); CH1 622.662 Гц, T=1606.008 мкс, σ=0.064 мкс (656); CH2 311.039 Гц, T=3215.028 мкс, σ=0.114 мкс (327). Duty около 50%. Разница с sigrok составила соответственно +0.0003%, +0.0003%, −0.0002%. Это сопоставление разных программных способов обработки одного типа физического прибора, не калибровка. Дополнительные знаки после запятой — результат вычисления, не доказательство такой абсолютной точности. Порог 10 мс принят для сравнения установившихся участков исходных записей, а не как универсальное правило прибора.

## 7. NANO-02.4 — самостоятельный эксперимент через Codex MCP

На этом этапе не перепрошивайте Nano. Logic 2 должен быть открыт, настоящий анализатор подключён. В настройках Logic 2 → Automation включите MCP Server, если он ещё не включён. Проверьте порт и регистрацию:

~~~powershell
Get-NetTCPConnection -LocalPort 10530 -State Listen
codex --version
codex mcp get logic2
~~~

Если сервер не зарегистрирован в Codex, выполните (только один раз):

~~~powershell
codex mcp add --url http://127.0.0.1:10530 logic2
codex mcp get logic2
~~~

На исходном стенде это Streamable HTTP, локальный интерфейс. Возможности экспериментального MCP Logic 2 зависят от версии ПО и прибора; не подменяйте физическую поддержку симуляцией. Проверьте [документацию Logic 2 MCP](https://docs.saleae.com/llms-mcp.txt) и [Codex MCP](https://developers.openai.com/codex/mcp/). Если физический прибор не поддерживается, данный этап остаётся невыполненным; CLI/API остаются самостоятельными результатами.

~~~powershell
Set-Location $lab
codex
~~~

В интерактивном Codex введите /mcp. Проверьте, что logic2 подключён, доступны get_devices, start_capture, wait_capture, save_capture, export_raw_data_csv (названия по установленной версии). Передайте следующий запрос целиком; рабочий каталог уже установлен в NANO-02.

~~~text
KONTAKTS — образовательный и исследовательский цикл NANO.
Автор проекта: Малачевский А. А., ORCID 0009-0008-6009-3196.
NANO-02.4 — управление измерительным экспериментом через MCP.

Используя непосредственно инструменты MCP-сервера logic2:
1. Обнаружь физический логический анализатор (не симулятор).
2. Захвати все восемь цифровых каналов CH0–CH7 при 2 MS/s,
   таймер 1 с, без триггера и Glitch Filter. Дождись завершения.
3. Сохрани DIV8.sal и экспортируй digital.csv для CH0, CH1, CH2.
4. Рассчитай среднюю частоту, период, стандартное отклонение
   периодов и коэффициент заполнения по полным периодам
   после первых 10 мс и до конца записи. Укажи число периодов.
5. Сравни с моделями 1250 Гц, 625 Гц, 2000000/6406 Гц.
6. Сформируй results.json с параметрами захвата, методикой,
   результатами, количеством периодов, последней отметкой
   времени CSV и относительными отклонениями.
7. Выведи итоговую таблицу и список успешно созданных файлов.

Сохраняй новые файлы только в MCP-DIV8 внутри текущего NANO-02.
Для измерений обязательно используй MCP, для вычислений можешь
использовать локальный Python. Не устанавливай ПО, не меняй
прошивку, настройки системы и существующие материалы.
Не сохраняй неудачные попытки. Не подменяй реальные измерения
расчётными. Если прибор или захват недоступен, остановись.
~~~

Проверьте в ходе исполнения, что агент действительно вызывает инструменты измерения, а не просто пишет расчётный ответ. По завершении /exit и в PowerShell:

~~~powershell
Get-ChildItem "$lab\MCP-DIV8" -File | Select-Object Name, Length
Get-Content "$lab\MCP-DIV8\results.json"
~~~

В исходной работе получены DIV8.sal, digital.csv, results.json; последняя отметка 1.044480 с. Частоты CH0 1245.320380, CH1 622.660484, CH2 311.038675 Гц; 1288, 643, 321 полных периода; заполнение практически 50%. Сравните с собственными результатами из 02.2 и 02.3. Не используйте ID чужого устройства и не требуйте точного совпадения частоты до шестого знака.

## 8. Зачёт: самостоятельный протокол и выводы

| Источник при DIV8 | Номинал, Гц | Исходный sigrok | Исходный Python API | Исходный MCP | Ваш CLI / API / MCP |
|---|---:|---:|---:|---:|---|
| Timer1/D9 | 1250 | 1245.320 | 1245.324 | 1245.320380 | … |
| Timer2/D11 | 625 | 622.660 | 622.662 | 622.660484 | … |
| CPU/D8 | 312.207306 | 311.040 | 311.039 | 311.038675 | … |

Контрольные вопросы:
1. Почему при CLKPR /8 частота синхронных таймеров падает в 8 раз, хотя OCR1A/OCR2A не менялись?
2. Чем системный делитель отличается от предделителя Timer2?
3. Почему CLKPR требуется записывать двумя командами, и где это видно в LST?
4. Откуда берутся 3203 такта на полупериод и 6406 на период? Что изменится при другом компиляторе?
5. Почему у CSV sigrok и Saleae разные размеры? Как по каждому восстановить частоту?
6. Чем отличаются GUI, CLI, gRPC API и MCP? Что в данном случае делает Codex, а что — Logic 2 и физический анализатор?
7. Почему по одному и тому же прибору нельзя однозначно определить абсолютную погрешность кварца и доказать физический джиттер?

**Критерии:** все каналы переключаются и частоты согласуются с номинальной моделью в пределах обоснованного отклонения; /1→/8 даёт примерно восьмикратное изменение; отношения аппаратных частот близки 2:1; D8 соответствует фактическому LST; успешная запись проверена; данные и выводы воспроизводимы. Не устанавливаем произвольный метрологический допуск. Если аппаратные результаты существенно расходятся, выясните причину до заявления PASS. Если оборудование/API/MCP недоступно, отмечайте соответствующий этап отдельно, не выдавайте симуляцию за реальное измерение.

### Минимальный архив успешной работы

- Два скетча и использованные сценарии PowerShell/Python; FQBN и версии инструментов.
- Успешные compile.log, upload.log; ELF, HEX приложения, LST, при необходимости build.options.json.
- GUI: выбранные SAL и иллюстрации; sigrok: DIV8.sr и итоговая таблица (CSV полного потока можно восстановить).
- API-DIV8: capture.sal, digital.csv, results.json; MCP-DIV8: DIV8.sal, digital.csv, results.json.
- Собственные выводы и идентификаторы захватов. Ошибки настройки и неудачные попытки не архивируйте, кроме специально поставленных отрицательных опытов; существенные ограничения измерений укажите в выводах.

Храните всё только в NANO/NANO-02, затем перенесите в постоянный архив. Удалять временные материалы допустимо после проверки архивной копии. Этот документ содержит команды и исходники, реконструированные по успешному учебному занятию; небольшие редакционные изменения (проверки ввода, пути и чтение собственных результатов sigrok вместо фиксированных чисел) не проходили повторный аппаратный прогон. Не заявляется наличие оригинальных локальных файлов записи автора в составе методички.

**На этом основная лабораторная работа завершена.** Динамическая смена CLKPR — факультатив NANO-02F; delay()/millis() — NANO-03; UART — NANO-06; AVR-GCC bare metal/VS Code — отдельный инструментальный факультатив. Далее [NANO-03 по программе курса](../../docs/NANO-COURSE.md).

## 9. Справочные материалы

- [ATmega328PB: clock systems](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-334E2FF7-D598-44EF-95C6-A9FE08ABCCEE.html), [CLKPR](https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-49A1D917-62F6-47E0-805D-E04FBCA31AC6.html).
- [avr-libc power.h](https://avrdudes.github.io/avr-libc/avr-libc-user-manual/group__avr__power.html), [MiniCore](https://github.com/MCUdude/MiniCore), [Arduino CLI](https://docs.arduino.cc/arduino-cli/commands-reference/).
- [sigrok-cli](https://sigrok.org/wiki/Sigrok-cli), [Logic 2 Automation API](https://docs.saleae.com/automation), [MCP Logic 2](https://docs.saleae.com/llms-mcp.txt).
- [Архитектура ATmega328PB: статья автора](https://doi.org/10.5281/zenodo.24746544).
