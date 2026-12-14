# Практикум P1–P15
Открыть index.html. Самопроверка — 24/24. Выбрать пресет, нажать Рассчитать; переход по журналу через ползунок или строки. SMCR, PC, I, SE, mailbox и два аппаратных флага наблюдаются отдельно. Время условное.

| Опыт | Действие | Ожидаемый результат |
|---|---|---|
| P1 | SE=0 | NO_SLEEP, 0 входов |
| P2 | Idle, Timer1 | RESUMED, ACK=1 |
| P3 | unsafe, delay=3 | MISSED_WAKE_WAIT, mailbox=1, ACK=1, pending=0 |
| P4 | safe, delay=3 | RESUMED, wake после SLEEP |
| P5 | unsafe, WDT=16 | MISSED_WAKE_RESCUED |
| P6 | Power-down, Timer1, WDT=16 | RESCUE_WAKE, основной источник не досчитал |
| P7 | Power-save, Timer2 async | RESUMED |
| P8 | ADC Noise Reduction, ADC | wake после 4 активных слотов от входа |
| P9 | Power-down, WDT | RESUMED, основной IRQ=1 |
| P10 | маска снята | pending=1, ACK=0; wake WDT |
| P11 | mailbox уже 1 | SKIPPED_READY |
| P12 | SEI; NOP; SLEEP | MISSED_WAKE_RESCUED |
| P13 | Power-down, PCINT | RESUMED |
| P14 | Standby, Timer1 | RESCUE_WAKE |
| P15 | Extended Standby, async Timer2 | RESUMED |

Ручная приёмка: P3, экспорт unsafe JSON; не меняя пресет и расписание, выбрать safe, Рассчитать, экспорт safe JSON. Первый результат: CPU в сне на горизонте, ready=1, ACK=1, pending=0. Второй: вход слот4, wake слот5, consumed=1, SE=0. Проверить подсказку SMCR. Остальные сценарии автоматизированы. JSON не подтверждает качество отображения подсказок.
