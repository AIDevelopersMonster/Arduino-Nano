# NANO-P02 NIGHT/1 — C++17 / Qt GUI (`NightControl`)

Нативный кросс-платформенный клиент для `NANO_P02_NightSleep.ino` (`NIGHT/1`, `ATmega328PB`).

- **Windows MSVC 2022 x64 (с упаковкой):** двойной клик по `Build-NightControl-MSVC.cmd` (или `Build-NightControl-MSVC.cmd "C:\Qt\6.8.3\msvc2022_64"`).
- **Qt Creator:** открыть `CMakeLists.txt` или `NightControl.pro`.
- **CMake Presets:** `cmake --preset msvc-x64` / `mingw-release` / `linux-release` / `macos-release`.
- **Автономный тест парсера:** `g++ -std=c++17 -Wall -Wextra protocol_test.cpp -o protocol_test && ./protocol_test`.
