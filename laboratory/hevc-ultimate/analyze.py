#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Offline report; only cases with a successful post-cleanup commit count."""
import csv, pathlib, sys
from collections import defaultdict
path=pathlib.Path(sys.argv[1])
pending={};rows={};ident={}
for line in path.read_text(errors="replace").splitlines():
    parts=line.split()
    if not parts:continue
    fields=dict(x.split("=",1) for x in parts[1:] if "=" in x)
    if parts[0]=="CASE_ID":ident=fields;pending={}
    elif parts[0]=="CASE" and ident:pending={**ident,**fields}
    elif parts[0]=="CASE_COMMIT" and ident.get("id")==fields.get("id") and pending:
        if fields.get("rc")=="0" and pending.get("rc")=="0":rows[fields["id"]]=pending
        else:rows.pop(fields["id"],None)
        pending={};ident={}
verified=defaultdict(set)
for r in rows.values():
    if r.get("verify")=="1":verified[(r["fixture"],r["w"],r["h"],r["input_fps"],r["target_kbps"])].add(r["checksum"])
def classify(r):
    n=int(r["frames"]);fps=int(r["input_fps"])
    key=(r["fixture"],r["w"],r["h"],r["input_fps"],r["target_kbps"])
    if len(verified[key])>1:return "HASH_MISMATCH"
    if not (int(r["decoded"])==int(r["submitted"])==n):return "INCOMPLETE"
    if r.get("display")!="1" or int(r["shown"])!=n:return "DECODE_ONLY"
    if r.get("paced")!="1":return "THROUGHPUT_ONLY"
    if r.get("jitter")=="1":return "JITTER_EXPERIMENT"
    if r.get("synthetic_load")=="1":return "LOAD_EXPERIMENT"
    if int(r["output_millifps"])<fps*980 or int(r["cadence_late"])>n//100:return "BELOW_TARGET"
    if int(r["arrival_samples"])!=n or int(r["arrival_p95_us"])>3_000_000//fps:return "LATENCY_LIMIT"
    if r.get("verify")!="1" or not verified[key]:return "TIMING_CANDIDATE_UNVERIFIED"
    return "SOAK_CANDIDATE" if n>=3600 else "SHORT_CANDIDATE"
out=path.with_suffix(".csv")
result=[{**r,"classification":classify(r)} for r in rows.values()]
if result:
    columns=list(dict.fromkeys(k for r in result for k in r))
    with out.open("w",newline="") as f:
        writer=csv.DictWriter(f,fieldnames=columns);writer.writeheader();writer.writerows(result)
print("completed_unique",len(result),"csv",out)
for r in sorted((r for r in result if r["h"]=="720" and r["input_fps"]=="60"),key=lambda r:(r["classification"]!="SOAK_CANDIDATE",r["classification"]!="SHORT_CANDIDATE",int(r["arrival_p95_us"]) if int(r["arrival_samples"]) else 10**9,-int(r["output_millifps"])))[:20]:
    print(r["id"],r["classification"],"fixture",r["fixture"],"profile",r["profile"],"fps",int(r["output_millifps"])/1000,"p95_us",r["arrival_p95_us"],"late",r["cadence_late"])
