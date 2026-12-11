# Batch attempt 1 — H3 capture, startup discrepancy

11.12.2026. Operator ZIP `20261211T075924Z-105c3267.zip`, 12356 bytes, SHA256 `c9e53894aa853c000177ae8a168ef3c29ce2a362659b19ded8e9431cfa8b2000`.

**Original batch status INCOMPLETE_OR_FAIL, H3 INCOMPLETE: Initial levels. H4–H6 and H10 were not executed.** Hardware observations inside the two marked windows support H3. Acceptance of the complete revised batch is pending rerun.

Independent archive inspection: outer ZIP CRC and inner SAL CRC pass; 4/4 reported SHA256 match; 23 raw UART frames and sequence numbers, 7 raw SNAP match parsed snapshots, 92/92 logged comparisons recomputed PASS. run_batch.py Git blob bde65327864a070872e31a8115461cd788e2f594 matches f2ca3a5; preflight.py Git blob b4c96f7afd348f17c59533fa26cd6537c81dee93. CSV 467 bytes SHA256 `6aeabfc0cd8453054a2a0365edd6ff41b2f39fd90222ae55fc88acea857aa8aa`; SAL 3170 bytes SHA256 `cc92d4b970e1183f77d28f35b4399410868d703d725389c5b9edc31aa168e8df`. Full original ZIP retained by operator. SAL CRC checked, not independently decoded.

[Original CSV](digital.csv) contains four initial HIGH channels (CH0/4/5/6) becoming LOW at 0.000512 s. Initial firmware BASE and CONFIG snapshots report PD23=0. Cause unresolved; neither physical glitch nor capture/export artifact established. No D9 marker in startup interval. MARK windows 0.288308–0.317799 s and 0.475112–0.5053795 s.

| Observation | PD2 | PD3 |
|---|---:|---:|
| Input rising s | 0.2950245 | 0.481852 |
| D9 start s | 0.295026 | 0.4818535 |
| D9 end s | 0.2950375 | 0.4818655 |
| Delay to marker us | 1.5 | 1.5 |
| Marker width us | 11.5 | 12.0 |
| changed | 04 | 08 |
| previous | 04 | 0C |
| count | 1 | 2 |

STOP_FINAL I=0, PCICR=PCMSK2=PCIFR=0, count=2. No further cases.

## Revised capture policy (not a hardware result)

Retain complete raw CSV; allow only paired, matching initial HIGH to LOW transitions in first 5 ms, before first MARK (after 100 ms), record each as startup_settling. Reject late or unpaired changes, any D9/D10/MARK startup activity; require stable LOW before measured phases and exact marked event counts. Revised hardware script keeps group masks and global interrupts off until after capture startup and an additional CAPTURE_BASE snapshot; then CFG/PCIE/SEI. No firmware changes. 5 ms is a selected guard for this script, not a silicon property. The old H3 CSV passes revised marked-window analysis, with startup discrepancy retained. Python local self-test: 9 positive synthetic cases, 19 invalid cases rejected; actual H3 regression and late/unpaired/ISR-negative variants checked. Revised hardware batch still needs execution.
