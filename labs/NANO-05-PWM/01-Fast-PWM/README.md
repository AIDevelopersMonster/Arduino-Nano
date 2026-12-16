# NANO-05.1 — Как аппаратный PWM формирует один период

А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196 · 16.12.2026  
**BROWSER MODEL v0.1.0 — 5159/5159 CORE PASS; P1–P10 MODEL PASS (5120 проверенных экспортированных точек). HARDWARE SOURCE CANDIDATE 0.2.0-PWM, BUILD/HARDWARE NOT RUN.**

[Имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-05-PWM/01-Fast-PWM/index.html) · [Теория](01-THEORY.md) · **[Пошаговое повторение P1–P10](02-PRACTICE.md)** · [Модельные тесты](MODEL-TESTS.md) · [Аппаратный план](03-HARDWARE-PLAN.md) · **[Установка и повторение HARDWARE WEB/CLI](04-HARDWARE-GUIDE.md)** · [Программа NANO-05](../README.md).

Режим фиксирован: Timer0 Fast PWM WGM=3, TOP=255, синхронное тактирование 16 MHz, OC0A (D6). Исследуем отдельно частоту счётного периода, длительность HIGH, заполнение, полярность и роль DDR. Динамические буферы, остальные режимы и таймеры изучим в 05.2–05.4. Модель — установившийся дискретный режим, не эмулятор ядра или точная потактовая симуляция флагов.

Аппаратный стенд NANO-03 уже существует, но его Monitor блокирует PWM. Опубликован отдельный [кандидат AVR-PWM-Lab](../../../tools/AVR-PWM-Lab/README.md) с закреплённым установщиком, общей реализацией WEB/CLI и пакетным ZIP. Сборка на Windows и физическая приёмка ещё впереди.

## Начните здесь

1. [Запустить имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-05-PWM/01-Fast-PWM/index.html) без оборудования.
2. Выполнить [десять пошаговых опытов](02-PRACTICE.md) и при необходимости проверить собственные экспортированные JSON-данные скриптом `verify_exports.py`.
3. При наличии оборудования перейти к [аппаратной инструкции](04-HARDWARE-GUIDE.md): один установщик, отдельная Python-среда, FLASH только после явного Upload, WEB, CLI и ZIP.
