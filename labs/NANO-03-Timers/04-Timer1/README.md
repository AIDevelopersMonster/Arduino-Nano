# NANO-03.4 — Timer1 / 16-bit Timer/Counter1

KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196 · ATmega328PB  
**Статус: MODEL CORE PASS (13 assertions); 9/9 учебных опытов выполнены по автору, 7/9 подтверждены доступными кадрами; аппаратная проверка впереди.**

## Начать работу
- [Запустить HTML-имитатор](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-03-Timers/04-Timer1/index.html) (после развёртывания GitHub Pages) или скачать [index.html](index.html) и открыть локально.
- [Часть I — назначение, архитектура, управление и ограничения](01-THEORY.md) · [Part I EN](01-THEORY-EN.md).
- [Часть II — практикум A–I](02-PRACTICE.md) · [Part II EN](02-PRACTICE-EN.md).
- [Общий цикл](../README.md) · [Timer0](../03-Timer0/README.md).

Основной вопрос: зачем нужен таймер и как им управлять. Девять задач: время, сигнал, два сравнения, переполнение, Input Capture периода и ширины, внешний счёт, ICR1 как TOP, захват через переполнение. Новый стандарт регистров: полные English names, адреса data/I/O, L/H, поля и маски. Справочник доступен внутри HTML.

## PDF — методические пособия / Laboratory guides

- [Русская версия (PDF)](pdf/NANO-03.4_Timer1_Laboratory_Guide_RU.pdf)
- [English version (PDF)](pdf/NANO-03.4_Timer1_Laboratory_Guide_EN.pdf)
- [Оглавление PDF / PDF index](pdf/README.md)

Обе версии объединяют теорию Timer1, справочник регистров с английскими названиями и адресами, а также практикум на имитаторе. Аппаратные измерения ещё предстоят.

## Иллюстрированный практикум и презентация

- [Протокол опытов A–I с эталонными сигналами (RU)](SIMULATOR-RESULTS.md) · [English summary](SIMULATOR-RESULTS-EN.md).
- [Галерея SVG: 9 опытов, архитектура и TEMP](img/README.md).
- [Задание NotebookLM для презентации на основе PDF](NOTEBOOKLM-PRESENTATION-RU.md).

## Далее
Аппаратная часть NANO-03.4H — одна прошивка, один захват, отдельный источник измеряемых импульсов, метки фаз; проверка захваченных значений ICR1, а не только OC. Подключение будет согласовано отдельно (D8 теперь ICP1, D5 теперь T1; снять предыдущие перемычки перед ISP). C/ASM и результаты после сборки и фактического измерения. Не объявлять HARDWARE PASS по модели.
