# NANO-03.3 — Timer/Counter0

[Сводное пособие RU (13 стр.)](pdf/NANO-03.3_Timer0_Architecture_and_Laboratory_RU.pdf) · [Реестр книги](../BOOK-PLAN.md). Исторические пособия сохранены.

**Статус:** учебная HTML-модель опубликована; **HARDWARE PASS** для 15 фаз v1.0 ([результаты](hardware/RESULTS.md)).

[Интерактивная демонстрация (index.html)](index.html) · [Общий цикл](../README.md)

[Видео NANO-03.3H — Timer0 ATmega328PB: от аппаратной архитектуры к C и ассемблеру AVR](https://youtu.be/aW0lj1X_FeA)

Скачайте index.html через GitHub (Download raw file) и откройте локально в браузере. Внешние библиотеки не нужны. GitHub blob показывает исходный текст, а не работающую страницу.

## Цели
Различать счётчик, компараторы, аппаратную коммутацию, GPIO и источник тактирования. OC0A=PD6/D6, OC0B=PD5/D5, T0=PD4/D4. Изучить Normal, CTC, CS, WGM, COM, DDR, PORT, TIFR0, PRR0.

## Учебные опыты
1. Normal: счёт 0–255, переполнение TOV0.
2. CTC: N=64, OCR0A=249, 500 Гц при toggle.
3. OCR0A=124: 1 кГц.
4. N=8, OCR0A=124: 8 кГц.
5. Два компаратора, один счётчик: OCR0A=249, OCR0B=124. Одинаковая частота toggle, разная фаза.
6. COM=00: GPIO вместо OC; счёт продолжается.
7. CS=0: счёт остановлен. Сравнить с PRTIM0.
8. Внешний T0: ручные импульсы в модели.

Модель функциональная, не cycle-accurate; PWM и IRQ изучаются отдельно. Не считать модель аппаратным подтверждением. Браузерная проверка ещё не выполнена.

## Аппаратная часть
До 55 минут. Одна прошивка, один захват. Сначала сборка и ISP, затем подключение анализатора. Timer4 — опорный сигнал. CH1 переносится с D9 на D5. Внешний T0 требует отдельной безопасной схемы, не подключать два активных выхода. [Методика аппаратной проверки и схемы подключения](hardware/README.md) · [Исходник C v1.0 (кандидат)](hardware/NANO-03.3H_Timer0_v1.0.c). Сборка и все 15 фаз проверены: [протокол измерений](hardware/RESULTS.md).

## Методические указания
- [Часть I. Аппаратная архитектура, имитатор и ограничения](01-THEORY.md)
- [Часть II. Пошаговый практикум A–H](02-PRACTICE.md)

Общая продолжительность до 60 минут. Результаты тестов заполняются учащимся.

## English — laboratory guide

[Part I: Hardware architecture and simulator fidelity](01-THEORY-EN.md) · [Part II: Step-by-step exercises A–H](02-PRACTICE-EN.md)

Download and open [index.html](index.html) locally. The simulator interface remains in Russian; the English guide includes the relevant original control labels. Total planned duration: up to 60 minutes. Hardware validation of the 15 tested v1.0 phases is complete; see [results](hardware/RESULTS.md).

## PDF laboratory guides / PDF guides (RU / EN)

- [Russian guide (PDF)](pdf/NANO-03.3_Timer0_Laboratory_Guide_RU.pdf)
- [English guide (PDF)](pdf/NANO-03.3_Timer0_Laboratory_Guide_EN.pdf)

Both guides describe simulator Git blob SHA `2008930dd8567433573b139e421381b38f5d8808`. Hardware validation of the tested configurations is documented in [RESULTS.md](hardware/RESULTS.md). The PDFs retain their original publication status and limitations.
