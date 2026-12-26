# Воспроизведение NANO-P02 любым тулчейном

Все компоненты `P02` хранятся в репозитории в виде исходников и стандартных файлов сборки. Повторить сборку прошивки, автотест и любой из трёх GUI можно на Windows, Linux или macOS.

---

## 1. Прошивка `NANO_P02_NightSleep.ino` (ATmega328PB, 16 МГц)

Исходник и профили сборки лежат в [`NANO_P02_NightSleep/`](NANO_P02_NightSleep/).

### Вариант A — Arduino IDE 2.x (Windows / Linux / macOS)
1. Добавьте в *Preferences → Additional Boards Manager URLs*:
   `https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json`
2. В *Boards Manager* установите **MiniCore**.
3. Откройте `NANO_P02_NightSleep.ino` и выберите в меню *Tools*:
   - **Board:** `MiniCore → ATmega328`
   - **Variant:** `328PB`
   - **Clock:** `External 16 MHz`
   - **BOD:** `BOD 2.7V`
   - **EEPROM:** `EEPROM retained`
   - **Compiler LTO:** `LTO enabled`
   - **Bootloader:** `Yes (UART0)` · **Baud rate:** `115200`
4. Выберите порт платы и нажмите **Upload**.

### Вариант B — `arduino-cli` (`sketch.yaml`)
В папке скетча лежит [`sketch.yaml`](NANO_P02_NightSleep/sketch.yaml) с `default_fqbn`:

```bash
# Одноразовая установка MiniCore
arduino-cli config add board_manager.additional_urls https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json
arduino-cli core update-index
arduino-cli core install MiniCore:avr

# Сборка и загрузка из папки NANO_P02_NightSleep/
arduino-cli compile .
arduino-cli upload -p COM4 .            # на Linux: -p /dev/ttyUSB0
arduino-cli monitor -p COM4 -c baudrate=115200
```

### Вариант C — PlatformIO (`platformio.ini`)
В папке скетча лежит [`platformio.ini`](NANO_P02_NightSleep/platformio.ini) (`src_dir = .`):

```bash
pio run
pio run -t upload --upload-port COM4    # UART / Urboot
pio run -e usbasp -t upload             # альтернативно через ISP USBasp
pio device monitor
```

### Вариант D — `Makefile` + `avrdude` (Linux / macOS / MSYS2 / MinGW)
```bash
make compile
make upload PORT=/dev/ttyUSB0
make hex                                # экспорт .hex в ./build
make flash-hex PORT=/dev/ttyUSB0
make probe-urclock PORT=/dev/ttyUSB0
```

---

## 2. Автоматический тест стенда (`Run-P02Tests.ps1/.cmd`)

Из папки [`NANO_P02_NightSleep/`](NANO_P02_NightSleep/):
- **Двойной клик (Windows):** `Run-P02Tests.cmd`
- **PowerShell:** `.\Run-P02Tests.ps1 -Port COM4` (опционально `-SkipFlash`, `-SkipButton`)

Скрипт собирает и прошивает плату, проверяет регистры `ATmega328PB` (`PRR0`, `PRR1`, `ACSR`, `DIDR0`, `XFDCSR`), опрос `DS1307Z`, `SENSOR`, гистерезис `RG1`, политики `AND/OR/LDR/RTC`, чистый возврат в сон после `2` циклов без лишнего `GREEN`, реальный сон `SLEEP IDLE` (`OC1A`, `TIMSK1=0`), глубокий сон `SLEEP PWRDOWN` (`WDT 500 мс` + пробуждение `25 мс UART Break`), негативные проверки парсера и живую кнопку `SW1`.

---

## 3. Настольные GUI-клиенты (`GUI/`)

### Python / Tkinter (Windows / Linux / macOS)
```bash
cd GUI/Python
pip install -r requirements.txt
python -m unittest discover -s tests -v
python night_gui.py
```
На Windows также доступен запуск двойным кликом по [`GUI/Python/Start-NightGUI.cmd`](GUI/Python/Start-NightGUI.cmd).

### C# WinForms (Windows)
- **Без SDK (PowerShell 5.1):** двойной клик по [`GUI/CSharp/Start-NightControl.cmd`](GUI/CSharp/Start-NightControl.cmd) или самотест:
  ```powershell
  powershell.exe -STA -NoProfile -ExecutionPolicy Bypass -File GUI\CSharp\Start-NightControl.ps1 -SelfTest
  ```
- **Одиночный `.exe` через встроенный `csc.exe`:** двойной клик по [`GUI/CSharp/Build-CSharp-Exe.cmd`](GUI/CSharp/Build-CSharp-Exe.cmd) → `dist\NightControl.exe`.
- **Через `.NET 8 SDK` / Visual Studio:** `dotnet build GUI/CSharp/NightControl.csproj -c Release`.

### C++17 / Qt 5–6 (`GUI/Qt/`)
- **Windows MSVC 2022 x64 + упаковка в переносимый `.zip`:** двойной клик по [`GUI/Qt/Build-NightControl-MSVC.cmd`](GUI/Qt/Build-NightControl-MSVC.cmd) (или передайте путь к Qt аргументом).
- **CMake Presets (Windows / Linux / macOS):**
  ```bash
  cd GUI/Qt
  cmake --preset linux-release            # или msvc-x64 / mingw-release / macos-release
  cmake --build --preset linux-release
  ctest --preset linux-release
  ```
- **Автономный юнит-тест парсера без Qt:**
  ```bash
  g++ -std=c++17 -Wall -Wextra GUI/Qt/protocol_test.cpp -o protocol_test && ./protocol_test
  ```
