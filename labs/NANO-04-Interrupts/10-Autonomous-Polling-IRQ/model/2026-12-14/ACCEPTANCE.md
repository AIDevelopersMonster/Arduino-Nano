# P8 paired acceptance — 14.12.2026
PASS_SELECTED_SCOPE. Exact operator exports independently replayed from HTML blob 15affe065a62b551d0b55b3b8011236dfebdef1c. 24/24 tests, 1920 parameter combinations.
- [IRQ](NANO-04.10-P8-irq.json): 28501 bytes, SHA256 173f0c07dda3db4d8104c6bef2c2a063af34c9f5f7cc72c99d539f1a96b205d0.
- [Hybrid](NANO-04.10-P8-hybrid.json): 30021 bytes, SHA256 cc0d2f94131f8e2e2da8b1d9c65301572b4c35e39397f2bf20fc51b48c0f340a.
Only config.mode changes. 48 slots each, identical services: E=15, A=7, C=6, M=8, pending=0, inFlight=1. WORK=9, ISR=39. Output transitions 6/15. IRQ edges at 8,15,22,29,36,43; hybrid at 3,6,...45. Both balances PASS. Conditional slots, not measured CPU time. Tooltip appearance not verified by JSON. Physical trials pending.
