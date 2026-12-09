# NANO-03.4 — Timer1 / 16-bit Timer/Counter1

[Сводное пособие RU (15 стр.)](pdf/NANO-03.4H_Timer1_Architecture_and_Laboratory_RU.pdf) · [Реестр книги](../BOOK-PLAN.md). Аппаратные результаты относятся к выбранным опытам R5.1–R5.5; прежняя 13-фазная прошивка остаётся NOT RUN.

KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196 · ATmega328PB  
**Статус: MODEL CORE PASS (13 assertions); 9/9 учебных опытов выполнены по автору, 7/9 подтверждены доступными кадрами; предыдущая аппаратная сессия PARTIAL; единая прошивка v1.0 CANDIDATE (сборка и аппаратная проверка предстоят).**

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

Обе версии объединяют теорию Timer1, справочник регистров с английскими названиями и адресами, а также практикум на имитаторе. Результаты новой единой аппаратной проверки ещё не получены.

## Иллюстрированный практикум и презентация

- [Протокол опытов A–I с эталонными сигналами (RU)](SIMULATOR-RESULTS.md) · [English summary](SIMULATOR-RESULTS-EN.md).
- [Галерея SVG: 9 опытов, архитектура и TEMP](img/README.md).
- [Задание NotebookLM для презентации на основе PDF](NOTEBOOKLM-PRESENTATION-RU.md).

## Аппаратная часть NANO-03.4H

- [Единая методика: одна прошивка, один захват, 13 фаз A–I](hardware/README.md).
- [Исходник C v1.0 CANDIDATE](hardware/NANO-03.4H_Timer1_v1.0.c).
- [Архив предыдущего незавершённого занятия](hardware/PREVIOUS-SESSION.md): Normal Mode и пять предделителей подтверждены, попытка CTC не подтверждена, Input Capture и внешний счёт отложены.

Новая прошивка сообщает фактические TCNT1/ICR1 и флаги по UART в том же захвате Logic 2; не останавливает последовательность при FAIL отдельного опыта. Статус новой версии: NOT RUN. PWM/IRQ отдельно. Не объявлять HARDWARE PASS по модели или исходнику.
