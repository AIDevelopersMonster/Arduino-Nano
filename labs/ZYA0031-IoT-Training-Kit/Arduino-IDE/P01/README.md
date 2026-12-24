# NANO-P01 — Светофор и кнопка (`ZYA0031`, ATmega328PB, `TRAFFIC/2`)

Практическая работа раздела **P01** курса `ZYA0031 IoT Training Kit` (`Arduino-Nano`, ATmega328PB, `16 МГц`, MiniCore, Urboot `UART0 115200`).
Репозиторий содержит **только исходники, файлы тулчейнов, автотест, текстовые логи и документацию** — без кэшей сборки и бинарных артефактов.

## Структура папки `P01/`

```text
P01/
├── README.md                              # этот обзор
├── PROTOCOL.md                            # полная спецификация протокола TRAFFIC/2
├── REPRODUCE.md                           # воспроизведение любым тулчейном (IDE / CLI / PlatformIO / Make / CMake / .NET / Python)
├── .gitignore
├── Traffic-Light/
│   ├── README.md                          # схема ZYA0031, архитектура Timer1/Timer2/INT0, чек-лист Saleae
│   ├── RESULTS.md                         # сводка результатов: Flash/SRAM, автотест 41/41 PASS, логи v0.1 и v0.2
│   ├── logs/
│   │   ├── traffic_v1_uart_2026-12.txt    # живой UART-лог v0.1 (TRAFFIC/1)
│   │   └── p01_traffic2_20261224_172232.log # живой автотест v0.2 (TRAFFIC/2, 41/41 PASS)
│   └── NANO_P01_TrafficUnified/
│       ├── NANO_P01_TrafficUnified.ino    # единый скетч (10392 Б Flash, 687 Б SRAM)
│       ├── sketch.yaml                    # профиль arduino-cli (default_fqbn)
│       ├── platformio.ini                 # сборка в PlatformIO (UART + USBasp)
│       ├── Makefile                       # сборка/прошивка через arduino-cli + avrdude
│       ├── arduino-cli.txt                # однострочник PowerShell
│       ├── Run-P01Tests.ps1               # автотест 41 проверки по UART0
│       └── Run-P01Tests.cmd               # лаунчер автотеста для Windows
└── GUI/
    ├── README.md                          # обзор клиентов и статусы проверок
    ├── .gitignore
    ├── Python/                            # Python 3 + Tkinter + unittest
    ├── CSharp/                            # WinForms (PowerShell 5.1 / csc.exe / .NET SDK .csproj)
    └── Qt/                                # C++17 / Qt 5–6 (CMakePresets, qmake, MSVC packaging)
```

## Быстрый старт

1. **Схема и прошивка:** см. [`Traffic-Light/README.md`](Traffic-Light/README.md) и [`REPRODUCE.md`](REPRODUCE.md).
2. **Протокол обмена:** см. [`PROTOCOL.md`](PROTOCOL.md) (`AUTO`, `MANUAL`, `NIGHT`, `FAULT`, `TICK`/`DIRECT`, `STALL`, `REGS`).
3. **Подтверждённые результаты:** см. [`Traffic-Light/RESULTS.md`](Traffic-Light/RESULTS.md) (`PASS=41 | FAIL=0 | SKIP=0`, `Flash 10392 Б`, `SRAM 687 Б`, живой запуск `TrafficControl.exe`; физический захват `Saleae Logic 2` — `NOT RUN`).
4. **Настольные клиенты:** см. [`GUI/README.md`](GUI/README.md).

## Видеоматериалы

- **NANO-P01.1** (Arduino IDE, `arduino-cli`, автотест `.cmd` и разбор лога `41/41 PASS`): https://youtube.com/shorts/wa3_-ScBSR0
- **Полный каталог видео курса KONTAKTS:** https://aidevelopersmonster.github.io/Arduino-Nano/videos/
- **Канал KONTAKTS:** https://www.youtube.com/@KONTAKTS
