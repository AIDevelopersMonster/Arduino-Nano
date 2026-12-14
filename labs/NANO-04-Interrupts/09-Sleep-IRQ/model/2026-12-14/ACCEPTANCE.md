# P3 — приёмка 14.12.2026
PASS_SELECTED_SCOPE. Два операторских JSON воспроизведены побайтно моделью commit 625acfb484ea73d1a1055260821cf24c00fa2e77, blob 53405ffed99d34f39c4c8c2e3682cbdae6fce879. Повторно 24/24 теста PASS, 1860 комбинаций.

- [unsafe](NANO-04.9-P3-unsafe.json): 37236 bytes; SHA256 7d790bd01461d5cce9e78e1b58a0f0fc15f1a8944982cee293784449516636ed; 44 записи журнала, 40 слотов.
- [safe](NANO-04.9-P3-safe.json): 9998 bytes; SHA256 2903eb966a41c224fe43ce03e8f8936da4dee24a40b3d6558c9bf9ed379e3b85; 13 записей, 8 слотов.

Единственное изменение config — protocol. Оба: generated=1, ack=1, pending=0, balanceOK=true. Unsafe: IRQ слот2, SLEEP слот5, readyAtSleep=1, wait=34, consumed=0, done=false. Safe: pending слот2, SEI слот3, SLEEP слот4, wake и IRQ слот5, consumed=1, done=true, SE=0. Границы условные; не физические измерения. UI подсказки не проверены по JSON. Аппаратная реализация предстоит.
