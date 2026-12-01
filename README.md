# Arduino Nano — практическое руководство KONTAKTS

Редакция 0.1. Классические платы Nano с ATmega328P и ATmega328PB. Windows, Arduino IDE, Microchip Studio, USBasp и AVRDUDE.

## С чего начать

1. [Определить плату и подключение](hardware/README.md).
2. [Установить и проверить Arduino IDE, Arduino AVR Boards или MiniCore](docs/Arduino-IDE.md).
3. [Подключить USBasp](docs/USBasp.md), если требуется ISP.
4. [Работать с памятью через AVRDUDE или AVRDUDESS](docs/AVRDUDE.md).
5. [Разобраться с загрузчиками](docs/Bootloaders.md), если обычная загрузка не работает или требуется восстановление.
6. [Настроить Microchip Studio](docs/Microchip-Studio.md) для C/C++.
7. [Использовать toolchain и Arduino CLI](docs/Toolchain.md).

Начинающим достаточно платы, USB-кабеля с линиями данных и Arduino IDE. Остальные инструменты устанавливаются по необходимости. Не нужно повторять эксперименты предыдущего курса USBasp. Руководства содержат применимые инструкции, без журналов испытаний.

- [Программа дальнейшего изучения](ROADMAP.md)
- [Blink для Arduino IDE](examples/Blink/Blink.ino)
- [Blink на C](examples/Blink_C/main.c)
- [Дополнительные утилиты](tools/README.md)

## Инженерно-учебные статьи и лаборатории

- ISP — [RU](articles/ISP_RU.md) | [EN](articles/ISP_EN.md) | [DOI](https://doi.org/10.5281/zenodo.24698554).
- AVR-07 — AVR GNU Toolchain 4.0.0: [RU](articles/AVR_Toolchain_4_RU.md) | [EN](articles/AVR_Toolchain_4_EN.md) | [DOI](https://doi.org/10.5281/zenodo.24703519).
- AVR-08 — MPLAB for VS Code, OpenAI Codex и AVR GNU Toolchain 4.0.0: [RU](articles/AVR_MPLAB_Codex_RU.md) | [EN](articles/AVR_MPLAB_Codex_EN.md) | [DOI](https://doi.org/10.5281/zenodo.24710114) | [Видео](https://youtu.be/GC1nk4ypmdc) | [Практическое приложение](labs/AVR-08-MPLAB/README.md).

[Оглавление статей](articles/README.md).
