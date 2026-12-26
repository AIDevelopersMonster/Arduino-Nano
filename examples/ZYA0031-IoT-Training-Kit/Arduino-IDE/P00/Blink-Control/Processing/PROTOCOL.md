# Протокол BLINKCTRL/1 — совместимость P00.4 → P00.5

Источник: опубликованный файл NANO_P00_4_BlinkControl.ino, Git blob SHA 61f275a4d1b982f4c0151cc976d5e6931c145254 (main на момент проверки). README blob SHA 7332c1fee427d3a42a7f213d97e411311dea65b6. 
[Оригинал](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/main/examples/ZYA0031-IoT-Training-Kit/Arduino-IDE/P00/Blink-Control/NANO_P00_4_BlinkControl/NANO_P00_4_BlinkControl.ino).

UART0: ASCII, 115200, 8N1, без flow control в приложении. Отправка LF, приём LF/CRLF. Длительности целые, 100–60000 мс. Регистр символов важен.

| TX | RX | Действие |
|---|---|---|
| GET | STATE RUN/STOP Ton Toff ON/OFF | Снимок состояния |
| SET 200 800 | STATE … 200 800 … | Меняет длительности; не сбрасывает текущую фазу |
| RUN | STATE RUN … ON (при переходе STOP→RUN) | Первый уровень ON |
| STOP | STATE STOP … OFF | Останавливает LED |
| Невалидная команда | ERR … | Ошибка |

Спонтанные сообщения: при загрузке BLINKCTRL/1 и STATE STOP 500 500 OFF; при штатных переходах в loop — LED ON / LED OFF. RUN из STOP и STOP сообщают уровень посредством STATE, не отдельным LED-событием. Параметры RAM, не EEPROM.

Парсер отдельный, проверяет форму/диапазон, отбрасывает недопустимые/слишком длинные кадры. Управление активируется только после STATE. Команды ожидают ответ, GET отправляется периодически. Никаких дополнительных команд или изменений прошивки. При USB-сбросе значения могут вернуться к 500/500.

Документация Processing: https://processing.org/reference/libraries/serial/Serial
