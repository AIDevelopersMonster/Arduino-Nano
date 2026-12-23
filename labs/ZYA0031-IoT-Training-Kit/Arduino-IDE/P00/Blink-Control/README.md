# P00.4 — Blink Control: UART + GUI (v0.1)

Дополнение к проверке Arduino CLI и Urboot; карта стенда остаётся отдельным этапом подготовки P00. Используем только встроенный LED_BUILTIN (D13), без дополнительных модулей. Arduino IDE / MiniCore 3.1.3, ATmega328PB, external 16 MHz, UART0, 115200 baud. GUI Python/Tkinter + pyserial. [C# WinForms](CSharp/README.md) — GUI WORKS по сообщению пользователя. [C++/Qt](Qt/README.md) — третий клиент, GUI WORKS по сообщению пользователя; [сборка переносимого пакета Windows x64](Qt/README.md#переносимый-пакет-windows-x64) подготовлена.

**[Полная инструкция воспроизведения](REPRODUCE.md)** · **[Результаты испытаний](RESULTS.md)** · **[Видео NANO-P00.4](https://youtu.be/ofwgdxQf_5w)**

COM4 — только пример из демонстрации и редактируемое начальное значение GUI. Все клиенты позволяют выбрать фактический порт. Ни один исходник не требует личного пути или фиксированного рабочего каталога.

## NANO-P00.5 — Processing (четвёртый GUI)

[Исходники, запуск и временная диаграмма UART](Processing/README.md) · [результаты](Processing/TEST-STATUS.md) · [видео](https://youtu.be/vwhD4zshabo). GUI WORKS по сообщению пользователя, общая прошивка BLINKCTRL/1 не изменена.

## Команды
ASCII, одна строка с LF (CRLF допустим), 115200 8N1.

| Команда | Действие |
|---|---|
| GET | Запрос состояния |
| RUN | Запуск мигания (первый импульс ON) |
| STOP | Остановка и LED OFF |
| SET 200 800 | Интервалы ON и OFF в миллисекундах (каждый 100–60000) |

Ответ `STATE RUN 200 800 ON` означает активное мигание, 200 ms ON, 800 ms OFF, текущий логический выход ON. На фронтах передаются `LED ON` / `LED OFF`. При ошибке `ERR ...`. Период T = Ton + Toff, частота f = 1000/T (Гц), заполнение D = Ton/T. Старт после сброса STOP, 500/500. Параметры RAM, не EEPROM. GUI показывает состояние, сообщённое устройством, а не физически измеренную яркость. Отсоединение GUI не останавливает программу; нажмите Stop blink перед отключением, если хотите выключить LED. Новые интервалы применяются к текущей фазе без принудительного сброса.

## Windows / PowerShell

Закройте терминал Arduino CLI (Ctrl+C), IDE Serial Monitor и другие программы, занявшие порт Nano. Используйте Nano без дополнительных нагрузок.

```powershell
$fqbn = "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200"
arduino-cli compile --fqbn $fqbn .\NANO_P00_4_BlinkControl
$port = Read-Host "COM port of Nano (for example COM4)"
arduino-cli upload -p $port --fqbn $fqbn .\NANO_P00_4_BlinkControl --verbose
python -m pip install -r requirements.txt
python blink_gui.py
```

Команда upload заменяет текущий скетч, не предназначена для изменения фьюзов или загрузчика. В GUI выберите фактический COM-порт, Connect, затем Start blink/Stop blink и задайте интервалы, Apply. Для запуска другой программы закройте GUI. COM-порт зависит от конкретного компьютера.

## Критерии
1. Старт после сброса: STOP и LED OFF.
2. RUN: LED мигает; STOP: LED выключен.
3. SET 200 800: T=1000 ms, D=20%; SET 1000 1000: T=2000 ms, D=50%.
4. GUI показывает подтверждённое состояние и переключения LED, а не просто отправленные команды.
5. Невалидный интервал отклоняется. При потере связи GUI не заявляет прежнее состояние актуальным.

## Статус
Предыдущий скетч P00.4: Arduino CLI compile 2166 B, upload через urclock COM4, UART вывод LED ON/OFF подтверждён пользователем. AVRDUDE из MiniCore применил -V (отдельная верификация не выполнялась).
Новая прошивка Blink Control: тест логики команд и интервалов на настольном C++ с имитацией Arduino API — PASS; синтаксис Python — PASS. Пользователь подтвердил работоспособность Python, C# и C++/Qt GUI на Windows с реальной Nano (22.12.2026) — GUI WORKS. Отдельные логи компиляции новой прошивки и результаты каждого критерия выше (RUN/STOP, различные интервалы, ошибочные значения, потеря связи) ещё не представлены; точность интервалов не измерена.

Проверка host-теста из корня этой папки (g++): `g++ -std=c++17 -I tests tests/test.cpp -o test && ./test`. Это тест логики, не моделирование AVR.
