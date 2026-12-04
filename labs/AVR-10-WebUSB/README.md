# AVR-10 — USBasp через WebUSB (READ ONLY)
Статус: WEBUSB ISP IDENTIFICATION PASS (v0.3), FULL FLASH READ VERIFY PASS (v0.1); запись ещё не испытана. 03.12.2026.

Видео лабораторной работы: [AVR-10 — USBasp через WebUSB (Shorts)](https://youtube.com/shorts/Rq0T9VrpL5s).

## Запуск (Windows, Edge / Chrome)
Скачайте index.html из этого каталога. Откройте PowerShell в каталоге файла:
```powershell
python -m http.server 8765 --bind 127.0.0.1
```
Откройте http://localhost:8765/index.html. Никаких внешних JS-зависимостей. Закройте AVRDUDE и Arduino IDE. WinUSB уже использовался в AVR-01. Подключать ISP при снятом питании; не соединять два источника питания.

1. Выбрать USBasp 16C0:05DC.
2. Сигнатура и Fuse. Ожидается 1E 95 16; любые другие сигнатуры останавливают работу.
3. Только для испытания AVR-10: прочитать Flash 32 КБ, скачать BIN и JSON.
4. Закрыть веб-сеанс и сравнить с независимым ISP-чтением той же платы:
```powershell
avrdude -c usbasp-clone -p m328pb -n -A -U flash:r:AVR10-reference.bin:r
Get-FileHash .\AVR10-flash.bin, .\AVR10-reference.bin -Algorithm SHA256
```
Размеры обоих файлов 32768. Сравнить fuse и сигнатуру с выводом AVRDUDE. При совпадении зафиксировать время и SCK, повторить на нескольких платах. Не использовать UART urclock как эталон неизменяющего чтения (AVR-09). При ошибке SCK не обновлять прошивку USBasp автоматически. ISP временно удерживает RESET.

## Источники и ограничения
[AVR ISP Web Programmer](https://github.com/wagiminator/wagiminator.github.io/tree/main/apps/avrisp), [AVRDUDE 8.3](https://github.com/avrdudes/avrdude/tree/v8.3). Проверены код USBasp, таблица ATmega328PB, сигнатура, страницы Flash. Сторонний интерфейс поддерживает запись Flash/fuse, но не полный экспорт Flash и не EEPROM. Наш стенд допускает только известные запросы чтения и управления ISP. Сценарии макета: идентификация, полное чтение с проверкой байтов, неверная сигнатура, короткий ответ, lock-защита, ошибка ISP enable. Аппаратная идентификация и чтение конфигурации подтверждены (см. протокол ниже); полное чтение Flash и запись ещё не испытаны. GPL-2.0-or-later.

## Целевой производственный режим (не реализован)
Открывается вкладка Перепрошивка. Профиль KONTAKTS-NANO-328PB-URBOOT: внешний 16 MHz, UART0 115200, LFUSE FF HFUSE D7 EFUSE F5 LOCK FF, 384 B Urboot. Значения из AVR-09; образ и SHA256 ещё подлежат утверждению. Резервирование и сохранение EEPROM — независимые флажки, оба выключены по умолчанию. Одна кнопка на плату; серийный режим без повторных диалогов после явного включения; обязательные сигнатура, проверка образа, Flash и fuse, PASS/FAIL, счётчик и время. При выключенном сохранении EEPROM требуется контролируемая очистка независимо от исходного EESAVE. Flash, EEPROM, Fuse & Lock, исследования, UART — отдельные вкладки. Не активировать запись до испытаний и утверждения образа.

## AVR-10.4 — протокол аппаратной идентификации (03.12.2026)

- USBasp 16C0:05DC, USB device version 1.0.4 (поле дескриптора, не идентификатор версии исходников прошивки).
- WebUSB v0.3, совместимый режим (GETCAPABILITIES и SETISPSCK пропущены; частота ISP не измерена).
- Первоначально v0.1/v0.2: ошибка USB controlTransferIn. AVRDUDE 8.3 также не смог выполнить GETCAPABILITIES, SETISPSCK, CONNECT, ENABLEPROG, DISCONNECT. После физического переподключения USBasp нативная работа восстановилась. Причина отказа не установлена.
- A: AVRDUDE 8.3, usbasp-clone, m328pb, -n -v: сигнатура 1E 95 16, PASS.
- B: 2026-12-03T03:02:10.493Z, WebUSB v0.3: open/configuration 1/claim interface 0 PASS; CONNECT 0 B, ENABLEPROG 1 B 00, TRANSMIT 4 B, DISCONNECT 0 B. Сигнатура 1E 95 16; LFUSE FF, HFUSE DA, EFUSE FD, LOCK CF; elapsedMs 117 (по таймеру страницы, без оценки физической SCK). READ PASS.
- C: AVRDUDE 8.3, usbasp-clone, m328pb, -n -v после WebUSB, без физического переподключения по процедуре испытания: сигнатура 1E 95 16, PASS.
- Вывод: прямая идентификация и чтение fuse/lock через WebUSB подтверждены на одной плате. Никаких операций записи. Полная Flash, EEPROM, стирание, запись и производственный режим не сертифицированы.

## AVR-10.5 — проверка полной Flash (03.12.2026)

- WebUSB v0.1, SCK option 8 (номинально 93.75 kHz, физическая SCK не измерена), начало 2026-12-03T03:05:44.140Z.
- Сигнатура 1E 95 16; LFUSE FF HFUSE DA EFUSE FD LOCK CF.
- 32768 B, elapsedMs 14375, SHA-256 47BDC6A76E071BF2F7B02FE493CACE72B8EC19788CAEC54D3F192B9F7B3FF367.
- Контроль AVRDUDE 8.3: avrdude -c usbasp-clone -p m328pb -n -A -U flash:r:AVR10-reference.bin:r; Reading 6.94 s; файл 32768 B; SHA-256 совпал.
- FLASH VERIFY PASS. Протокол чтения полной Flash подтверждён на v0.1 (не на v0.3); разница измеряемых интервалов не является чистым измерением скорости шины.
- Запись, EEPROM, стирание и новый профиль Urboot пока не проверены. Резервирование в производственном режиме не обязательно.
