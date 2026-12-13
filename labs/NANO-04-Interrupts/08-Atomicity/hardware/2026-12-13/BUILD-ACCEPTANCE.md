# NANO-04.8H — BUILD_REVIEW_PASS
13.12.2026 · Принят образ для аппаратных опытов; физические результаты пока не получены.
Операторский архив BUILD-20261213-200356476.zip, 99079 bytes, SHA-256 51deff2ceb753b82d7fd9854c12eacfa0cf0a1f4e7c9f4cbc825b2eb5604e5a8. CRC PASS. Оригинальный комплект NANO-04.8H-v0.1.0.zip SHA-256 c6d865189b692dc8a6186da37da48f79d2de2f6f69290431bfd59162c610cfb1. Восемь исходников и манифест совпадают побайтно. Source ID (SHA-256 SOURCE-MANIFEST.json): ebfe8da15a3144b15c4379cae16acae83a12e86e64d2ee763143d6dfa8e6f8be. Локальный ZIP является принятой редакцией, не предварительная публикация C/ASM на GitHub.
AVR-GCC 15.1.0, text=2976 data=134 bss=13. Повторно выполнены 99/99 host synthetic tests и 8/8 parser tests. Исходные SHA-256 8/8, машинные артефакты 7/7 совпадают с оригинальными квитанциями. ELF/HEX равны побайтно. Flash 3110 bytes 0x0000–0x0C25, предел 0x7E80. Принятый HEX SHA256 E9E8D96F8AD6AFE8627BA2A253584D6B3B67C94129E7EB4EA53D58DD17C9262D.
## Связанный машинный код
| Функция | Начало | Размер, байт | Инструкции |
|---|---:|---:|---:|
| __vector_7 | 0x0288 | 142 | 53 |
| __vector_11 | 0x0316 | 142 | 53 |
| race_read | 0x03A4 | 104 | 40 |
| race_rmw | 0x040C | 108 | 42 |
| race_exchange | 0x0478 | 106 | 41 |
| restore_probe | 0x04E2 | 82 | 33 |
ISR: четыре PUSH (r1, сохранённый SREG, r24, r25), четыре обратных POP; дополнительный кадр 6 байт включая двухбайтовый PC. Ветки после RETI включены в проверку, возврат к общей записи/эпилогу. Нет SEI, внешних вызовов. Собственный TIMSK/TCCR отключается до маркера D10. r18/r19/r20 не изменяются ISR. lab_x data 0x018E/0x018F, lab_copy 0x018C/0x018D, lab_irq 0x018B. race_read: LDS LOW 0x03B0; start Timer2 0x03B6; wait IRQ or OCF; stop Timer2 0x03D6; LDS HIGH 0x03DA; close marker 0x03F6; restore SREG 0x03F8. Timeout path also stops timer and restores SREG. race_rmw INC/STS 0x0442/0x0444; race_exchange clear 0x04AE. restore_probe OUT SREG at 0x0512 or SEI at 0x0518, reads actual SREG. H6 Timer1 OCR1A=1023, toggle COM1A0, CTC /1, Timer3 window nominal 4608; inspect actual four D9 transitions and one D10 pulse, not inferred from pending flag. SRAM low-byte-only RMW/clear applies to fixed input range. Static review is not physical validation or exhaustive proof.
## Next step
From extracted directory use Start-Atomicity.ps1 -Action UploadBatch -Port COM4 -ExpectedHexSHA256 E9E8D96F8AD6AFE8627BA2A253584D6B3B67C94129E7EB4EA53D58DD17C9262D. No rebuild; hash check, application flash only, verify, 12 captures, preserve ZIP on first failure. Logic 2 API 10430, CH2=D9 CH3=D10, 2 MS/s. WEB separately via -Action Web after flash. H6-R2 separate. No claim of performed hardware trials.
