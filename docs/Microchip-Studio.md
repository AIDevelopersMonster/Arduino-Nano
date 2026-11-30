# Microchip Studio: C, C++ и Arduino Core

## Установка и компоненты

Скачать [Microchip Studio](https://www.microchip.com/en-us/tools-resources/develop/microchip-studio) с официального сайта, если среды нет. Установить поддержку AVR 8-bit. В Tools → Device Pack Manager проверить наличие ATmega DFP и установить пакет с поддержкой нужного MCU при необходимости. Проверенная конфигурация: Studio 7.0.2594, AVR-GCC 5.4.0, ATmega_DFP 2.4.522. Не переустанавливать рабочую среду только ради совпадения версии.

Toolchain обычно находится по пути `C:\Program Files (x86)\Atmel\Studio\7.0\toolchain\avr8\avr8-gnu-toolchain\bin`. Проверка:

```powershell
$avrbin = "${env:ProgramFiles(x86)}\Atmel\Studio\7.0\toolchain\avr8\avr8-gnu-toolchain\bin"
& "$avrbin\avr-gcc.exe" --version
& "$avrbin\avr-objdump.exe" --version
```

## Первый проект C

File → New → Project → GCC C Executable Project. Выбрать ATmega328P или ATmega328PB, рабочий каталог без проблем с доступом (например, C:\AVR-Labs\NanoBlink). Вставить [пример C](../examples/Blink_C/main.c). F7 — Build Solution. В Properties → Toolchain → AVR/GNU C Compiler → Optimization установить `-Os` для компактного кода или `-Og` для отладки. Проверить `-mmcu`, используемый DFP и тактовую частоту. Результаты сборки находятся в Debug/Release; путь взять из журнала. Не путать F7 и загрузку на плату.

## External Tools: диагностика USBasp

Tools → External Tools → Add. Title: `USBasp Detect - 328P` (или 328PB). Command: абсолютный путь к avrdude.exe. Arguments:

```
-c usbasp-clone -p m328p -P usb -n -v
```

Для PB заменить m328p на m328pb. Initial directory: `$(TargetDir)`. Включить Use Output window; при настройке удобно Prompt for arguments. Запустить команду и получить сигнатуру. Этот пункт не записывает память.

## External Tools: UART-загрузка

Для платы с уже исправным загрузчиком настроить отдельный пункт. Подставить свой COM. Примеры аргументов (изменяют Flash приложения):

```
-c arduino -p m328p -P COM4 -b 115200 -D -U "flash:w:$(TargetDir)$(TargetName).hex:i"
```

```
-c urclock -p m328pb -P COM3 -b 115200 -D -xnometadata -U "flash:w:$(TargetDir)$(TargetName).hex:i"
```

Сначала F7, проверить успешную сборку, путь и устройство; затем запускать внешний инструмент. Для старого Optiboot-подобного профиля проверить протокол и скорость отдельно. Параметры urclock относятся к испытанному Urboot, не к произвольному загрузчику.

## Arduino Sketch / Arduino Core

Штатный импорт скетча в Studio — дополнительный, не обязательный путь. Старый импортёр рассчитан на Arduino IDE 1.x; Arduino IDE 2.x и сторонние пакеты плат могут не распознаваться. Не устанавливать старую IDE ради работы на C. Если нужен именно импорт, проверить совместимость уже имеющейся Arduino IDE 1.x и использовать стандартный профиль Nano/ATmega328P. File → New → Project → Create project from Arduino sketch; выбрать .ino, путь IDE и плату.

После импорта проверить оба проекта: ArduinoCore и приложение должны использовать один MCU, частоту и вариант платы. Для Nano/P: `-mmcu=atmega328p`, `-DF_CPU=16000000L`, `ARDUINO_AVR_NANO`, `eightanaloginputs`, `standard`. Если шаблон добавил второй пустой main.cpp, исключить только шаблонный файл из проекта (не удалять штатный src/core/main.cpp), выполнить Clean и Rebuild Solution и проверить дизассемблирование main: Arduino init, setup, loop. Не считать успешную сборку подтверждением исполнения скетча. Для PB использовать MiniCore/Arduino IDE либо самостоятельный C-проект; не подменять профиль простым изменением MCU в импортированном проекте.

## Программирование через ISP

См. [AVRDUDE](AVRDUDE.md) и [загрузчики](Bootloaders.md). Не создавать универсальную кнопку ISP Upload, которая стирает всё без проверки резервной копии и выбранного устройства.
