# NANO-04.10H v0.1.0 — PARTIAL PASS / REPAIR REQUIRED
14.12.2026. Three original operator archives retained locally, SHA256:
- WEB 20261214T181819Z-04814914.zip: 51032a104556f328eeb3943eddd1a5f5c330e10e9fd375253cea2f9f867617f3
- WEB 20261214T181945Z-cf9e957c.zip: e57f94fc32b8858aecc7f06af1b5b346eafd4f520c64dfdd3d8381dfecf48bb0
- CLI 20261214T182215Z-cd925bdc.zip: a2a0799a073693c2d01a2c2617761388328f1a92078978b6f705344f90217d20

All ZIP CRC PASS; 11 nested SAL ZIP CRC PASS, not decoded. Exact approved build-info, source manifest and seven artifacts in all three archives. All 22 capture artifact hashes confirmed. All 11 PROBE records replayed from raw rx_hex; 308/312 MCU checks PASS, 9/11 MCU records PASS. All eight accepted CSV wave reports replayed exactly using v0.1.0 server.py. Host self-test 382/382. No full run PASS.

CLI H1–H7 PASS, each E(D10)=20; D9=20,20,20,20,20,6,11. H6 pending=1, accepted=6, merged=13. H7 accepted=11, pending=0, merged=9. One WEB H1 PASS; other WEB H1 MCU PASS but capture starts D9/D10 high, both fall at 0.768ms, initial-state gate rejects. No cause established. H10–H13 not run; requested/planned executed_modes list is not proof of actual execution.

H8/H9 both fault=4, elapsed=20716 ticks vs target=16416; allowed upper bound=18464. Both phase43, ISR started/completed=153, OCF1A=1, E estimate=323, merged estimate=169. H8 raw CSV starts D9 high, transition to low at 0.512ms before event train. Within working interval D10=323, D9=153; H9 D10=D9=323. Preliminary diagnostic observations only, not formal physical PASS. H8/H9 period 32.0–32.5us measured; same requested ISR delay, same final counts. The ordinary main loop is too slow to observe deadline under saturated interrupt load. No evidence that this is a wiring fault; initial state capture issue remains separate.

## Corrective candidate v0.1.1
Local ZIP NANO-04.10H-v0.1.1.zip SHA256 f9945323775809917273fbda508557d7e7268df793012366fa0a76af8a898351. Original H8/H9 common ISR and poll_one assembly unchanged. Timer3 normal /8, OCR3A=target, no interrupt; short wait_deadline checks latched OCF3A and executes CLI immediately after detection. Fast work field now counts deadline-loop iterations, not comparable to normal work chunks. Add 200ms STOP-to-capture settle; preserve initial zero and all physical acceptance gates, preserve +2048 tick limit; no crop or automatic retry. 382/382 host synthetic checks, 27/27 parser tests, JS syntax PASS, 8/8 source hashes, ZIP CRC PASS. Not yet compiled or flashed. Next: Build only, independent linked review of wait_deadline and Timer3 configuration, then WEB H9 + automatic H1 and full CLI. Preserve v0.1.0 evidence; do not combine counts across versions as a single acceptance.
