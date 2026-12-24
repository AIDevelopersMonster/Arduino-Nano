# Воспроизведение NANO-P01 любым тулчейном

Все компоненты `P01` хранятся в репозитории в виде исходников и стандартных файлов сборки. Повторить сборку прошивки, автотест и GUI можно любым привычным набором инструментов на Windows, Linux или macOS.

---

## 1. Прошивка `NANO_P01_TrafficUnified.ino` (ATmega328PB, 16 МГц)

Исходник и профили сборки лежат в [`Traffic-Light/NANO_P01_TrafficUnified/`](Traffic-Light/NANO_P01_TrafficUnified/).

### Вариант A — Arduino IDE 2.x (Windows / Linux / macOS)
1. Добавьте в *Preferences → Additional Boards Manager URLs*:
   `https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json`
2. В *Boards Manager* установите **MiniCore**.
3. Откройте `NANO_P01_TrafficUnified.ino` и выставите в меню *Tools*:
   - **Board:** `MiniCore → ATmega328`
   - **Variant:** `328PB`
   - **Clock:** `External 16 MHz`
   - **BOD:** `BOD 2.7V`
   - **EEPROM:** `EEPROM retained`
   - **Compiler LTO:** `LTO enabled`
   - **Bootloader:** `Yes (UART0)` · **Baud rate:** `115200`
4. Выберите порт платы и нажмите **Upload**.

### Вариант B — `arduino-cli` (`sketch.yaml`)
В папке скетча лежит [`sketch.yaml`](Traffic-Light/NANO_P01_TrafficUnified/sketch.yaml) с `default_fqbn`, поэтому длинный FQBN вручную вводить не нужно:

```bash
# Одноразовая установка MiniCore
arduino-cli config add board_manager.additional_urls https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json
arduino-cli core update-index
arduino-cli core install MiniCore:avr

# Сборка и загрузка из папки Traffic-Light/NANO_P01_TrafficUnified/
arduino-cli compile .
arduino-cli upload -p COM4 .            # на Linux: -p /dev/ttyUSB0
arduino-cli monitor -p COM4 -c baudrate=115200
```

### Вариант C — PlatformIO (VS Code или CLI, `platformio.ini`)
В папке скетча лежит [`platformio.ini`](Traffic-Light/NANO_P01_TrafficUnified/platformio.ini) с `src_dir = .` (переносить `.ino` в `src/` не требуется):

```bash
pio run
pio run -t upload --upload-port COM4    # UART / Urboot
pio run -e usbasp -t upload             # альтернативно через ISP USBasp
pio device monitor
```

*(Примечание: если локальный пакет `tool-avrdude` в PlatformIO не синхронизируется с загрузчиком `Urboot`, используйте загрузку через `arduino-cli` / `avrdude 8.x` или окружение `-e usbasp`.)*

### Вариант D — `Makefile` + `avrdude` (Linux / macOS / MSYS2 / MinGW)
```bash
make compile
make upload PORT=/dev/ttyUSB0
make hex                                # экспорт .hex в ./build
make flash-hex PORT=/dev/ttyUSB0        # прямая запись .hex через avrdude (urclock)
make probe-urclock PORT=/dev/ttyUSB0    # read-only проверка загрузчика (-n)
make probe-usbasp                       # read-only проверка ISP (-n)
```

---

## 2. Автоматический прогон протокола `TRAFFIC/2` (`41` проверка)

Из папки [`Traffic-Light/NANO_P01_TrafficUnified/`](Traffic-Light/NANO_P01_TrafficUnified/) (закройте перед запуском Serial Monitor и GUI):

- **Windows (двойной клик):** `Run-P01Tests.cmd`
- **PowerShell 7 / 5.1:**
  ```powershell
  pwsh -NoProfile -ExecutionPolicy Bypass -File .\Run-P01Tests.ps1 -Port COM4
  # без перепрошивки и без ожидания кнопки SW1:
  pwsh -NoProfile -ExecutionPolicy Bypass -File .\Run-P01Tests.ps1 -Port COM4 -SkipFlash -SkipButton
  ```

Эталонный лог прогона сохранён в [`Traffic-Light/logs/p01_traffic2_20261224_172232.log`](Traffic-Light/logs/p01_traffic2_20261224_172232.log) (`PASS=41 | FAIL=0 | SKIP=0`).

---

## 3. Настольные GUI-клиенты (`GUI/`)

Подробные команды под каждый компилятор и ОС вынесены в отдельные инструкции:

| Клиент | Тулчейны | Инструкция |
|---|---|---|
| **Python / Tkinter** | Python 3.8+, `pip`, `unittest`, опционально `pyinstaller` | [`GUI/Python/README.md`](GUI/Python/README.md) |
| **C# WinForms** | PowerShell 5.1 (без SDK), встроенный `csc.exe`, `.NET SDK` / Visual Studio / Rider (`TrafficControl.csproj`) | [`GUI/CSharp/README.md`](GUI/CSharp/README.md) |
| **C++17 / Qt 5–6** | Qt Creator, CMake (`CMakePresets.json`: MSVC x64, MinGW, Linux GCC/Clang, macOS), `qmake` (`TrafficControl.pro`) | [`GUI/Qt/README.md`](GUI/Qt/README.md) |
| **Свой клиент** | Любой язык по ASCII-спецификации `115200 8N1` | [`PROTOCOL.md`](PROTOCOL.md) |

---

## 4. Что идёт в Git, а что — в GitHub Releases

- **В Git:** только исходный код, профили сборки, автотесты, документация и текстовые логи (`.gitignore` блокирует `build*/`, `.pio/`, `dist/`, `*.exe`, `*.dll`, `*.hex`, `*.zip`).
- **В GitHub Releases:** готовый автономный архив Windows x64 (`TrafficControl-win64-*.zip` + `.sha256.txt`), собранный скриптом `GUI/Qt/Package-TrafficControl.ps1` вместе с `THIRD-PARTY-NOTICES.txt` и `Qt-LICENSES/` (требования LGPLv3 для динамически слинкованного Qt 6).
