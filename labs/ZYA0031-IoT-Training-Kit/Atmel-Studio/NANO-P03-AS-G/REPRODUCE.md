# Воспроизведение NANO-P03-AS-G (Atmel Studio 7 / AVR-GCC / Makefile / Единый GUI)

Проект не зависит от `Arduino Core` и собирается стандартным `avr-gcc` + `avr-libc`.

---

## 1. Сборка в Atmel Studio 7 / Microchip Studio 7
1. Откройте **`NANO-P03-AS-G.atsln`**.
2. Выберите конфигурацию **`Release`** (`-Os -std=gnu99 -flto -Wl,--gc-sections -lm`) и выполните **`Build → Build Solution (F7)`**.
3. Прошейте `NANO-P03-AS-G\Release\NANO-P03-AS-G.hex` на Nano (`ATmega328PB`, Urboot `UART0 115200`):
   ```powershell
   avrdude -c urclock -p m328pb -P COM4 -b 115200 -D -xnometadata -U "flash:w:NANO-P03-AS-G\Release\NANO-P03-AS-G.hex:i"
   ```
   *(Либо через ISP USBasp: `avrdude -c usbasp-clone -p m328pb -P usb -U flash:w:...`)*

## 2. Автоматическая сборка + замер Flash/SRAM + прошивка + 26 тестов (Windows)
Из папки `NANO-P03-AS-G/`:
* Двойной клик по **`Build-And-Test-AS.cmd`** (или `.\Build-And-Test-AS.ps1 -Port COM4`, опционально `-SkipBuild`, `-SkipFlash`, `-SkipButton`).
* Скрипт автоматически находит `avr-gcc` (Atmel/Microchip Studio 7 или `Arduino15`), `ATmega_DFP` и `avrdude`, собирает `.elf`/`.hex`, печатает `avr-size`, прошивает плату и выполняет 26 проверок протокола **`THERM/1`** с сохранением лога.

## 3. Автономная сборка через `Makefile` (Linux / macOS / MSYS2)
```bash
cd NANO-P03-AS-G
make all
make flash PORT=/dev/ttyUSB0     # UART / Urboot
make flash-usbasp                # ISP USBasp
```
*(Если на системе используется старый `avr-gcc` без встроенной поддержки `atmega328pb`, передайте путь к Device Pack: `make all DFP_FLAGS="-B /path/to/ATmega_DFP/gcc/dev/atmega328pb -I /path/to/ATmega_DFP/include"`.)*

## 4. Запуск единого настольного GUI (без дублирования кода)
Прошивка полностью совместима по контракту **`THERM/1`** со всеми тремя GUI-клиентами из соседнего каталога Arduino-прохода:
* **Python / Tkinter (основной, 3 вкладки):** `..\..\Arduino-IDE\P03\GUI\Python\Start-ThermGUI.cmd`
* **C# WinForms (Windows без SDK):** `..\..\Arduino-IDE\P03\GUI\CSharp\Start-ThermControl.cmd`
* **C++17 / Qt 5–6:** `..\..\Arduino-IDE\P03\GUI\Qt\Build-ThermControl-MSVC.cmd`

Подключитесь к COM-порту платы (`115200`), и сразу заработают живой график, светофор, `PID`, `AUTOTUNE`, `SOAK`/`RAMP`/`SCHED`, `DELAY`, `EEPROM` и `DIAG`. Дополнительные bare-metal команды **`TONOFF <t_on> <t_off>`**, **`THRESH`** и **`INFO`** отправляются через нижнюю строку ввода «Команда» любого из трёх GUI.
