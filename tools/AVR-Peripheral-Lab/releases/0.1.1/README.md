# AVRPL-0.1.1-CTC-API — проверенная опорная версия

08.12.2026 · Monitor 0.1.1 · AVRPL/1 · узкая приёмка CTC 1000 Гц, 5/5.

Это паспорт воспроизводимой версии, а не заявление о полной приёмке всех функций или отдельный объект GitHub Release. [Машиночитаемый манифест](manifest.json) содержит точные Git blob SHA и контрольные суммы первоначальной сборки.

## Исходники и испытания

[Видео KONTAKTS: автоматизация пяти таймеров ATmega328PB через Logic 2 API](https://youtu.be/XSVQhPi6m-U).

| Компонент | Неизменяемая редакция |
|---|---|
| Firmware, инструменты сборки, исходная карта устройства | [eb7766f](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/eb7766fdffe7907b7e4d2d0e317512fb3fb14d25/tools/AVR-Peripheral-Lab) |
| GUI, Python service, исправленные пресеты и Logic 2 API | [5237c9c](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/5237c9c01949dff75c4fa81263f01f03e0678f45/tools/AVR-Peripheral-Lab) |
| Результаты количественной аппаратной проверки | [81c31f8](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/81c31f82594b641be1f96e5d06e46adaddcc83a7/labs/NANO-03-Timers/AVR-PERIPHERAL-LAB-STATUS.md) |

Текущие файлы рабочей host-части совпадают с проверенной редакцией по Git blob SHA; firmware/monitor.c совпадает с редакцией сборки. Карта устройства в host содержит последующее уточнение описания PORTD2, поэтому для точного восстановления firmware build следует использовать исходную редакцию. Версии не смешивать при проверке контрольных сумм.

## Повторный запуск существующего стенда (без прошивки)

На уже подготовленной Nano оставить Urboot и Monitor. Logic 2 открыт и не ведёт ручной записи; Automation Server 10430 включён. Закрыть прежний Lab Service. Схема CH0..7 — в [контрольной точке](../../../../labs/NANO-03-Timers/AVR-PERIPHERAL-LAB-STATUS.md). В PowerShell:

```powershell
$rev = "5237c9c01949dff75c4fa81263f01f03e0678f45"
$script = "$env:TEMP\Start-Logic2-Lab.ps1"
Invoke-WebRequest -Uri "https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/$rev/tools/AVR-Peripheral-Lab/Start-Logic2-Lab.ps1" -OutFile $script
pwsh -NoProfile -ExecutionPolicy Bypass -File $script -Revision $rev -Port COM4
```

Если рабочая среда Saleae есть, но отсутствует pyserial, разрешить -InstallMissingPyserial для установки только в .deps новой лаборатории. Если COM изменился, указать действующий порт. Ожидаемые результаты: LOGIC2_API_PREFLIGHT_PASS, INFO/VERSION 0.1.1 и GUI http://127.0.0.1:8765/. Для удобства подготовлен [Resume-Verified-Lab.ps1](../../Resume-Verified-Lab.ps1), закреплённый за той же редакцией; сам новый wrapper требует локального запуска.

## Оригинальная сборка (не повторная компиляция)

Операторская папка: Desktop/NANO/AVR-Peripheral-Lab/versions/eb7766fdffe7/firmware. Исходные monitor.c, monitor.elf и monitor.hex идентифицируются по SHA256 из манифеста. Образ 4932 байта, последняя запись 0x1343, boot start 0x7E80; AVRDUDE записал и проверил 5120 байт после подготовки. monitor.lst и image-check.json — вспомогательные артефакты; исходный SHA256 листинга при сборке не был зафиксирован.

**Статус: GITHUB_VERIFIED_HEX_ELF_LISTING_ARCHIVED.** Оператор опубликовал три файла; содержимое прочитано обратно из GitHub и проверено 08.12.2026. SHA256 HEX/ELF совпадают с протоколом первоначальной сборки. Для LST SHA256 зафиксирован впервые при этой проверке.

| Артефакт | Размер, байт | SHA256 |
|---|---:|---|
| [monitor.hex](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/261a89f78ff262ef2d89c662cee9e58584fd3d4f/tools/AVR-Peripheral-Lab/releases/0.1.1/monitor.hex) | 13894 | `26df45439e47acb57401c1fbbf959e034cca4a15839a20bfd695593525385d2d` |
| [monitor.elf](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/261a89f78ff262ef2d89c662cee9e58584fd3d4f/tools/AVR-Peripheral-Lab/releases/0.1.1/monitor.elf) | 71788 | `ddc59dd61e4974c71973834840987c5bc7e009abd899dfd871d5aab0216b01f7` |
| [monitor.lst](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/261a89f78ff262ef2d89c662cee9e58584fd3d4f/tools/AVR-Peripheral-Lab/releases/0.1.1/monitor.lst) | 127450 | `23697e7df356574caf556bc7a6424dd5e5fad10c58a80d2c49fcd252d6f5122c` |

[Точный коммит загрузки](https://github.com/AIDevelopersMonster/Arduino-Nano/tree/261a89f78ff262ef2d89c662cee9e58584fd3d4f/tools/AVR-Peripheral-Lab/releases/0.1.1). Intel HEX: 310 записей с корректными контрольными суммами, EOF присутствует, 4932 уникальных байта данных в диапазоне 0x0000–0x1343; граница приложения 0x7E80 не пересечена. ELF: ELF32, little-endian, e_machine=83 (AVR). Это готовый образ **приложения**, не полный образ Flash с Urboot и не резервная копия fuse/lock. Для уже работающего стенда запись не нужна.

[Export-VerifiedFirmware.ps1](../../Export-VerifiedFirmware.ps1) оставлен для локального архивирования оригинальных файлов без перекомпиляции и без записи в MCU. Для LST исходная контрольная сумма неизвестна, поэтому идентичность исходному листингу отдельно не доказана. Новая сборка не выполнялась.

Для воспроизведения сборки на другой машине использовать [Start-Lab.ps1 из eb7766f](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/eb7766fdffe7907b7e4d2d0e317512fb3fb14d25/tools/AVR-Peripheral-Lab/Start-Lab.ps1) с -Revision eb7766fdffe7907b7e4d2d0e317512fb3fb14d25 **без -Upload**. ELF может зависеть от путей сборки и debug metadata. Публикация новых бинарных артефактов и запись контроллера — отдельные действия.

## Что именно подтверждено

- MCU: целевая сборка, Urboot UART upload/verify, INFO/VERSION 0.1.1.
- Host: Python Saleae environment, logic2-automation 1.0.11, pyserial 3.5, 4/4 тестов core.
- CTC 1 кГц: пять отдельных физических захватов, 3468 периодов, частота в пределах ±1%, заполнение в пределах ±2 процентных пунктов от 50%, подтверждённые выбранные регистры, 10/10 хешей SAL/CSV.
- PORTD2 для Timer3/4 настроен автоматически; общий CH6 не означает совместную работу.

Не подтверждены все возможные режимы, одновременная работа, OCM, собственный Lab MCP, PWM/IRQ и независимая калибровка. Дальнейший план — [ROADMAP.md](../../ROADMAP.md).
