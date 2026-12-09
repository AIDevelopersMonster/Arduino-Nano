# Timer4 — ATmega328PB

NANO-03.7 / NANO-03.7H · KONTAKTS AVR LAB SERIES

Самостоятельное изучение 16-битного Timer4: архитектура, регистры, C/ASM и аппаратные эксперименты. Совместная работа таймеров рассматривается отдельно.

Стенд: [AVR Peripheral Lab](../../../tools/AVR-Peripheral-Lab/README.md).

Первичная визуальная проверка CTC 1000 Гц на OC4B выполнена 07.12.2026. Позднее приняты выбранные опыты CTC4/12, TCNT4, синхронизации и OCM; T4/ICP4 NOT RUN.

## Материалы

- [Сводное пособие RU (14 стр.)](NANO-03.7H_Timer4_Architecture_and_Laboratory_RU.pdf).

- [Прежнее пособие RU (PDF)](NANO-03.7H_Timer4_C_ASM_RU.pdf).
- [Общая контрольная точка и разводка нового стенда](../AVR-PERIPHERAL-LAB-STATUS.md).
- [Протокол команд AVRPL/1](../../../tools/AVR-Peripheral-Lab/docs/PROTOCOL.md).

## Аппаратная проверка

CTC mode 4, расчётно N=1, OCR4A=7999, OCR4B=3999, TCCR4A=0x10, TCCR4B=0x09. OC4B — PD2 (D2 Nano), CH6 анализатора. Для старого пресета после «Применить» выполнить в терминале `M 0x2B 0x04 0x04`. Исправление опубликовано в [d22319e](https://github.com/AIDevelopersMonster/Arduino-Nano/commit/d22319ec1e458ec5e479b5d790c71d6b2b43fca5).

Исторический статус первого захвата: **CTC4 VISUAL PASS**, не полный HARDWARE PASS. Значения регистров — расчёт, не снятый журнал. Период около 1 мс, заполнение около 50% по скриншоту; исходный CSV этой проверки не опубликован. Normal, CTC12, FOC и входные режимы — самостоятельные последующие опыты. Совместные режимы и PWM/IRQ не входят в эту работу.

## Последующие результаты

[CTC API](../AVR-PERIPHERAL-LAB-STATUS.md): 996,144074 Гц, 693 периода. [R5.1](../R5.1-Counter-Flags-TEMP/RESULTS.md): readback TCNT4=0x9ABC. [R5.2](../R5.2-Compare-CTC-COM-FOC/RESULTS.md): CTC12, 996,173917 Гц, 694 периода. [R6](../R6-Synchronization/README.md): выбранная синхронизация. [R7](../R7-OCM/RESULTS.md): одиночный OC4B 9961,318017 Гц, 19 892 периода; повторный пересчёт R7.2 подтвердил частоту, duty 50,002116%; в OCM несущая около 9,961 кГц. T4/ICP4 не испытаны. Сводная глава 07 опубликована и проверена по [реестру](../BOOK-PLAN.md).
