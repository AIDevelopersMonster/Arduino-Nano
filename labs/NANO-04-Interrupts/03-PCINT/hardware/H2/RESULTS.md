# H2 — PCMSK2 pin mask: HARDWARE PASS

11.12.2026. Archive `20261211T075244Z-e6c02368.zip`, 11154 bytes, SHA256 `a4dffb65cc99c8af8369c080e25df259aa519b07d91340a6b9f91a6db631f6a5`. Independent Python inspection: outer ZIP CRC and inner SAL CRC pass; 2/2 declared artifact SHA256 and 2/2 script SHA256 match. Script Git blob IDs match published run_h2.py c1e00105c19b6361f19fc9bdd8b09ac587a35ca4 and preflight.py b4c96f7afd348f17c59533fa26cd6537c81dee93. 23 UART sequence numbers/replies match raw frames, 7 SNAP match raw replies, all 92 logged comparisons recomputed PASS. Digital CSV independently parsed.

PCMSK2=04, PCICR=04, I=1; PD3 rises at 0.2950765 s, no D9 marker, PD23=08, PCIFR=0, count=0. PD2 rises at 0.481065 s, one D9 marker 0.4810665–0.481078 s; PD23=0C, previous=0C, changed=rising=04, falling=0, count=1. D6/D2 and D11/D3 edges coincide at sample resolution. No CH1, CH3 changes. STOP_FINAL I=0, masks and PCIFR=0, count=1. Marker delay 1.5 us, width 11.5 us at 2 MS/s. Not full ISR timing. PCIFR was observed in snapshots, not continuously traced.

[Original digital CSV](digital.csv) (380 bytes; SHA256 b7865cb26fa3264993129a057f29eaac8c49f2c735b4ba3a6ae9c163cb6103c9). SAL 3132 bytes SHA256 f3202e29cb42ad10f01272f6d2e30b4b75eb4d573314647e75ea7ef46057f7cc. Full ZIP remains with operator. H3-H6 and H10 next in one batch; no MCU changes.
