# NANO-04.6H6-R1 — fixed automated repeat protocol
12.12.2026 · KONTAKTS · А. А. Малачевский · ORCID 0009-0008-6009-3196

**PREREGISTERED BEFORE NEW CAPTURES. EXECUTION PENDING.** 
The separate preprint v0.1 (RU/EN) reports one tested specimen, two masked controls and two saturated runs. Effective contribution 166 cycles under the stated accounting assumptions; documented additive baseline 167 cycles. No identified instrumentation mechanism explains the discrepancy in the tests performed; neither systematic-error exclusion nor a silicon erratum is claimed. [H6 protocol](H6-RESEARCH.md) · [Build acceptance](H6-BUILD-ACCEPTANCE.md).

## Fixed repeat plan
Same accepted H6 image, legacy CH2/D9 and CH3/D10, same board, no firmware writes. Three blocks per sample rate, 24 captures total:
| Block | samples/s | Modes |
|---:|---:|---|
| 1 | 2000000 | 0 1 2 3 |
| 2 | 24000000 | 1 0 3 2 |
| 3 | 24000000 | 0 1 2 3 |
| 4 | 2000000 | 1 0 3 2 |
| 5 | 2000000 | 0 1 2 3 |
| 6 | 24000000 | 1 0 3 2 |

Modes 0/1 masked NOP/LDS controls; modes 2/3 saturated NOP/LDS. The original SAL metadata offers 24 MS/s, but new physical acquisition at that rate is not yet verified.

Accepted HEX SHA-256: `c13562a01537fc7489a6d342af05df62773038f336095b0efa5728a8f7d49efe`.
Source manifest SHA-256: `1d177f1fe4b0a225a0e5fae61f4b5a738d5b2cb6797478ff2ffbcc635f52897a`.
Delivered standalone repeat script NANO_H6_repeat.py SHA-256: `cbf583e4480a1f610e8bc52a149b4188eb7ede9771459765b4a0d93ac31bd94b`.
Delivered supplementary reproducibility ZIP SHA-256: `cfc0e638b8fcfcccc6c6c56806d14823a71e634a148531ebd55db51960712d0f`.

Script is delivered separately, invokes unchanged H6 service, checks original source hashes, reviewed HEX, flash receipt, ZIP CRC, capture hashes, requested rate, order, UART and CSV. Tested offline on both original H6 archives; deliberate CSV alteration, wrong rate and order rejected. Hardware execution not tested in authoring environment. No automatic retry after acquisition error. Preserve each attempt and incomplete run data. Scientific disagreement is not a transport failure and is retained.

For each case report W, L, N, R(167), R(166), effective C, W−W1, E/N/pending, D10 spacing and quantization bounds. Controls should agree within ±4 clocks; if they do not, absolute C remains conditional. No selection by observed result. Report all active results and incomplete attempts. Independent specimen and independent instrument, sparse IRQ, NOP-length variation and vector JMP/RJMP remain future discriminating tests.

## Preprint identifiers
RU PDF SHA-256 `15df437a3a452bbc10b48e6967cf9fa1d58c059b4a54c1f4002fa197e9247109`.
EN PDF SHA-256 `bf6b75226d074ef94126f7336fb86e587d9c90b288b7cc218ce27443b919b87d`.
No DOI assigned; files delivered in chat, not yet published in repository or Zenodo.
