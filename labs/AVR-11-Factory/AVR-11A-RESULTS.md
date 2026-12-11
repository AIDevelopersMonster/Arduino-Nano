# AVR-11A — WebUSB: чистый Urboot — HARDWARE ISP PASS

Дата: 2026-12-03, 04:03:04.850 UTC.
Испытанная версия: AVR-11A-Urboot-only-v0.1.
Страница испытания: [urboot-only.html](./urboot-only.html).
Коммит реализации: 821d5a0550da0ce41526c3a1d69d008adb0fa036.
Источник: предоставленные оператором JSON-журнал браузера и PowerShell/AVRDUDE 8.3.

Видео первоначальной лабораторной работы (ссылка предоставлена автором 11.12.2026): [Arduino Nano ATmega328PB — прошивка Urboot прямо из браузера! WebUSB + USBasp | AVR-11A](https://youtu.be/aUjaJHv8rcU).

Связанное видео (Urboot + InfoBlink): [AVR-11A | Urboot + InfoBlink — электронный паспорт Arduino Nano ATmega328PB и WebUSB-программатор](https://youtu.be/GYJGBoo96Qk).

## Результаты

| Проверка | Результат |
|---|---|
| WebUSB, USBasp 16C0:05DC | PASS, configuration 1, interface 0 |
| CONNECT / ENABLEPROG | 0 B / PASS |
| Сигнатура | 1E 95 16 |
| Исходные и итоговые fuse/lock | FF D7 F5 FF, без изменения |
| Chip erase | PASS: все 32768 байт FF |
| Запись Flash | 3 страницы по 128 Б: 0x7E80, 0x7F00, 0x7F80 |
| WebUSB verify | PASS: побайтовое сравнение всех 32768 байт |
| EEPROM | Все 1024 байта совпали до и после |
| Время полного цикла WebUSB | 14736 мс |
| Независимое чтение AVRDUDE | 32768 Б, 7.06 с |
| SHA-256 WebUSB / AVRDUDE / эталон | MATCH |

```text
055163C1AD03C2CD10C31CA142F1B6E3A1F8EC23253850A23EFE32EDFA955A90
```

Эталон: [bin/urboot-only.bin](./bin/urboot-only.bin).

## Оригинальный результат браузера

```json
{
  "version": "AVR-11A-Urboot-only-v0.1",
  "status": "ISP_PASS",
  "time": "2026-12-03T04:03:04.850Z",
  "signature": "1E9516",
  "eraseVerified": true,
  "pagesWritten": 3,
  "bootBytes": 384,
  "flashBytes": 32768,
  "sha256": "055163C1AD03C2CD10C31CA142F1B6E3A1F8EC23253850A23EFE32EDFA955A90",
  "fuses": "FFD7F5FF",
  "eepromUnchanged": true,
  "elapsedMs": 14736
}
```

## Независимая проверка

```powershell
avrdude -c usbasp-clone -p m328pb -n -A -U flash:r:AVR11A-readback.bin:r
Get-FileHash .\AVR11A-readback.bin -Algorithm SHA256
```

```text
Reading flash memory ...
Reading | ################################################## | 100% 7.06 s
Writing 32768 bytes to output file AVR11A-readback.bin
Avrdude done.  Thank you.
SHA256 055163C1AD03C2CD10C31CA142F1B6E3A1F8EC23253850A23EFE32EDFA955A90
```


## Отрицательное испытание AVR-11A-N01 — ошибочный выбор Arduino Nano ATmega328P

Дата: 2026-12-03. Источник: журнал Arduino IDE, предоставленный оператором.

Цель: проверить результат обычной попытки Upload при ошибочном выборе стандартного профиля Arduino Nano ATmega328P вместо профиля ATmega328PB с Urboot.

| Параметр | Наблюдение |
|---|---|
| Выбранный профиль | Arduino Nano / ATmega328P (по сообщению оператора) |
| AVRDUDE | 6.3-20190619 |
| Порт | COM4 |
| Programmer | arduino (STK500 v1) |
| Baud rate | 115200 |
| Синхронизация | 10 неудачных попыток; ответы 0xA0 и 0x78 |
| Загрузка скетча | Отклонена до штатного этапа записи |
| Ожидаемый результат отрицательного испытания | PASS |

Фрагмент исходного журнала:

```text
avrdude: Version 6.3-20190619
Using Port                    : COM4
Using Programmer              : arduino
Overriding Baud Rate          : 115200
avrdude: stk500_getsync() attempt 1 of 10: not in sync: resp=0xa0
avrdude: stk500_getsync() attempt 2 of 10: not in sync: resp=0x78
avrdude: stk500_getsync() attempt 3 of 10: not in sync: resp=0xa0
avrdude: stk500_getsync() attempt 4 of 10: not in sync: resp=0x78
avrdude: stk500_getsync() attempt 5 of 10: not in sync: resp=0xa0
avrdude: stk500_getsync() attempt 6 of 10: not in sync: resp=0x78
avrdude: stk500_getsync() attempt 7 of 10: not in sync: resp=0xa0
avrdude: stk500_getsync() attempt 8 of 10: not in sync: resp=0x78
avrdude: stk500_getsync() attempt 9 of 10: not in sync: resp=0xa0
avrdude: stk500_getsync() attempt 10 of 10: not in sync: resp=0x78

avrdude done.  Thank you.

Произошла ошибка при загрузке скетча
```

Вывод: при испытанном ошибочном профиле штатная UART-загрузка не состоялась: синхронизация не установлена, до проверки сигнатуры и штатной записи скетча процесс не дошёл. Это полезный практический барьер против данной ошибки оператора, но не универсальная защита от перепрограммирования. Причина конкретных ответов 0xA0/0x78 отдельно не установлена; активность Urboot, состояние RESET-вектора и успешность правильного UART-профиля в этом отрицательном испытании не подтверждены. Независимый ISP-дамп Flash до и после именно этого отрицательного испытания не представлен, поэтому неизменность каждого байта не утверждается. Принудительная запись через ISP или иными средствами не исключена.

Для пользователя: выбирать MiniCore и ATmega328PB с установленным Urboot, а не стандартный профиль Nano ATmega328P. Повторить отрицательный тест на AVR-11B с работающим приложением и правильным UART-профилем в качестве положительного контроля.

## Границы результата

HARDWARE ISP PASS: WebUSB chip erase, запись трёх страниц, полная проверка Flash и неизменность EEPROM/fuse на одной уже подготовленной плате. Независимое чтение AVRDUDE подтверждает SHA-256 Flash. Запись fuse, миграция старой конфигурации, непустой контрольный шаблон EEPROM, чтение UID через WebUSB и UART-загрузка не являются частью этого испытания. Чистый эталон не имеет настроенного RESET-вектора приложения; это не проверка запуска Urboot. Рабочая страница v0.1 оставлена без изменений.

Следующий этап AVR-11B: Urboot + InfoBlink, безопасная пассивная проверка PE0–PE3, подтверждение UART, LED и полное ISP-сравнение нового эталона. Оптимизацию и производственный режим выполнять после воспроизводимой базовой записи.
