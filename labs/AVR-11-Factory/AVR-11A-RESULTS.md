# AVR-11A — WebUSB: чистый Urboot — HARDWARE ISP PASS

Дата: 2026-12-03, 04:03:04.850 UTC.
Испытанная версия: AVR-11A-Urboot-only-v0.1.
Страница испытания: [urboot-only.html](./urboot-only.html).
Коммит реализации: 821d5a0550da0ce41526c3a1d69d008adb0fa036.
Источник: предоставленные оператором JSON-журнал браузера и PowerShell/AVRDUDE 8.3.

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

## Границы результата

HARDWARE ISP PASS: WebUSB chip erase, запись трёх страниц, полная проверка Flash и неизменность EEPROM/fuse на одной уже подготовленной плате. Независимое чтение AVRDUDE подтверждает SHA-256 Flash. Запись fuse, миграция старой конфигурации, непустой контрольный шаблон EEPROM, чтение UID через WebUSB и UART-загрузка не являются частью этого испытания. Чистый эталон не имеет настроенного RESET-вектора приложения; это не проверка запуска Urboot. Рабочая страница v0.1 оставлена без изменений.

Следующий этап AVR-11B: Urboot + InfoBlink, безопасная пассивная проверка PE0–PE3, подтверждение UART, LED и полное ISP-сравнение нового эталона. Оптимизацию и производственный режим выполнять после воспроизводимой базовой записи.
