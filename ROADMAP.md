# Программа курса Arduino Nano

Редакция 0.1. Справочный блок уже освоен: его изучение не требует повторной записи видео. Новые лабораторные работы открываются отдельно по мере необходимости; номера предварительные.

## Часть I. Практические руководства

| Тема | Руководство |
|---|---|
| Платы ATmega328P и ATmega328PB | [Аппаратная часть](hardware/README.md) |
| USBasp, WinUSB, ISP | [USBasp](docs/USBasp.md) |
| AVRDUDE, AVRDUDESS, резервирование | [Программирование и память](docs/AVRDUDE.md) |
| Arduino IDE, MiniCore | [Arduino IDE](docs/Arduino-IDE.md) |
| Optiboot и Urboot | [Загрузчики](docs/Bootloaders.md) |
| Microchip Studio, C/C++, Arduino Core | [Microchip Studio](docs/Microchip-Studio.md) |
| AVR-GCC, Arduino CLI и бинарные форматы | [Toolchain](docs/Toolchain.md) |

## Часть II. Практика с периферией

Теоретическая основа: ATmega328PB — архитектура, память и аппаратная периферия: [DOI](https://doi.org/10.5281/zenodo.24746544) · [Видео / Video](https://youtu.be/02j07lSs8nQ).

Предварительные темы, не отчёты о выполненных работах: GPIO; время и неблокирующие алгоритмы; ADC; PWM; аппаратные таймеры; прерывания; UART; I2C/TWI; SPI; EEPROM; watchdog и энергосбережение; дополнительные периферийные блоки ATmega328PB; библиотеки, внешние модули, законченные устройства. Порядок и объём уточняются перед началом работ. Нумерацию NANO-XX назначаем при открытии лабораторной, не превращаем руководства в обязательные новые лабораторные.

## Часть III. Современная инструментальная среда AVR

| Работа | Содержание | Состояние |
|---|---|---|
| AVR-07 | [Автономный AVR GNU Toolchain 4.0.0](articles/AVR_Toolchain_4_RU.md) | Установка и ручная сборка ATmega328P/PB подтверждены |
| AVR-08 | [MPLAB for VS Code + OpenAI Codex](labs/AVR-08-MPLAB/README.md) | SOFTWARE PASS: совпадение SHA-256 секций `.text` для Blink; [видео](https://youtu.be/GC1nk4ypmdc) |
| AVR-09 | [ATmega328PB: MPLAB, Codex, Urboot и аппаратные испытания](labs/AVR-09-MPLAB-PB/README.md) | BOARD PASS: UART, PB5, Timer1, запись и verify через VS Code; [протокол](labs/AVR-09-MPLAB-PB/RESULTS.md) |
