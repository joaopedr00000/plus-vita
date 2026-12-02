#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Focus experiment: report committed results, not interrupted measurements."""
import sys,pathlib
p=pathlib.Path(sys.argv[1]);rows={};current=None;pending=None
for line in p.read_text(errors="replace").splitlines():
    fields=dict(x.split("=",1) for x in line.split()[1:] if "=" in x)
    if line.startswith("CASE_ID "):current=fields["id"];pending=None
    elif line.startswith("CASE "):pending=fields
    elif line.startswith("CASE_COMMIT ") and current==fields.get("id"):
        if pending and fields["rc"]=="0" and pending["rc"]=="0":rows[current]=pending
        current=None;pending=None
for k,r in sorted(rows.items(),key=lambda x:int(x[0])):
    n=int(r["frames"]);fps=int(r["output_millifps"])/1000
    p95=int(r["arrival_p95_us"])/1000;late=int(r["cadence_late"])
    full=int(r["submitted"])==int(r["decoded"])==int(r["shown"])==n
    status="HOST/DECODE ONLY" if not full else "THROUGHPUT ONLY" if r["paced"]=="0" else "CANDIDATE" if n==3600 and fps>=59.4 and late<=n//100 and p95<=100 else "BELOW TARGET"
    print(k,"profile",r["profile"],"frames",n,"fps",fps,"arrival_p95_ms",p95,"cadence_late",late,"hash",r["checksum"],"status",status)
print("Committed successful cases:",len(rows),"/ 8")
print("A candidate requires separate repeatability and integrity validation; no physical scanout or live-network claim.")
