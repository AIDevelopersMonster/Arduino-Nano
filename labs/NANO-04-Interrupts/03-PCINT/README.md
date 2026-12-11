# NANO-04.3 — PCINT: прерывания по изменению состояния выводов

**MODEL FUNCTIONAL PASS — M1–M10 (11 экспортов). HARDWARE NOT RUN.** 11.12.2026.

- [Открыть функциональный имитатор MODEL v0.1 / UI v0.3](https://aidevelopersmonster.github.io/Arduino-Nano/labs/NANO-04-Interrupts/03-PCINT/index.html?v=03)
- [Скачать HTML имитатора напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/index.html)
- [Протокол ручной проверки, ограничения и SHA-256 журналов](RESULTS.md)
- [Видео: функциональный практикум PCINT M1–M10](https://youtu.be/Mop8dy2Ndls)
- [Методический стандарт следующих пособий](../../../docs/LAB-METHODICAL-STANDARD-RU.md)
- [Предыдущий раздел INT0/INT1](../02-INT0-INT1/README.md)
- [Программа NANO-04](../README.md)

## Программа

M1 — оба фронта; M2 — индивидуальные маски; M3 — общий ISR; M4 — изменение двух входов; M5 — глобальный запрет; M6 — потеря истории; M7 — W1C; M8 — PCINT3; M9 — приоритеты; M10 — альтернативные гипотезы PCIE=0.

Ручной практикум: 123 операции, 1116/1116 сравнений полей, 15 обслуживаний ISR в 11 принятых экспортах. Результаты относятся к функциональной модели, не к измерениям реального MCU.

[NANO-04.3H — аппаратная программа](hardware/README.md): H0 BUILD PASS, отдельный Monitor PCINT2; следующий шаг H0.1 — загрузка и UART-проверка соединений, физические измерения ещё не выполнены. Методическое пособие v1.0 RU подготовлено; [скачать PDF напрямую](https://raw.githubusercontent.com/AIDevelopersMonster/Arduino-Nano/main/labs/NANO-04-Interrupts/03-PCINT/NANO-04.3_PCINT_Architecture_and_Laboratory_RU.pdf). Не изменять принятый стенд INT0/INT1 без отдельного согласования.
