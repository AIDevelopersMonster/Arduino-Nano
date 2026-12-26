# NANO-P01 TRAFFIC/2 — Исходники GUI и тулчейны

Три независимых настольных клиента для скетча `NANO_P01_TrafficUnified.ino` (протокол **`TRAFFIC/2`**, `UART0 115200 8N1`, `ATmega328PB`, `16 МГц`). В репозитории хранятся **только исходный код, файлы сборки и инструкции** — без промежуточных каталогов сборки (`build-msvc/`, `dist/`) и бинарников (готовые архивы `.exe`/DLL публикуются в GitHub Releases).

Каждый клиент реализует две вкладки:

1. **«Работа (TRAFFIC/2)»** — мнемосхема R/Y/G, 4 режима светофора (`AUTO`, `MANUAL`, `NIGHT`, `FAULT`), выбор движка `Timer1` (`TICK /256` и `DIRECT /1024`), `BASE`, `RATIO`, `GREEN_BLINK`, `IRQ/POLL`, `TRACE`, `STALL`, счётчики `RAW/IGN/ACC/DROP`, временная диаграмма UART-событий и журнал команд.
2. **«Прошивка и инструменты»** — автопоиск локальных `arduino-cli`, `Arduino IDE` и `avrdude`, автоматическое освобождение COM-порта перед прошивкой, сборка/загрузка скетча и read-only диагностика `urclock` / `usbasp` (`-n -v`).

## Выбор клиента и тулчейна

| Клиент | Папка | ОС | Чем собрать / запустить (любой удобный путь) | Подробнее |
|---|---|---|---|---|
| **Python / Tkinter** | `Python/` | Windows, Linux, macOS | `python traffic_gui.py` (или `Start-TrafficGUI.cmd`), опционально `pyinstaller` | [Python/README.md](Python/README.md) |
| **C# WinForms** | `CSharp/` | Windows 10/11 | PowerShell 5.1 без SDK (`Start-TrafficControl.cmd`), встроенный `csc.exe` (`Build-CSharp-Exe.cmd`) или `.NET SDK` / Visual Studio (`TrafficControl.csproj`) | [CSharp/README.md](CSharp/README.md) |
| **C++17 / Qt 5–6** | `Qt/` | Windows, Linux, macOS | `CMake` (MSVC, MinGW, GCC, Clang), `CMakePresets.json`, `Qt Creator`, `qmake` (`TrafficControl.pro`) | [Qt/README.md](Qt/README.md) |

## Размещение в репозитории

Ожидаемый путь: `examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P01/GUI/`.
Все клиенты автоматически ищут `NANO_P01_TrafficUnified/NANO_P01_TrafficUnified.ino` вверх по дереву каталогов без жёстких локальных путей.

## Что НЕ коммитить в Git

Локальный `.gitignore` исключает `build-*/`, `dist/`, `bin/`, `obj/`, `*.exe`, `*.dll`, `*.obj`, `*.zip`, `*.sha256.txt`, `__pycache__/`. Готовый автономный пакет Windows x64 (`TrafficControl-win64-*.zip` + `.sha256.txt`), собранный через `Qt/Package-TrafficControl.ps1`, прикладывается к разделу **Releases** на GitHub.

## Статус проверок

| Компонент | Проверено | Примечание |
|---|---|---|
| `Qt/main.cpp` + `protocol.h` + `protocol_test.cpp` | `BUILD + CTEST + LIVE HW PASS` | Собрано MSVC 2022 x64 + Qt 6.8.3 (`TrafficControl.exe`), проверены 4 режима (`AUTO`, `MANUAL`, `NIGHT`, `FAULT`) на реальной плате ATmega328PB |
| `CSharp/TrafficControl.cs` + `Start-TrafficControl.ps1` | `BUILD + SELF-TEST PASS` | Компиляция на лету через PowerShell 5.1 + .NET Framework; добавлены `Program.cs`, `TrafficControl.csproj`, `Build-CSharp-Exe.cmd` |
| `Python/traffic_gui.py` + `tests/test_protocol.py` | `SYNTAX + UNIT TEST PASS (5/5)` | Кросс-платформенный исходник; зависимости описаны в `requirements.txt` |
| Физический захват фронтов (Saleae Logic 2) | `NOT RUN` | Графики в GUI строятся по UART-событиям `EV`/`STATE`, а не по щупам анализатора |
