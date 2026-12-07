# Вспомогательные средства

AVRDUDE, AVRDUDESS, Zadig и компиляторы устанавливаются из официальных источников по инструкциям в docs. В этот репозиторий не нужно копировать установщики и целые toolchain.

Специализированный [AVR_ISP_Urboot.py v0.1 и инструкция](https://github.com/AIDevelopersMonster/kontakts-arduino-uno/tree/main/docs/software/avr-course/AVR-06) предназначены для конкретной конфигурации ATmega328PB/Urboot. Использовать после чтения ограничений; не применять для Optiboot. Для базового резервирования достаточно процедуры из [AVRDUDE.md](../docs/AVRDUDE.md).

## Проверка машинного кода — AVR-08

[Compare-Text.ps1](../labs/AVR-08-MPLAB/Compare-Text.ps1) извлекает секции `.text` двух готовых ELF и проверяет размер, SHA-256 и непосредственное совпадение байтов. [Инструкция и пример Blink](../labs/AVR-08-MPLAB/README.md). Ручная проверка SHA-256 подтверждена; отдельный запуск нового скрипта под Windows не подтверждён. Скрипт не программирует MCU.

## Универсальная лаборатория периферии AVR

[AVR Peripheral Lab](AVR-Peripheral-Lab/README.md) — v0.1 CANDIDATE: firmware monitor, локальный GUI и Logic 2 Automation, без повторных прошивок для каждого опыта. Сборка и физическая приёмка предстоят.
