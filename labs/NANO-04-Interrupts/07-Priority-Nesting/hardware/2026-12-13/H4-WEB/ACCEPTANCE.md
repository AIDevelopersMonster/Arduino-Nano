# NANO-04.7H — H4_LOW_NESTED (WEB)
13.12.2026 · PASS_SELECTED_SCOPE. Реальный захват Logic 2, не модель. Ревизия 3ac7ba1d7a0a10c659f890af133acb57661e1079. HEX SHA-256: 26ea01a68fc0717f73482294cad443c1a1a6405af59b8baa104c805d2e3b7dd6.

Источник: операторский ZIP 20261213T123757Z-da79a3a0.zip, 81699 bytes, SHA-256 23b0f9332eb925c554d0e020fbe9ccf7b4424d77c5fbd763c29eeb9ea85be3db. ZIP и внутренний SAL CRC PASS, 7/7 build digests + 2/2 capture digests PASS. Summary case matches report. 16/16 MCU checks PASS; no errors. UART bytes decoded and matched logged replies. Capture SAL SHA-256 25c7aceac8f1be4d18330945f42c832a997d4ad4e60519a8e7a0e6562ef51d0d; original SAL and ZIP retained by operator. [Exact CSV](digital.csv), SHA-256 22294524ff2ff5cf171291b199fa8652fb0ff208b0c978e0790e4d8e676da6dc, git blob 903e018d39405f6f7f608f8c8a9371a96357de0c.

| Edge | CSV seconds | Relative to A+ (us) |
|---|---:|---:|
| A+ | 0.266290000 | 0 |
| B+ | 0.266547000 | 257 |
| B- | 0.266619500 | 329.5 |
| A- | 0.266888500 | 598.5 |

CH2=D9 A; CH3=D10 B; 2 MS/s. Capture starts/ends with both markers low, ends 3.092480 s. B marker width 72.5 us, A marker width 598.5 us including nested B. These are GPIO marker intervals, not full ISR durations or calibrated absolute timing.

UART PROBE reply:
```text
5 OK 3 0 0 0 0 0 4 2 0 7 0 0 0 1 1 1 1 2178 0 0 2 1 2 2167 0 0 2 2 2 2167 0 0 1 2 1 2178 0 0
```
Journal A ENTER SP=0x0882 depth=1; B ENTER SP=0x0877 depth=2; B LEAVE SP=0x0877 depth=2; A LEAVE SP=0x0882 depth=1. Difference 11 bytes, matches accepted linked listing for inner ISR frame. Timer3 window 65543 ticks. Final mask/flag/I/marker=0, fault=0, STOP acknowledged. Only H4 WEB accepted; automatic seven-case CLI suite still pending.
