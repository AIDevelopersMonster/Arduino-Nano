# Timer3 — ATmega328PB

NANO-03.6 / NANO-03.6H · KONTAKTS AVR LAB SERIES

Самостоятельное изучение 16-битного Timer3: архитектура, регистры, C/ASM и аппаратные эксперименты. Совместная работа таймеров рассматривается отдельно.

Стенд: [AVR Peripheral Lab](../../../tools/AVR-Peripheral-Lab/README.md).

Первичная визуальная проверка CTC 1000 Гц на OC3B выполнена 07.12.2026. Позднее приняты выбранные опыты CTC4/12, TCNT3, синхронизации и OCM; T3/ICP3 NOT RUN.

## Материалы

- [Сводное пособие RU, 14 стр. — архитектура и практикум](NANO-03.6H_Timer3_Architecture_and_Laboratory_RU.pdf)

- [Пособие RU, 20 страниц (PDF)](NANO-03.6H_Timer3_C_ASM_RU.pdf)
- [Общая контрольная точка и разводка нового стенда](../AVR-PERIPHERAL-LAB-STATUS.md).
- [Протокол команд AVRPL/1](../../../tools/AVR-Peripheral-Lab/docs/PROTOCOL.md).

## Аппаратная проверка

CTC mode 4, расчётно N=1, OCR3A=7999, OCR3B=3999, TCCR3A=0x10, TCCR3B=0x09. OC3B — PD2 (D2 Nano), CH6 анализатора. Для старого пресета после «Применить» выполнить в терминале `M 0x2B 0x04 0x04`. Исправление опубликовано в [d22319e](https://github.com/AIDevelopersMonster/Arduino-Nano/commit/d22319ec1e458ec5e479b5d790c71d6b2b43fca5).

Исторический статус первого захвата: **CTC4 VISUAL PASS**, не полный HARDWARE PASS. Значения регистров — расчёт, не снятый журнал. Период около 1 мс, заполнение около 50% по скриншоту; исходный CSV этой проверки не опубликован. Normal, CTC12, FOC и входные режимы — самостоятельные последующие опыты. Совместные режимы и PWM/IRQ не входят в эту работу.

## Последующие результаты

[CTC API](../AVR-PERIPHERAL-LAB-STATUS.md): 996,141927 Гц, 693 периода. [R5.1](../R5.1-Counter-Flags-TEMP/RESULTS.md): readback TCNT3; [R5.2](../R5.2-Compare-CTC-COM-FOC/RESULTS.md): CTC12, 996,173917 Гц, 694 периода. [R6](../R6-Synchronization/README.md): синхронизация; [R7](../R7-OCM/RESULTS.md): одиночный OC3B 99,613219 Гц и OCM AND/OR. T3/ICP3 не испытаны. Сводная глава опубликована, Git blob подтверждён; см. [реестр](../BOOK-PLAN.md).
