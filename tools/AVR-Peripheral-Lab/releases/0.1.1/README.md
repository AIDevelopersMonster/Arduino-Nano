# AVRPL-0.1.1-CTC-API — проверенная опорная версия

08.12.2026 · Monitor 0.1.1 · AVRPL/1 · узкая приёмка CTC 1000 Гц, 5/5.

Это паспорт воспроизводимой версии, а не заявление о полной приёмке всех функций или отдельный объект GitHub Release. [Машиночитаемый манифест](manifest.json) содержит точные Git blob SHA и контрольные суммы первоначальной сборки.

## Исходники и испытания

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

**Статус:** точные бинарные файлы ещё не представлены в GitHub; их отсутствие не скрывается. Не публиковать случайно повторно собранный HEX под SHA оригинала. [Export-VerifiedFirmware.ps1](../../Export-VerifiedFirmware.ps1) проверяет три исходных SHA256, затем сохраняет копии исходников, HEX, ELF, LST и контрольный манифест в новый локальный архив. Не запускает компилятор, не пишет MCU и не публикует данные автоматически. После локального экспорта оригиналы можно добавить в эту папку releases/0.1.1/firmware (для игнорируемых git-расширений использовать адресный git add -f, не добавлять чужие изменения). До фактической загрузки статус LOCAL_ONLY.

Для воспроизведения сборки на другой машине использовать [Start-Lab.ps1 из eb7766f](https://github.com/AIDevelopersMonster/Arduino-Nano/blob/eb7766fdffe7907b7e4d2d0e317512fb3fb14d25/tools/AVR-Peripheral-Lab/Start-Lab.ps1) с -Revision eb7766fdffe7907b7e4d2d0e317512fb3fb14d25 **без -Upload**. ELF может зависеть от путей сборки и debug metadata. Публикация новых бинарных артефактов и запись контроллера — отдельные действия.

## Что именно подтверждено

- MCU: целевая сборка, Urboot UART upload/verify, INFO/VERSION 0.1.1.
- Host: Python Saleae environment, logic2-automation 1.0.11, pyserial 3.5, 4/4 тестов core.
- CTC 1 кГц: пять отдельных физических захватов, 3468 периодов, частота в пределах ±1%, заполнение в пределах ±2 процентных пунктов от 50%, подтверждённые выбранные регистры, 10/10 хешей SAL/CSV.
- PORTD2 для Timer3/4 настроен автоматически; общий CH6 не означает совместную работу.

Не подтверждены все возможные режимы, одновременная работа, OCM, собственный Lab MCP, PWM/IRQ и независимая калибровка. Дальнейший план — [ROADMAP.md](../../ROADMAP.md).
