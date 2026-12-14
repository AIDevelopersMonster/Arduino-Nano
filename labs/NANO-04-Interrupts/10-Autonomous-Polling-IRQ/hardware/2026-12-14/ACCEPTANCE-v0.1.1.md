# NANO-04.10H v0.1.1 — HARDWARE PASS_FULL_PLANNED_SCOPE (combined runs)
14.12.2026. H1–H13 individually accepted on the same approved v0.1.1 image, across two CLI runs; WEB H1 and H9 accepted separately. NOT a single uninterrupted full batch. No change of criteria, no retrospective acceptance of rejected capture.

## Evidence and independent replay
Source revision 70fd14e0ae865da382feca3eb378ead7dd314f995ba2eeb39499c5213145a4e6. Accepted HEX SHA256 ce1184f949517186553d10285015b1a439334d7a90a05306b15c85d562c24cb5. Original source ZIP and BUILD-20261214-221427840.zip compared bytewise: 8/8 source hashes, 7/7 build artifact hashes, identical manifest/build-info/artifacts in all three run ZIPs. Exact source server.py replay 382/382 synthetic host tests. All connection and run UART tx/rx pairs checked against raw rx_hex; 17/17 records equal independent decoding, individual reports equal summaries. Independent CSV transition count and exact wave-report replay: 16 accepted, 1 rejected under original initial-low gate. 34/34 capture artifact hashes, 17/17 nested SAL ZIP CRC (SAL content not independently decoded), original archive CRC PASS.

| Archive | SHA256 | Actual cases | MCU checks | Physical PASS |
|---|---|---|---:|---:|
| WEB 20261214T193834Z-ae19ee17.zip | b283878fbdf0f7fa832990a41e64e344f39f556bd874a45e0d157c19b0e78326 | H1,H9 | 57/57 | 2/2 |
| CLI 20261214T194413Z-2c10e4ca.zip | 4679c069ba68b3cd6478ddd4af4fb10b061ca47d2a4c72212ff046aac67b8eea | H1–H8 | 226/226 | 7/8 |
| CLI 20261214T195024Z-84f51d67.zip (120565 bytes) | d8990f99fe158c6881f101e3e5079c60559bafb6bf219fc753d8e15259cf2d66 | H1,H8–H13 | 199/199 | 7/7 |

Total 482/482 MCU checks, 17 MCU records, 16 accepted physical captures including repeated H1 and WEB H9. CLI coverage 13 unique cases, 14 accepted captures, 15 MCU records, 425/425 checks. Last run status PASS_SELECTED_SCOPE, no errors; requested modes [7,8,9,10,11,12], executed [0,7,8,9,10,11,12]. Paired H8/H9 comparison PASS. Prior H8 capture rejected for initial-high D9; cause not established, archive retained, not counted as physical PASS. Changed order after accepted H1; no firmware change. Prior v0.1.0 diagnostic runs excluded from acceptance totals.

## Accepted CLI results
H1–H7 from first CLI archive, H8–H13 from second.
E external D10 transitions; A completed ISR or poll hits; M merged (E-A-P); P pending OCF1A. Work field is normal work chunks or, for H8/H9, deadline-loop iterations (not interchangeable or CPU-load percentages).

| H | E | D9 | A | M | P | elapsed/target ticks | ISR | poll checks | work |
|---|---:|---:|---:|---:|---:|---|---:|---:|---:|
| H1 | 20 | 20 | 0 | 19 | 1 | 16410/16400 | 0 | 0 | 1749 |
| H2 | 20 | 20 | 20 | 0 | 0 | 16407/16400 | 0 | 1928 | 0 |
| H3 | 20 | 20 | 20 | 0 | 0 | 16410/16400 | 0 | 154 | 1228 |
| H4 | 20 | 20 | 20 | 0 | 0 | 16415/16400 | 20 | 0 | 1718 |
| H5 | 20 | 20 | 20 | 0 | 0 | 16415/16400 | 20 | 0 | 1718 |
| H6 | 20 | 6 | 6 | 13 | 1 | 16416/16400 | 0 | 7 | 1347 |
| H7 | 20 | 11 | 11 | 9 | 0 | 16412/16400 | 11 | 0 | 1584 |
| H8 | 266 | 126 | 126 | 139 | 1 | 17081/16416 | 126 | 0 | 102 |
| H9 | 260 | 260 | 123 | 136 | 1 | 16676/16416 | 123 | 0 | 101 |
| H10 | 20 | 20 | 0 | 19 | 1 | 16411/16400 | 0 | 0 | 1749 |
| H11 | 20 | 20 | 0 | 19 | 1 | 16411/16400 | 0 | 0 | 1749 |
| H12 | 0 | 0 | 0 | 0 | 0 | 16407/16400 | 0 | 0 | 1749 |
| H13 | 20 | 10 | 10 | 10 | 0 | 16415/16400 | 0 | 82 | 1403 |

## Conclusions and limits
H8/H9 TOP=63, N=256, same ISR sequence, different PINB write mask (2/0), nominal event period 32 us, calculated ISR 67 us excluding entry/vector. H8 126/266=47.3684% output transitions; H9 260/260=100%, although CPU completes only 123/260 events. Balances 266=126+139+1, 260=123+136+1. Actual windows differ; compare measured fractions rather than presume equal event counts. Deadline overshoot H8 665 ticks=332.5 us, H9 260 ticks=130 us, within unchanged 2048-tick bound. Measured D10 intervals 32–32.5 us. In all accepted hardware-output cases D9/D10 transitions coincide at recorded sample times (0.5 us nominal sampling). Normal D10 intervals 401–401.5 us; no clock calibration asserted. No-loss software delays: maximum H2 4.5 us, H3 43 us, H4 6 us, relative to D10, not isolated ISR latency. No per-event pairing in loss cases. No energy or exact CPU-load measurement. Autonomous hardware can preserve the physical output even when software cannot account for every event; not a claim that interrupt loss is harmless for arbitrary applications.

Original ZIPs retained locally; raw CSV and SAL files not published by this receipt. Prior [build](BUILD-ACCEPTANCE-v0.1.1.md), [WEB](WEB-ACCEPTANCE-v0.1.1.md), [CLI partial](CLI-PARTIAL-v0.1.1.md), [v0.1.0 review](REVIEW-v0.1.0.md). Next: unified Russian methodical guide, then final video.
