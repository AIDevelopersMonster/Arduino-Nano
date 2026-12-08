# KONTAKTS AVR Peripheral Lab

ATmega328PB · Arduino Nano · Monitor v0.1.1 · CTC 1000 Hz API ACCEPTANCE 5/5 · 08.12.2026

Универсальный программный монитор таймеров, GUI и физические измерения через Saleae Logic 2. Один firmware вместо прошивки каждого опыта. Отдельные учебные пособия каждого таймера сохраняются в NANO-03, не заменяются ссылкой на Timer1.

[Архитектура и ТЗ](docs/ARCHITECTURE.md) · [Протокол AVRPL/1](docs/PROTOCOL.md) · [Задание локальному Codex](docs/CODEX-HANDOFF.md) · [Карта устройства](devices/ATmega328PB.json).

| Компонент | Статус |
|---|---|
| Firmware Normal/CTC, все 5 таймеров | Сборка и UART deployment PASS; CTC 1 кГц, 5/5 визуально |
| GUI: 5 вкладок, общая работа, сценарии, терминал | GUI/Monitor handshake PASS; первичная CTC проверка |
| Локальный сервис pyserial | COM4 / INFO / VERSION PASS |
| Logic 2 API захват/CSV/SAL/JSON | CTC 1000 Гц: 5/5 API PASS |
| Core unit tests | 7/7 PASS на firmware-редакции; 4/4 PASS на host-редакции, включая PORTD2 |
| Simulation adapter, MCP/CLI, HLA, OCM, PWM/IRQ | План, не реализованы в v0.1 |

## Проверенная версия и развитие

[Видео KONTAKTS: автоматизация пяти таймеров ATmega328PB через Logic 2 API](https://youtu.be/XSVQhPi6m-U).

[Короткая демонстрация автоматизированного стенда (YouTube Shorts)](https://youtube.com/shorts/KyKOEJJHXkQ).

[Методические указания R5.1 (PDF)](../../labs/NANO-03-Timers/R5.1-Counter-Flags-TEMP/NANO-03_R5.1_Normal_TEMP_W1C_RU.pdf) · [Структурная схема стенда](docs/AVR-Peripheral-Lab-Architecture-v1.1.svg).

![Структурная схема AVR Peripheral Lab v1.1](docs/AVR-Peripheral-Lab-Architecture-v1.1.svg)

[Дорожная карта](ROADMAP.md) · [Паспорт AVRPL-0.1.1-CTC-API](releases/0.1.1/README.md) · [Манифест версий и SHA](releases/0.1.1/manifest.json).

Для уже прошитой платы — [Resume-Verified-Lab.ps1](Resume-Verified-Lab.ps1) или закреплённый Start-Logic2-Lab.ps1 по инструкции паспорта. Не нужен новый upload. [Export-VerifiedFirmware.ps1](Export-VerifiedFirmware.ps1) — архивирование оригинальной локальной сборки. [Готовая прошивка monitor.hex, ELF и листинг](releases/0.1.1/README.md#оригинальная-сборка-не-повторная-компиляция) опубликованы. HEX/ELF совпадают по SHA256 с исходной сборкой; LST архивирован, его первоначальный SHA256 не известен.

## Сборка и первичная установка v0.1.1 (исторический путь)

[Start-Lab.ps1](Start-Lab.ps1) — скачивание проекта по точному commit SHA, тесты, локальная сборка, проверка HEX до границы Urboot. Только при параметре -Upload выполняется запись приложения через UART с запуском GUI. При нескольких CH340 укажите -Port COMn. До запуска восстановить проверенный Urboot, снять USBasp и прежние перемычки. Анализатор подключается после успешного INFO/VERSION. Без -Upload только сборка. Существующую Python-среду не изменяет.

[Протокол предварительной проверки](docs/PREFLIGHT-0.1.1.md) · [Фактическая сборка и загрузка](docs/BUILD-2026-12-07.md) · [Пять CTC проверок](../../labs/NANO-03-Timers/AVR-PERIPHERAL-LAB-STATUS.md).

## Запуск (локально, после проверки)

1. Открыть папку проекта. Не подключать старые перемычки.
2. Проверить существующий Python и пакеты: `python -c "import serial; from saleae import automation; print('imports OK')"`. Если отсутствуют, согласовать установку requirements.txt в venv, не менять установленную рабочую среду Logic 2.
3. `python -m unittest discover -s tests -v`.
4. Сборка без записи: `pwsh -NoProfile -ExecutionPolicy Bypass -File .\firmware\Build.ps1`. Прошивка через проверенный Urboot — отдельное действие после локальной приёмки. Не применять ISP, если можно использовать действующий загрузчик. Не менять fuse/lock. 
5. Включить Logic 2 Automation Server (10430); MCP не использовать параллельно с захватом.
6. `python service/server.py`, затем открыть http://127.0.0.1:8765/ . Выбрать COM, INFO; порт монитора 38400, не baud bootloader.
7. Timer0 -> 1000 Hz -> «Выполнить и измерить». Если схема и устройство проверены, сервис настроит CTC, запишет захват и JSON в runs. Не ждать физического результата без подключения оборудования.

## Постоянная разводка

| Logic | Nano | Сигнал |
|---|---|---|
| CH0 | D6 | OC0A |
| CH1 | D5 | OC0B / T1 |
| CH2 | D9 | OC1A |
| CH3 | D10 | OC1B |
| CH4 | D11 | OC2A |
| CH5 | D3 | OC2B |
| CH6 | D2 | OC3B/OC4B |
| CH7 | D7 | MARK |
| GND | GND | общий |

На обесточенной плате снять прежние перемычки, проверить уровни анализатора, подключить GND и щупы, затем USB. D0/D1 остаются CH340. Не подключать активные внешние выходы; PE0..3 разводку проверить отдельно. STOP — программная команда, не аварийная кнопка. При потере связи таймеры могут продолжить работу; RESET/отключение питания прекращает эксперимент.

## Границы

Normal/CTC (0/2 для 8 bit; 0/4/12 для 16 bit). Никаких PWM, IRQ, AS2/EXCLK, изменений flash/fuse из монитора. Оба канала OCM вместе защищены. GUI и снимки реальных регистров не являются эмуляцией и не являются точным наблюдением внутренних событий. Измерение только из физического CSV, при отсутствии доказательства NOT_VERIFIED. Настройка presets останавливает все таймеры. TSM обеспечивает общую аппаратную точку запуска, но последовательность UART-команд не транзакционна. При ошибке не повторять автоматически. 

## Контроль зависимостей

Для записи монитора и работы с регистрами требуется pyserial. Пакет logic2-automation нужен только для автоматического захвата Logic 2; его отсутствие не блокирует загрузку приложения и запуск GUI. Существующую среду анализатора не переустанавливать автоматически.

## Logic 2 — продолжение без перепрошивки

[Start-Logic2-Lab.ps1](Start-Logic2-Lab.ps1) запускает только host-часть из указанной редакции Git. Использует существующую Saleae venv; опционально добавляет недостающий pyserial в изолированный каталог проекта. [Инструкция и критерии приёмки](docs/LOGIC2-ACCEPTANCE.md). Для рабочего Monitor не использовать -Upload. Автоматический физический захват CTC 1 кГц подтверждён для пяти таймеров в редакции 5237c9c. Остальные режимы не приняты. [Итоговая приёмка](../../labs/NANO-03-Timers/AVR-PERIPHERAL-LAB-STATUS.md).
