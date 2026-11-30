# Arduino IDE: установка и первая программа

## Что установить

[Arduino IDE 2.x](https://www.arduino.cc/en/software), пакет Arduino AVR Boards для стандартной Nano либо MiniCore для ATmega328PB. IDE включает компилятор и загрузчик-программатор через пакеты плат. Отдельный AVR-GCC для обычных скетчей не требуется. Если IDE уже есть, сначала проверить версию и установленные пакеты в Boards Manager.

## ATmega328P

1. Boards Manager: установить Arduino AVR Boards, если отсутствует.
2. Tools → Board → Arduino AVR Boards → Arduino Nano.
3. Tools → Processor → ATmega328P (современный Optiboot, обычно 115200) или ATmega328P (Old Bootloader, обычно 57600) для соответствующего старого загрузчика. Не угадывать по цвету PCB; выбрать установленный загрузчик.
4. Tools → Port: выбрать фактически появившийся COM.
5. File → Examples → 01.Basics → Blink либо открыть [наш пример](../examples/Blink/Blink.ino). Verify (Ctrl+R), затем Upload (Ctrl+U). LED D13 должен мигать. Если компиляция успешна, но загрузка нет — проверить порт, кабель, драйвер USB-UART, профиль процессора, скорость и RESET.

## ATmega328PB

В File → Preferences → Additional Boards Manager URLs добавить, сохранив существующие адреса:

```
https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json
```

Boards Manager → MiniCore → Install (известная рабочая версия 3.1.3). В Tools выбрать MiniCore → ATmega328; Variant → 328PB; Clock → External 16 MHz, если такой генератор действительно установлен; выбрать соответствующие текущему устройству Bootloader, BOD и EEPROM. Для Urboot UART0 выбрать профиль с загрузчиком UART0; COM-порт по факту. Обычная Upload не требует ISP.

Не путать выбор параметров меню с записью fuse. Burn Bootloader через USBasp изменяет загрузчик и конфигурацию и может стереть приложение и EEPROM; не требуется при уже исправном загрузчике. Upload Using Programmer (Ctrl+Shift+U) через USBasp — самостоятельная операция ISP, может стереть загрузчик. См. [USBasp](USBasp.md) и [загрузчики](Bootloaders.md).

## Базовый скетч

```cpp
void setup() { pinMode(LED_BUILTIN, OUTPUT); }
void loop() {
    digitalWrite(LED_BUILTIN, HIGH); delay(100);
    digitalWrite(LED_BUILTIN, LOW);  delay(900);
}
```

Время свечения номинально 100 мс, пауза 900 мс; действительные значения зависят от тактовой частоты и накладных расходов. Sketch → Export Compiled Binary — экспорт файла HEX. Для диагностики включить подробный вывод компиляции и загрузки в Preferences. Проверить `-mmcu` и `F_CPU`. Не принимать файл с именем `with_bootloader` за доказательство наличия загрузчика без анализа содержимого.

Документация: [MiniCore](https://github.com/MCUdude/MiniCore), [Arduino AVR Core](https://github.com/arduino/ArduinoCore-avr).
