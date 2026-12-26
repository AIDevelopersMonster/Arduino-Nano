# Воспроизведение NANO-P03 любым тулчейном

**Редакция v0.4 (26.12.2026) — кандидат на аппаратную проверку.** Исходники исправлены; регрессионные тесты на ПК пройдены. AVR-сборка и повторный аппаратный прогон ещё не выполнены. Результаты 24/24, Flash/SRAM и DOCX относятся к исторической v0.3. См. [изменения и критерии приёмки](V04-REGRESSION.md).

Все компоненты `P03` хранятся в репозитории в виде исходников и стандартных профилей сборки. Повторить сборку прошивки, автотест и любой из трёх GUI можно на Windows, Linux или macOS.

---

## 1. Прошивка `NANO_P03_ThermostatPID.ino` (ATmega328PB, 16 МГц)

Исходник и тулчейны лежат в [`NANO_P03_ThermostatPID/`](NANO_P03_ThermostatPID/).

### Вариант A — Arduino IDE 2.x
1. Добавьте URL ядра **MiniCore**: `https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json` и установите **MiniCore**.
2. Откройте `NANO_P03_ThermostatPID.ino` и выберите:
   - **Board:** `MiniCore → ATmega328` · **Variant:** `328PB`
   - **Clock:** `External 16 MHz` · **BOD:** `BOD 2.7V` · **EEPROM:** `EEPROM retained`
   - **Compiler LTO:** `LTO enabled` · **Bootloader:** `Yes (UART0)` · **Baud rate:** `115200`
3. Нажмите **Upload**.

### Вариант B — `arduino-cli` (`sketch.yaml`)
```bash
cd NANO_P03_ThermostatPID
arduino-cli compile .
arduino-cli upload -p COM4 .            # на Linux: -p /dev/ttyUSB0
arduino-cli monitor -p COM4 -c baudrate=115200
```

### Вариант C — PlatformIO (`platformio.ini`)
```bash
cd NANO_P03_ThermostatPID
pio run
pio run -t upload --upload-port COM4    # UART / Urboot
pio run -e usbasp -t upload             # альтернативно через ISP USBasp
```

### Вариант D — `Makefile` + `avrdude`
```bash
cd NANO_P03_ThermostatPID
make compile
make upload PORT=/dev/ttyUSB0
make hex
```

---

## 2. Автоматический тест стенда (`Run-P03Tests.ps1/.cmd`)

Из папки [`NANO_P03_ThermostatPID/`](NANO_P03_ThermostatPID/):
- **Windows:** двойной клик по **`Run-P03Tests.cmd`** или `.\Run-P03Tests.ps1 -Port COM4` (опционально `-SkipFlash`, `-SkipButton`).
- Проверяет сборку/прошивку, регистры всех 4 таймеров `ATmega328PB` (`T1/T2/T3/T4`), `DIDR0=0x02`, `ACSR=0x80`, самодиагностику `VCC/ADC8`, все 4 топологии (`1H/1C/2HC/2ST`), `START_DELAY`, `PID` и `AUTOTUNE` на `PLANT`, `SOAK`, аварии `FAULT/ACK`, `EEPROM CRC8`, негативный парсер, реальный `NTC` (`A1`) и живую `SW1`.

---

## 3. Настольные GUI-клиенты (`GUI/`)

### Python / Tkinter (рекомендуется как основной)
```bash
cd GUI/Python
pip install -r requirements.txt
python -m unittest discover -s tests -v
python therm_gui.py
```
На Windows: двойной клик по [`GUI/Python/Start-ThermGUI.cmd`](GUI/Python/Start-ThermGUI.cmd).

### C# WinForms (Windows)
- **Без SDK (PowerShell 5.1):** [`GUI/CSharp/Start-ThermControl.cmd`](GUI/CSharp/Start-ThermControl.cmd) или самотест `powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File GUI\CSharp\Start-ThermControl.ps1 -SelfTest`.
- **Одиночный `.exe` через `csc.exe`:** [`GUI/CSharp/Build-CSharp-Exe.cmd`](GUI/CSharp/Build-CSharp-Exe.cmd) → `dist\ThermControl.exe`.
- **Через `.NET 8 SDK`:** `dotnet build GUI/CSharp/ThermControl.csproj -c Release`.

### C++17 / Qt 5–6 (`GUI/Qt/`)
- **Windows MSVC 2022 x64 + упаковка `.zip`:** [`GUI/Qt/Build-ThermControl-MSVC.cmd`](GUI/Qt/Build-ThermControl-MSVC.cmd).
- **CMake Presets:**
  ```bash
  cd GUI/Qt
  cmake --preset linux-release            # или msvc-x64 / mingw-release / macos-release
  cmake --build --preset linux-release
  ctest --preset linux-release
  ```
- **Автономный тест парсера без Qt:**
  ```bash
  g++ -std=c++17 -Wall -Wextra GUI/Qt/protocol_test.cpp -o protocol_test && ./protocol_test
  ```
