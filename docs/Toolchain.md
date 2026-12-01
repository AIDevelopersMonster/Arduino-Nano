# Toolchain AVR: компилятор, анализ и Arduino CLI

## Что входит в инструментарий

| Средство | Назначение |
|---|---|
| avr-gcc / avr-g++ | Компиляция C / C++ и компоновка |
| avr-libc | Заголовки AVR, регистры, стандартные функции |
| Device Family Pack (DFP) | Поддержка конкретного MCU в Microchip Studio |
| avr-as / avr-ld / avr-ar | Ассемблер, компоновщик, библиотеки |
| avr-size | Размеры секций ELF |
| avr-objdump | Секции и дизассемблирование |
| avr-objcopy | Преобразование форматов |
| AVRDUDE | Запись/чтение памяти, не компилятор |
| Arduino CLI | Управление пакетами, сборка и загрузка скетчей |

Arduino IDE и Microchip Studio уже поставляют собственные toolchain. Не смешивать случайно версии компилятора, библиотек и DFP. Сначала проверять существующие пути и версии. ATmega328PB должен поддерживаться выбранным пакетом и компилятором.

## Файлы сборки

ELF — секции, адреса, символы и отладочная информация; HEX — адресные записи с контрольными суммами; BIN — непрерывные байты, начальный адрес нужно знать отдельно; EEP — данные для EEPROM; LSS — листинг; MAP — карта компоновки. Размер HEX на диске не равен занимаемой Flash.

```powershell
$avrbin = "${env:ProgramFiles(x86)}\Atmel\Studio\7.0\toolchain\avr8\avr8-gnu-toolchain\bin"
$elf = 'C:\path\Blink.elf'
$hex = 'C:\path\Blink.hex'
& "$avrbin\avr-size.exe" $elf
& "$avrbin\avr-objdump.exe" -h -S $elf
& "$avrbin\avr-objdump.exe" -d -C $elf | Select-String '<main>:' -Context 0,30
& "$avrbin\avr-objdump.exe" -h -b ihex $hex
```

Для HEX, который начинается с адреса 0 и не содержит загрузчик, после проверки адресов можно создать BIN:

```powershell
& "$avrbin\avr-objcopy.exe" -I ihex -O binary --gap-fill=0xFF $hex 'C:\path\Blink.bin'
```

Flash обычно оценивается по .text + .data, статическая SRAM — .data + .bss. Стек и динамическое использование памяти не входят в это число; загрузчик уменьшает доступный объём приложения. Сравнивать `-Og` и `-Os` при одинаковых исходниках и конфигурации. Не стирать плату для анализа файлов.

## Arduino CLI (необязательная установка)

Проверить `Get-Command arduino-cli -ErrorAction SilentlyContinue`. Arduino IDE 2 может содержать встроенный CLI, но для автономных команд удобно отдельное официальное приложение, только если его нет. Скачать с [Arduino CLI](https://arduino.github.io/arduino-cli/), распаковать, добавить в PATH. Не заменять рабочую конфигурацию IDE. Проверить:

```powershell
arduino-cli version
arduino-cli core list
arduino-cli board list
```

При отсутствии стандартного AVR core: `arduino-cli core update-index`, `arduino-cli core install arduino:avr`. Для PB добавить официальный MiniCore URL в собственную конфигурацию CLI (не удалять существующие URL), обновить индекс и установить `MiniCore:avr`; проверить точные опции командой `arduino-cli board details --fqbn MiniCore:avr:328`. Не угадывать clock/bootloader/variant.

Пример сборки классической Nano с новым загрузчиком, если установлен AVR core; путь соответствует каталогу скетча:

```powershell
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328 'C:\GitHub\Arduino-Nano\examples\Blink'
# Следующая команда записывает приложение; порт выбрать по факту:
arduino-cli upload -p COM4 --fqbn arduino:avr:nano:cpu=atmega328 'C:\GitHub\Arduino-Nano\examples\Blink'
```

Для старого профиля уточнить `cpu=atmega328old` через board details; для PB использовать проверенный FQBN MiniCore. CLI-команды здесь — справочная процедура, не отдельное подтверждение испытания в текущем курсе.

## Современный AVR GNU Toolchain и MPLAB for VS Code

- AVR-07: [автономная установка AVR GNU Toolchain 4.0.0](../articles/AVR_Toolchain_4_RU.md) (GCC 15.1.0).
- AVR-08: [подключение GCC 15.1.0 к MPLAB for VS Code и работа с Codex](../articles/AVR_MPLAB_Codex_RU.md). [Практическое приложение](../labs/AVR-08-MPLAB/README.md) и [видеолаборатория](https://youtu.be/GC1nk4ypmdc).

Для ATmega328P в AVR-08 подтверждена сборка через CMake 4.5.1 / Ninja 1.13.2 и ATmega_DFP 3.6.299. Секция `.text` (176 байт) имеет тот же SHA-256, что и при автономной сборке AVR-07. Аппаратные испытания не проводились.
