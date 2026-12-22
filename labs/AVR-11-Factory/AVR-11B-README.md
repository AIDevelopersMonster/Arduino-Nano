# AVR-11B — Urboot + InfoBlink: локальные WebUSB-программаторы

AVR-11A programmer and pure Urboot image unchanged. AVR-11B v0.4 provides two independent HTML pages. Independent ISP readback of the complete reference image passed; see the [test record](AVR-11B-RESULTS.md). The operator reports demonstrating all three programming modes in the video below. The exact build used in the recording and separate JSON programming logs have not been independently verified here.

## Видео лабораторной работы

- [Предыдущая работа AVR-11A — прошивка чистого Urboot прямо из браузера](https://youtu.be/aUjaJHv8rcU) · [протокол](AVR-11A-RESULTS.md).

- [AVR-11A | Urboot + InfoBlink — электронный паспорт Arduino Nano ATmega328PB и WebUSB-программатор](https://youtu.be/GYJGBoo96Qk) — электронный паспорт и WebUSB-программатор.

- [AVR-11B — Собственный WebUSB-программатор Arduino Nano ATmega328PB: Urboot и InfoBlink через USBasp](https://www.youtube.com/watch?v=F8H0DrCYYZw). Демонстрация записи чистого Urboot, отдельной записи InfoBlink и полной прошивки одним действием.
- [AVR-11B-2 — Прошиваем Urboot + InfoBlink через USBasp — полный образ Flash Arduino Nano ATmega328PB](https://youtu.be/1d9NZfH8Ivs).

## Запуск онлайн (GitHub Pages)

- **[Открыть полную прошивку Urboot + InfoBlink](https://aidevelopersmonster.github.io/Arduino-Nano/labs/AVR-11-Factory/avr11b.html)**
- **[Открыть раздельную запись Urboot и InfoBlink](https://aidevelopersmonster.github.io/Arduino-Nano/labs/AVR-11-Factory/avr11b-separate.html)**

Для онлайн-запуска нужен Chrome/Edge с WebUSB и USBasp с WinUSB; Python не требуется. Те же требования к плате и подтверждению операции записи. Вариант локального запуска сохранён ниже.

## Повторная прошивка и USBasp

22.12.2026: оператор обнаружил воспроизводимый сбой управляющих USB-команд после предыдущей загрузки. Физическое переподключение USBasp между операциями восстанавливает работоспособность. См. [журнал наблюдения и рабочий порядок](USBASP-RECONNECT.md). Причина не установлена; код программатора по этому наблюдению не менялся.

## AVR-11B v0.4 — локальный запуск

- [Полный программатор](avr11b.html) — [Start-AVR11B.cmd](Start-AVR11B.cmd).
- [Раздельный программатор](avr11b-separate.html) — [Start-AVR11B-Separate.cmd](Start-AVR11B-Separate.cmd).
- [Общий запускатель Python](start_avr11b.py), [бинарные эталоны](bin/), [протокол испытаний](AVR-11B-RESULTS.md).

Сохранить файлы в одном каталоге с подкаталогом bin и запустить соответствующий CMD (Python 3.8+, Chrome/Edge, WinUSB). Использовать одну страницу программатора за раз. AVR-11A v0.2 и AVR-11B v0.5 исправляют известные заводские/предыдущие настройки фьюзов ATmega328PB; полная запись стирает Flash и EEPROM, а не требует предварительно настроенной платы. LFUSE не меняется. При исходном HFUSE D7 перед стиранием временно устанавливается DF (EESAVE не защищает EEPROM); после записи восстанавливается D7. EFUSE устанавливается F5. Неизвестные начальные состояния блокируются. Приложение отдельно записывается без Chip Erase и без изменения EEPROM. Новые версии пока не испытаны на аппаратной плате. Полная прошивка стирает старое приложение. Не подключать два источника питания.

## InfoBlink

Open `firmware/InfoBlink/InfoBlink.ino` in Arduino IDE with MiniCore 3.1.3. Select ATmega328 / 328PB, External 16 MHz, Yes (UART0), baud 115200, EEPROM retained, BOD 2.7 V, select actual COM port. Standard Upload through USB-UART, not Upload Using Programmer; do not burn the bootloader again. Disconnect USBasp first; one power source. Compile and upload with verbose logs enabled. Open Serial Monitor 115200 with newline ending. INFO repeats the passport; PE repeats passive input sampling; HELP lists commands. Visual LED and UART RX/TX tests are independent. Compare live UID with AVRDUDE ISP UID. Port E never actively driven, internal pull-ups switched off after scan. The board hint is not routing proof.

Actual measurements: signature, UID, fuse/lock, boot CRC32, raw reset vector, EEPROM non-FF byte count, four PE input levels with/without pull-ups. CRC32 4422E520 was computed from the exact 384 B boot section of archived reference and is an identity check, not a cryptographic signature. Pin map and capacities are device reference values, not functional tests. Additional interfaces not activated.

Sources:
- https://onlinedocs.microchip.com/oxy/GUID-CBDC1838-0100-4F26-A45A-134958193C3B-en-US-4/GUID-6D4BB10B-985D-4E72-B3CE-B759DD89B4FA.html
- https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-86A5E9C7-7954-46AE-A60F-6FF502A8DFBB.html
- https://github.com/MCUdude/MiniCore/blob/v3.1.3/avr/variants/pb-variant/pins_arduino.h
- [AVR-11A hardware results](AVR-11A-RESULTS.md)

## AVR-11A historical local launcher

Place Start-AVR11A.cmd, start_avr11a.py, urboot-only.html, and bin/urboot-only.bin in the same AVR-11A directory layout. Double-click Start-AVR11A.cmd. Python 3.8+ only, no pip packages. Checks exact image length and SHA-256; listens on 127.0.0.1, tries 8767 through 8777, serves only the programmer page and boot image. Opens Chrome or Edge when detected; otherwise default browser. Keep window open, Ctrl+C to stop. If port changes, WebUSB may ask for permission again. No automatic hardware permission, erase or write. The browser's USBasp selection and explicit erase confirmation remain mandatory. No change to hardware-tested HTML.


## Версии AVR-11A v0.2 / AVR-11B v0.5 — изменение 22.12.2026

Исправлена прежняя ошибочная остановка на исходных FF DA FD FF. Поддерживаемые начальные HFUSE: DA/D7/DF, EFUSE: FD/F5, LFUSE FF, LOCK FF/CF. Процедура: проверка сигнатуры ATmega328PB, контроль SHA-256 образа, проверка начальных фьюзов, при необходимости временный HFUSE DF для разрешения стирания EEPROM, Chip Erase, проверка пустой Flash, запись образа, полное сравнение и SHA-256, финальный HFUSE D7 / EFUSE F5, проверка EEPROM=FF и LOCK=FF. Старые EEPROM-данные при полной прошивке теряются по решению оператора. Только режим 'приложение' не стирает Flash и EEPROM и требует правильный Urboot. Исторический отчёт AVR-11A v0.1 не является аппаратным подтверждением новой реализации. Новые версии должны пройти испытание на одной выбранной плате USBasp/ATmega328PB с независимой проверкой AVRDUDE.
