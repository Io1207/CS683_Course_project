#!/usr/bin/env python3
"""Summarise ChampSim text outputs named <config>__<trace>.txt.

usage: summarize.py RESULTS_DIR [--base base] [--csv out.csv]

Per (trace, config): IPC, speedup over base, demand MPKI at L1D/L2C/LLC
(LOAD+RFO misses), DRAM traffic relative to base (RQ+WQ row-buffer hits+misses)
"""
import argparse, csv, glob, math, os, re, sys

def parse(path):
    s = open(path, errors="replace").read()
    roi = s.split("Region of Interest Statistics")[-1]
    m = re.search(r"CPU 0 cumulative IPC: ([\d.]+) instructions: (\d+)", roi)
    if not m:
        return None
    # multi-core: throughput = sum of per-core IPC; MPKI below is per instruction of core 0
    ipcs = [float(x) for x in re.findall(r"CPU \d+ cumulative IPC: ([\d.]+)", roi)]
    r = {"ipc": sum(ipcs), "instr": int(m.group(2))}
    for lvl, name in (("L1D", r"cpu0_L1D"), ("L2C", r"cpu0_L2C"), ("LLC", r"LLC")):
        miss = 0
        for t in ("LOAD", "RFO"):
            mm = re.search(rf"cpu0->{name} {t}\s+ACCESS:\s+\d+\s+HIT:\s+\d+\s+MISS:\s+(\d+)", roi)
            miss += int(mm.group(1)) if mm else 0
        r[f"{lvl}_mpki"] = 1000.0 * miss / r["instr"]
    dram = sum(int(x) for x in re.findall(r"ROW_BUFFER_(?:HIT|MISS):\s+(\d+)", roi))
    r["dram"] = dram
    mm = re.search(r"RASP(?:\[cpu0_L1D\])? issued: (\d+) useful: (\d+) \(([\d.]+)%\)", s)
    if mm:
        r["rasp_issued"], r["rasp_acc"] = int(mm.group(1)), float(mm.group(3))
    return r

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--base", default="base")
    ap.add_argument("--csv")
    ap.add_argument("--order", help="variants.txt: list configs in that order")
    a = ap.parse_args()

    res = {}
    for f in glob.glob(os.path.join(a.dir, "*__*.txt")):
        cfg, trace = os.path.basename(f)[:-4].split("__", 1)
        r = parse(f)
        if r:
            res[(trace, cfg)] = r
    traces = sorted({t for t, _ in res})
    cfgs = sorted({c for _, c in res}, key=lambda c: (c != a.base, c))
    if a.order:
        names = [l.split("|")[0].strip() for l in open(a.order) if "|" in l and not l.lstrip().startswith("#")]
        cfgs.sort(key=lambda c: (names.index(c) if c in names else len(names), c))

    rows = []
    for t in traces:
        b = res.get((t, a.base))
        for c in cfgs:
            r = res.get((t, c))
            if not r:
                continue
            row = {"trace": t, "config": c, "ipc": r["ipc"],
                   "speedup": r["ipc"] / b["ipc"] if b else float("nan"),
                   "L1D_mpki": r["L1D_mpki"], "L2C_mpki": r["L2C_mpki"], "LLC_mpki": r["LLC_mpki"],
                   "dram_x": r["dram"] / b["dram"] if b and b["dram"] else float("nan"),
                   "rasp_acc": r.get("rasp_acc", "")}
            rows.append(row)

    hdr = f"{'trace':18} {'config':14} {'IPC':>7} {'speedup':>8} {'L1D':>7} {'L2C':>7} {'LLC':>7} {'DRAMx':>6} {'RASPacc':>8}"
    print(hdr + "\n" + "-" * len(hdr))
    last = None
    for r in rows:
        if last and r["trace"] != last:
            print()
        last = r["trace"]
        acc = f"{r['rasp_acc']:.1f}%" if r["rasp_acc"] != "" else ""
        print(f"{r['trace']:18} {r['config']:14} {r['ipc']:7.3f} {r['speedup']:8.2f} {r['L1D_mpki']:7.1f} {r['L2C_mpki']:7.1f} "
              f"{r['LLC_mpki']:7.1f} {r['dram_x']:6.2f} {acc:>8}")

    print("\ngeomean speedup over", a.base)
    for c in cfgs:
        sp = [r["speedup"] for r in rows if r["config"] == c and not math.isnan(r["speedup"])]
        if sp:
            print(f"  {c:14} {math.exp(sum(map(math.log, sp)) / len(sp)):.3f}  ({len(sp)} traces)")

    if a.csv:
        with open(a.csv, "w", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
            w.writeheader()
            w.writerows(rows)

if __name__ == "__main__":
    sys.exit(main())
