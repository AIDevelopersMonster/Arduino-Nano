"""Analyze Logic 2 digital CSV: python analyze.py FILE --start 0 --end 1.0"""
import argparse, csv, hashlib, statistics, bisect
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument("file",type=Path)
p.add_argument("--start",type=float,default=0)
p.add_argument("--end",type=float,default=float("inf"))
a=p.parse_args()
r=[[] for _ in range(8)]
changes=[[] for _ in range(8)]
prev=None
with a.file.open(encoding="utf-8-sig",newline="") as f:
 reader=csv.reader(f)
 header=next(reader)
 for count,row in enumerate(reader,1):
  t=float(row[0]); v=list(map(int,row[1:9]))
  if prev is None: initial=v[:]
  else:
   for j in range(8):
    if v[j]!=prev[j]:
     changes[j].append((t,v[j]))
     if v[j]==1:r[j].append(t)
  prev=v
print("SHA256",hashlib.sha256(a.file.read_bytes()).hexdigest())
print("rows",count,"last timestamp",t,"initial",initial)
for j in range(5):
 q=[x for x in r[j] if a.start<=x<a.end]
 d=[y-x for x,y in zip(q,q[1:])]
 if d:
  print(j,"periods",len(d),"Hz",len(d)/(q[-1]-q[0]),
        "min_us",min(d)*1e6,"max_us",max(d)*1e6,
        "population_sd_us",statistics.pstdev(d)*1e6)
for j in (5,6,7):
 print("CH",j,"transitions",len(changes[j]))
 if j>5: print(changes[j])
for b in (1.6647855,2.0943465):
 if a.file.name=="digital(2).csv":
  print("boundary",b,[(rj[k]-rj[k-1])*1e6 for rj in r[:5] for k in [bisect.bisect_left(rj,b)] if 0<k<len(rj)])
