# NANO-04.3H — H3–H6, H10: HARDWARE PASS

11.12.2026. **PASS_H3_H6_H10 — 6/6 captures, 673/673 comparisons.** Source archive: `20261211T080723Z-a41908a2.zip`, 31782 bytes, SHA-256 `d8359ed5ad020dd925a755435a9f653b51b0c4dbc728e8581d179b0a113bf1c7`. Firmware source a7e943624c47c69b6f4b8a85017c1646d1bc923c, AVRPCINT/1 v0.1.0, COM4, Logic 2 at 2 MS/s. Batch revision [538e7d2](https://github.com/AIDevelopersMonster/Arduino-Nano/commit/538e7d2445a9ecc81d31a469db42f9fa2560a8c4). No firmware changes.

## Independent inspection of the supplied ZIP

Outer ZIP CRC PASS; all 6 nested SAL archive CRCs PASS (SAL samples not independently decoded). All 12 reported capture/CSV SHA-256 values and both source hashes match the bytes. Git blob IDs of run_batch.py and preflight.py: ac803557164122ab495852aff532d6f8025e67f8 and b4c96f7afd348f17c59533fa26cd6537c81dee93. 152 UART sequence numbers and raw replies checked; 53 SNAP decoded and matched to parsed snapshots. All 673 comparisons recomputed using raw SNAP values and recorded expected values. CSV timestamps on sample grid, channel levels, marked windows, input/generator correspondence and ISR counts independently examined. 11 measured input transitions and 9 D9 markers; total capture duration 48.14848 s. All 6 STOP_FINAL snapshots: I=0, PCICR=PCMSK2=PCIFR=0. This verifies the supplied evidence; no separate physical execution on another board.

| Case | Comparisons | D9 markers | Original CSV |
|---|---:|---:|---|
| H3 | 100/100 | 2 | [digital.csv](H3/digital.csv) |
| H4 | 115/115 | 1 | [digital.csv](H4/digital.csv) |
| H5 | 100/100 | 1 | [digital.csv](H5/digital.csv) |
| H6 | 115/115 | 1 | [digital.csv](H6/digital.csv) |
| H10-I1 | 114/114 | 2 | [digital.csv](H10-I1/digital.csv) |
| H10-I0 | 129/129 | 2 | [digital.csv](H10-I0/digital.csv) |

## Observed register states (hex except I/count)

| Case / phase | I | PCICR | PCIFR | PD23 | previous | changed | rising | falling | count |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| H3 PD2 | 1 | 04 | 00 | 04 | 04 | 04 | 04 | 00 | 1 |
| H3 PD3 | 1 | 04 | 00 | 0C | 0C | 08 | 08 | 00 | 2 |
| H4 pending PD2 | 0 | 04 | 04 | 04 | 00 | 00 | 00 | 00 | 0 |
| H4 pending both | 0 | 04 | 04 | 0C | 00 | 00 | 00 | 00 | 0 |
| H4 SEI | 1 | 04 | 00 | 0C | 0C | 0C | 0C | 00 | 1 |
| H5 pending | 0 | 04 | 04 | 04 | 00 | 00 | 00 | 00 | 0 |
| H5 SEI | 1 | 04 | 00 | 04 | 04 | 04 | 04 | 00 | 1 |
| H6 pending rise | 0 | 04 | 04 | 04 | 00 | 00 | 00 | 00 | 0 |
| H6 pending fall | 0 | 04 | 04 | 00 | 00 | 00 | 00 | 00 | 0 |
| H6 SEI | 1 | 04 | 00 | 00 | 00 | 00 | 00 | 00 | 1 |
| H10-I1 PCIE off edge | 1 | 00 | 04 | 04 | 00 | 00 | 00 | 00 | 0 |
| H10-I1 enable PCIE | 1 | 04 | 00 | 04 | 04 | 04 | 04 | 00 | 1 |
| H10-I1 control fall | 1 | 04 | 00 | 00 | 00 | 04 | 00 | 04 | 2 |
| H10-I0 PCIE off edge | 0 | 00 | 04 | 04 | 00 | 00 | 00 | 00 | 0 |
| H10-I0 enable PCIE | 0 | 04 | 04 | 04 | 00 | 00 | 00 | 00 | 0 |
| H10-I0 SEI | 1 | 04 | 00 | 04 | 04 | 04 | 04 | 00 | 1 |
| H10-I0 control fall | 1 | 04 | 00 | 00 | 00 | 04 | 00 | 04 | 2 |

PCMSK2=0C for H3/H4, 04 for H5/H6/H10. EIMSK=00. The snapshots are discrete software observations, not continuously traced registers.

## Interpretation

- H3: two individually masked inputs use one group handler.
- H4: two sequential physical transitions under CLI leave a single pending group flag; one handler reads both changed inputs. Not simultaneous physical edges.
- H5: SEI services a pending request without a new input edge.
- H6: 0→1→0 under CLI leaves PCIF2 set. One ISR occurs after SEI but changed=0. A single flag is not an event counter or history of edges.
- H10: **hypothesis B** on the tested ATmega328PB board, PCINT18/PCINT2, both I=1 and I=0. PCIF2 is set with PCIE2=0. Enabling PCIE2 with I=1 services the existing request; with I=0 the flag remains pending until SEI. A new falling edge gives a second ISR in each trial. The result is not yet a physical verification of groups 0, 1, 3 or every silicon revision.

All nine D9 pulses measured 11.5 µs; the four immediate-response edges with markers measured 1.5 µs input-to-D9. Sample interval 0.5 µs. D9 is a partial ISR marker, not full ISR time or pure hardware latency.

## Startup discrepancy retained

H3: paired loopbacks CH0/6 and CH4/5 fall at 512 µs. H4 and H5: both pairs fall at 768 µs. H6: CH0/6 falls at 768 µs. No startup transitions in either H10 capture. These events precede marked windows; no D9 or D10 pulse accompanies them. CAPTURE_BASE reports LOW before configuration. The revised 5 ms startup guard accepts only paired settling, not arbitrary pre-window events. The physical or capture/export cause has not been determined. Raw CSVs preserved without trimming.

## Evidence scope

The published CSVs preserve original CRLF bytes and source hashes below. Complete report.json, UART frames, SAL files and scripts remain in the supplied operator ZIP; the table here is a derived extract, not a replacement for the primary ZIP. Keep the primary ZIP before deleting local working folders.

| CSV | Bytes | SHA-256 |
|---|---:|---|
| H3 | 467 | `4fe6c9876f1a0db9e5f3daaea1c1f05cadc0f9a684b2e9a1a34d2ce9707fd8bb` |
| H4 | 467 | `8150cea755a5b42b44da5419d79b70ee3a0c756813002e2678f3278746b9a6d3` |
| H5 | 380 | `e2b8406100059c1005d52e300a5722477a867a7362d04bfa21f6541254bd4faf` |
| H6 | 467 | `ffda210484e5f2a77e85c23036a9aadc5ec4551fbdd8e7c9c5a60d1b53d3b9f7` |
| H10-I1 | 496 | `049ebf89704c6788894206f672e989ae980c3b34a1a1a20d2fa25c901f374873` |
| H10-I0 | 554 | `f20bbe5eb9d8265b1a51588f5c51b91bb962a2c6924d5a9ad42d6615c609dbfa` |

H1/H2 were accepted in earlier records (184/184 comparisons); this batch adds 673/673, so the first PCINT2 hardware programme has 8 accepted capture cases, 857/857 comparisons (excluding H0.1 and the incomplete first batch). H7–H9 remain open. No fresh-PC reproduction claimed.
