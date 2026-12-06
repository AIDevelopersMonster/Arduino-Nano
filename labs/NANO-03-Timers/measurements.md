# NANO-03 — Measurement protocol, 2026-12-06

Recomputed from original Logic 2 CSV files. Sample step 0.5 us. Frequency = number of full rising-edge intervals / elapsed time.

| Capture | Rows | Last timestamp (s) | SHA256 |
|---|---:|---:|---|
| digital.csv |22164|1.04448|3d79fde221ea48d1ebafcbaec87a18b0d8873f39a10c4abccab62ca6a2d110ae|
| digital(1).csv |20310|1.024|48a4820d2d20cc2d6200c10b5777ff248dec0350e3940a05b7f74c77be02cd97|
| digital(2).csv |95023|5.05856|ea7814f5c5c0b0d19817f21be7c790596d6188114e79f121ff185879b4086c9f|

| TC | Baseline Hz | IDLE Hz | A Hz | B Hz | C Hz | Full periods A/B/C |
|---|---:|---:|---:|---:|---:|---|
|0|498.090652|498.100563|498.078068|498.074929|498.068171|23/213/1475|
|1|996.180987|996.201919|996.142597|996.149857|996.136428|47/426/2952|
|2|1992.361974|1992.402500|1992.306306|1992.301096|1992.272856|94/855/5904|
|3|3984.723789|3984.805183|3984.609709|3984.597238|3984.545631|189/1711/11810|
|4|7969.447419|7969.610002|7969.213669|7969.203755|7969.091221|380/3422/23621|

A window [1.617030,1.6647855), B [1.6647855,2.0943465), C [2.0943465,5.05856). Reset starts at 1.3213905; marker state returns 000 at 1.617025 (analysis begins 5 us later). All within-mode periods range by one sample only. Boundary A/B and B/C periods (us): TC0 2008/2007.5; TC1 1003.5/1004; TC2 502/502; TC3 251/251; TC4 125.5/125.5. No missed full periods detected at these transitions. Reset excluded. Common clock scale approximately −0.382%; no independent reference clock calibration.

Reproduce with Python:
```
python analyze.py digital.csv
python analyze.py "digital(1).csv"
python analyze.py "digital(2).csv" --start 1.617030 --end 1.6647855
python analyze.py "digital(2).csv" --start 1.6647855 --end 2.0943465
python analyze.py "digital(2).csv" --start 2.0943465 --end 5.05856
```
Original CSV files retained locally; not yet uploaded to GitHub. Hashes identify originals. 
