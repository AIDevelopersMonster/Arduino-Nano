# NANO-04.7 — теория
А. А. Малачевский · KONTAKTS · ORCID 0009-0008-6009-3196 · 13.12.2026

## Арбитраж и вложенность
A=Timer2 COMPA (__vector_7, word 0x000E, byte 0x001C), B=Timer1 COMPA (__vector_11, word 0x0016, byte 0x002C), C=Timer0 COMPA (__vector_14, word 0x001C, byte 0x0038). Номера __vector_N от нуля; RESET=0. В таблице Microchip номера на единицу больше. Меньший адрес имеет больший приоритет выбора среди разрешённых ожидающих источников. При входе I=0; автоматического вытеснения нет. SEI в ISR разрешает любые немаскированные IRQ, включая низкоприоритетные и тот же источник. После SEI и RETI выполняется одна инструкция продолженного контекста до новой арбитрации. CLI блокирует IRQ. SREG кроме I аппаратно не сохраняется. RETI устанавливает I. Сохранять контекст до SEI; CLI до восстановления контекста. Не считать ISR_NOBLOCK эквивалентом этого ручного пролога: компилятор может поставить SEI раньше.

## Регистры
| Символ | Английское название / перевод | data / I/O | Биты, доступ |
|---|---|---|---|
| SREG | AVR Status Register / регистр состояния | 0x5F / 0x3F | I7 T6 H5 S4 V3 N2 Z1 C0, R/W; I mask 0x80 |
| TIFR0 | Timer/Counter0 Interrupt Flag Register / флаги | 0x35 / 0x15 | OCF0B2 OCF0A1 TOV0; бит1 0x02 W1C |
| TIFR1 | Timer/Counter1 Interrupt Flag Register / флаги | 0x36 / 0x16 | ICF1 bit5, OCF1B2 OCF1A1 TOV1 bit0; W1C |
| TIFR2 | Timer/Counter2 Interrupt Flag Register / флаги | 0x37 / 0x17 | OCF2B2 OCF2A1 TOV2; W1C |
| TIMSK0 | Timer/Counter0 Interrupt Mask Register / маски | 0x6E / — | OCIE0B2 OCIE0A1 TOIE0 bit0; R/W |
| TIMSK1 | Timer/Counter1 Interrupt Mask Register / маски | 0x6F / — | ICIE1 bit5, OCIE1B2 OCIE1A1 TOIE1 bit0; R/W |
| TIMSK2 | Timer/Counter2 Interrupt Mask Register / маски | 0x70 / — | OCIE2B2 OCIE2A1 TOIE2 bit0; R/W |
| SPL / SPH | Stack Pointer Low / High / указатель стека | 0x5D / 0x3D; 0x5E / 0x3E | R/W реализованных битов |

OCF = Output Compare Match Flag; OCIE = Output Compare Match Interrupt Enable. Неиспользуемые биты зарезервированы. Маска не препятствует установке флага. W1C: записать только единицу в нужный бит (например TIFR2 = _BV(OCF2A)), не применять read-modify-write OR к регистру флагов. При обслуживании вектора флаг автоматически очищается. Таймеры в BROWSER MODEL не моделируются как счётчики: пользователь задаёт расписания событий.

## Учебный машинный шаблон (не скомпилированный листинг)
```asm
; ENTRY: 4 cycles, hardware PC push 2 bytes
; vector JMP: 3 cycles
push r24       ; 2
in r24,0x3f    ; 1
push r24       ; 2
push r25       ; 2
; optional SEI ; 1
; N NOP        ; N
; optional CLI ; 1
pop r25        ; 2
pop r24        ; 2
out 0x3f,r24   ; 1, saved I=0
pop r24        ; 2
reti           ; 4, hardware PC pop
```
25+N тактов без вложенности, 27+N с SEI/CLI без времени дочернего ISR. Стек 5 байт на полностью сформированный кадр: PC2 + r24 + SREG + r25. Это учебный шаблон, не оптимальный ISR и не обещание машинного результата GCC. Реальный бюджет стека включает main, вызовы, локальные данные, другие ISR. Модель резервирует 5 байт до принятия; на AVR такой проверки нет. Операции PUSH/POP и аппаратного входа/выхода отражаются в счётчике стека на конце соответствующего участка.

## Точная граница модели
Один такт = 62,5 ns номинально при 16 MHz. Начало вектора = ACK, сначала ACK, затем события того же такта; это условность, не утверждение о внутренней схеме арбитража. Событие при установленном флаге объединяется. События=ACK+merged+pending+software-cleared; accepted может опережать ACK; RETI может отставать от ACK. Вложенный ISR не считается второй раз при учёте CPU: один такт принадлежит единственному исполняемому контексту. BODY включает SEI/CLI при выбранной вложенности. Журнал SEI/CLI/RETI отмечает такт исполнения последнего участка, завершение RETI записано отдельно как t+1. Нет моделирования полного ISA, регистровых значений, реального таймера, sleep, электрической синхронизации, переполнения SRAM.

## Источники
- Microchip ATmega328PB Reset and Interrupt Handling: https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-D7FDA569-DE8E-4844-93E5-3A7FD0B9DA02.html
- Interrupt Response Time: https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-8C0F4A60-74A0-45B1-9A2B-DF6EB2BCCB82.html
- Vector table: https://onlinedocs.microchip.com/oxy/GUID-0EC909F9-8FB7-46B2-BF4B-05290662B5C3-en-US-12.1.1/GUID-F3266720-5DBF-4EA7-876C-81574D15CD24.html
- AVR-LibC: https://avrdudes.github.io/avr-libc/avr-libc-user-manual/group__avr__interrupts.html
- H6 исследование (не заменяет учебную модель): https://doi.org/10.5281/zenodo.25134882
