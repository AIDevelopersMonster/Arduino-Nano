# NANO-04.8H — HARDWARE CLI acceptance
13.12.2026 · PASS_SELECTED_SCOPE: 12/12 physical captures, 186/186 MCU checks.
Original operator ZIP 20261213T171224Z-b8db637e.zip, 117813 bytes, SHA-256 bf0571335de8ed3d11b78fb8803abcbb2077e5198ce10ee6be552e298ef4e617. ZIP CRC and 12 nested SAL CRC PASS. Build artifacts 7/7 and capture files 24/24 hashes verified. Original report files equal summary entries. All 12 raw UART PROBE replies decoded again with accepted source, exact record match; all 12 CSVs parsed again and wave records matched. Source manifest SHA-256 ebfe8da15a3144b15c4379cae16acae83a12e86e64d2ee763143d6dfa8e6f8be; accepted HEX E9E8D96F8AD6AFE8627BA2A253584D6B3B67C94129E7EB4EA53D58DD17C9262D. No errors. Original ZIP with CSV/SAL retained separately; raw captures not published by this receipt.

| Case | Copy | Final SRAM | ISR count | Result |
|---|---:|---:|---:|---|
| H1 | 511 | 256 | 1 | torn copy |
| H2 | 255 | 256 | 1 | coherent |
| H3a | 8 | 8 | 1 | lost increment |
| H3b | 8 | 9 | 1 | both increments retained |
| H4a | 2 | 0 | 1 | clear loss 1 |
| H4b | 2 | 1 | 1 | clear loss 0 |
| H5a | 1 | 0 | 3 | flag merges 2 |
| H5b | 3 | 0 | 3 | all retained |
| H6 | — | 1 | 1 | four physical compare transitions, three merged |
| H7a | — | 0 | 0 | I=0, pending flag and mask both 0x02 before cleanup |
| H7b | — | 1 | 1 | I=1 before cleanup |
| H8 | 255 | 0 | 3 | saturation loss 2 |

H1 A+ B+ B- A-: relative edges 0,66,100,102.5 us. H2 A+ A- B+ B-: relative edges 0,64.5,66,100 us. D9 observation window, D10 ISR body; neither is full ISR duration or exact CLI interval. H6 D9 is instead physical OC1A, four transitions at relative 0,64.5,128.5,193 us; D10 rise/fall 229.5/263.5 us; Timer3 window 4623, TCNT1=521; one serviced request from four events. 2 MS/s nominal, not cycle metrology. Selected finite experiments, not exhaustive hardware or compiler proof.

HARDWARE WEB is included in the accepted local ZIP; its browser demonstration has not yet been performed. Use Start-Atomicity.ps1 -Action Web -Port COM4 without reflashing the existing image. http://127.0.0.1:8771/ . H1 and H2 recommended for demonstration. CLI evidence already accepted; no rerun of full series needed. Methodical manual not yet created.
