#!/usr/bin/env python3
"""Parse ChampSim outputs from run_sims.sh into a table and slide-ready plots.

python3 analyze.py [RESULTS_DIR] [--base base] [--level auto|L1D|L2C|LLC]

Reads RESULTS_DIR/<config>/<trace>.txt, writes into RESULTS_DIR:
    summary.csv   one row per (trace, config) with every metric
    summary.md    the key metrics as markdown tables (paste into notes)
    plots/*.png   speedup, accuracy, coverage, MPKI, DRAM traffic, accuracy-vs-coverage scatter

Metrics:
    IPC, speedup         IPC / IPC of the base config on the same trace
    MPKI (L1D/L2C/LLC)   demand (LOAD+RFO) misses per 1000 instructions
    accuracy             useful prefetches / issued prefetches
    coverage             1 - demand misses / base demand misses, at the prefetch level X(negative = the prefetcher added misses, i.e. pollution)
    DRAM traffic         read + write requests reaching DRAM, normalized to base
"""
import argparse, csv, math, re, sys
from pathlib import Path

LEVELS = ["L1D", "L2C", "LLC"]

# Study order, grouped by access pattern; anything else is appended alphabetically.
TRACE_ORDER = [
    "stream_relu_8M",
    "gemm_ijk_n512", "gemm_ijk_n2048", "gemm_ikj_n1024", "gemm_tiled_n1024_t16",
    "conv_direct_c256", "softmax_c512K", "attn_h16",
    "emb_uni_256K", "emb_uni_256M", "emb_zipf_256M",
    "spmm_random_F32", "spmm_banded_F32",
    "train_uniform",
]

CACHE_RE = re.compile(
    r"^(?:cpu\d+->)?(?:cpu\d+_)?(L1I|L1D|L2C|LLC|ITLB|DTLB|STLB)\s+"
    r"(TOTAL|LOAD|RFO|PREFETCH|WRITE|WRITEBACK|TRANSLATION)\s+ACCESS:\s*(\d+)\s+HIT:\s*(\d+)\s+MISS:\s*(\d+)",
    re.M)
PF_RE = re.compile(
    r"^(?:cpu\d+->)?(?:cpu\d+_)?(L1D|L2C|LLC)\s+PREFETCH\s+REQUESTED:\s*(\d+)\s+ISSUED:\s*(\d+)"
    r"\s+USEFUL:\s*(\d+)\s+USELESS:\s*(\d+)", re.M)
IPC_RE = re.compile(r"cpu\s*0\s+cumulative IPC:\s*([\d.]+)\s+instructions:\s*(\d+)\s+cycles:\s*(\d+)", re.I)
DRAM_RE = re.compile(r"(RQ|WQ)\s+ROW_BUFFER_HIT:\s*(\d+)\s+ROW_BUFFER_MISS:\s*(\d+)")


def parse(path):
    text = path.read_text(errors="replace")
    i = text.rfind("Region of Interest Statistics")
    if i < 0:
        return None
    roi = text[i:]
    m = IPC_RE.search(roi)
    if not m:
        return None
    r = {"ipc": float(m.group(1)), "instr": int(m.group(2)), "cycles": int(m.group(3))}
    for lvl, kind, acc, hit, miss in CACHE_RE.findall(roi):
        r[f"{lvl}_{kind}_access"] = int(acc)
        r[f"{lvl}_{kind}_miss"] = int(miss)
    for lvl, req, iss, use, useless in PF_RE.findall(roi):
        r[f"{lvl}_pf_requested"] = int(req)
        r[f"{lvl}_pf_issued"] = int(iss)
        r[f"{lvl}_pf_useful"] = int(use)
        r[f"{lvl}_pf_useless"] = int(useless)
    dram = {"RQ": 0, "WQ": 0}
    for q, hit, miss in DRAM_RE.findall(roi):
        dram[q] += int(hit) + int(miss)
    r["dram_reads"], r["dram_writes"] = dram["RQ"], dram["WQ"]
    r["dram_total"] = dram["RQ"] + dram["WQ"]
    for lvl in LEVELS:
        r[f"{lvl}_demand_miss"] = r.get(f"{lvl}_LOAD_miss", 0) + r.get(f"{lvl}_RFO_miss", 0)
        r[f"{lvl}_mpki"] = 1000 * r[f"{lvl}_demand_miss"] / r["instr"]
    return r


def pf_level(r, forced):
    if forced != "auto":
        return forced
    issued = {l: r.get(f"{l}_pf_issued", 0) for l in LEVELS}
    best = max(issued, key=issued.get)
    return best if issued[best] > 0 else None


def div(a, b):
    return a / b if b else float("nan")


def geomean(xs):
    xs = [x for x in xs if x > 0 and not math.isnan(x)]
    return math.exp(sum(map(math.log, xs)) / len(xs)) if xs else float("nan")


def mean(xs):
    xs = [x for x in xs if not math.isnan(x)]
    return sum(xs) / len(xs) if xs else float("nan")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("results", nargs="?", default="results")
    ap.add_argument("--base", default="base", help="config name used as the baseline (default: base)")
    ap.add_argument("--level", default="auto", choices=["auto"] + LEVELS,
                    help="level for accuracy/coverage (default: wherever the prefetcher issues)")
    args = ap.parse_args()

    root = Path(args.results)
    data, configs = {}, []
    for cdir in sorted(p for p in root.iterdir() if p.is_dir() and p.name != "plots"):
        for f in sorted(cdir.glob("*.txt")):
            r = parse(f)
            if r is None:
                print(f"warning: could not parse {f} (incomplete run?)", file=sys.stderr)
                continue
            data[(f.stem, cdir.name)] = r
            if cdir.name not in configs:
                configs.append(cdir.name)
    if not data:
        sys.exit(f"No parsable results under {root}/")
    if args.base not in configs:
        sys.exit(f"Baseline config '{args.base}' not found. Configs: {', '.join(configs)}. Use --base.")
    configs.remove(args.base)
    configs = [args.base] + configs
    others = configs[1:]

    traces = sorted({t for t, _ in data}, key=lambda t: (TRACE_ORDER.index(t) if t in TRACE_ORDER else 99, t))

    rows = []
    for t in traces:
        b = data.get((t, args.base))
        for c in configs:
            r = data.get((t, c))
            if r is None:
                print(f"warning: missing {c}/{t}", file=sys.stderr)
                continue
            lvl = pf_level(r, args.level)
            row = {"trace": t, "config": c, "ipc": r["ipc"], "instr": r["instr"], "cycles": r["cycles"],
                   "speedup": div(r["ipc"], b["ipc"]) if b else float("nan"),
                   "pf_level": lvl or "",
                   **{f"{l}_mpki": r[f"{l}_mpki"] for l in LEVELS},
                   "dram_reads": r["dram_reads"], "dram_writes": r["dram_writes"],
                   "dram_traffic_norm": div(r["dram_total"], b["dram_total"]) if b else float("nan")}
            if lvl:
                row["pf_issued"] = r.get(f"{lvl}_pf_issued", 0)
                row["pf_useful"] = r.get(f"{lvl}_pf_useful", 0)
                row["pf_useless"] = r.get(f"{lvl}_pf_useless", 0)
                row["accuracy"] = div(row["pf_useful"], row["pf_issued"])
                row["coverage"] = (1 - div(r[f"{lvl}_demand_miss"], b[f"{lvl}_demand_miss"])) if b else float("nan")
            rows.append(row)

    fields = ["trace", "config", "ipc", "speedup", "pf_level", "pf_issued", "pf_useful", "pf_useless",
              "accuracy", "coverage", "L1D_mpki", "L2C_mpki", "LLC_mpki",
              "dram_reads", "dram_writes", "dram_traffic_norm", "instr", "cycles"]
    with open(root / "summary.csv", "w", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        for row in rows:
            w.writerow({k: (f"{v:.4f}" if isinstance(v, float) else v) for k, v in row.items()})

    get = {(r["trace"], r["config"]): r for r in rows}

    def col(metric, c):
        return [get.get((t, c), {}).get(metric, float("nan")) for t in traces]

    # ---- markdown summary ----
    def fmt(v, pct=False):
        if isinstance(v, float) and math.isnan(v):
            return "–"
        return f"{100*v:.1f}%" if pct else f"{v:.3f}"

    md = []
    def table(title, metric, cs, pct=False, agg=None, aggname=""):
        md.append(f"### {title}\n")
        md.append("| trace | " + " | ".join(cs) + " |")
        md.append("|---|" + "---|" * len(cs))
        for t in traces:
            md.append(f"| {t} | " + " | ".join(fmt(get.get((t, c), {}).get(metric, float('nan')), pct) for c in cs) + " |")
        if agg:
            md.append(f"| **{aggname}** | " + " | ".join(fmt(agg(col(metric, c)), pct) for c in cs) + " |")
        md.append("")
    table("Speedup over " + args.base, "speedup", others, agg=geomean, aggname="geomean")
    table("Prefetch accuracy", "accuracy", others, pct=True, agg=mean, aggname="mean")
    table("Prefetch coverage", "coverage", others, pct=True, agg=mean, aggname="mean")
    for l in LEVELS:
        table(f"{l} demand MPKI", f"{l}_mpki", configs, agg=mean, aggname="mean")
    table("DRAM traffic (normalized to " + args.base + ")", "dram_traffic_norm", others, agg=geomean, aggname="geomean")
    (root / "summary.md").write_text("\n".join(md))

    # ---- plots ----
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        from matplotlib.ticker import PercentFormatter
    except ImportError:
        print("matplotlib not installed: wrote CSV/markdown only (pip install --user matplotlib)")
        return

    palette = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4", "#008300", "#6250d6", "#e34948"]
    base_gray = "#8a8984"
    color = {c: palette[i % len(palette)] for i, c in enumerate(others)}
    color[args.base] = base_gray
    ink, ink2, grid = "#0b0b0b", "#52514e", "#e4e3df"
    plt.rcParams.update({
        "font.size": 12, "axes.edgecolor": ink2, "axes.labelcolor": ink, "xtick.color": ink2,
        "ytick.color": ink2, "axes.spines.top": False, "axes.spines.right": False,
        "axes.grid": True, "axes.grid.axis": "y", "grid.color": grid, "grid.linewidth": 0.8,
        "axes.axisbelow": True, "legend.frameon": False, "savefig.dpi": 200,
        "figure.facecolor": "white", "axes.titleweight": "bold", "axes.titlesize": 15,
        "axes.titlelocation": "left",
    })
    outdir = root / "plots"
    outdir.mkdir(exist_ok=True)

    def bars(metric, cs, title, ylabel, fname, agg=None, aggname="", ref=None, pct=False, log=False):
        labels = traces + ([aggname] if agg else [])
        n = len(cs)
        width = min(0.8 / n, 0.35)
        fig, ax = plt.subplots(figsize=(13.33, 5.6))
        for i, c in enumerate(cs):
            vals = col(metric, c) + ([agg(col(metric, c))] if agg else [])
            xs = [x + (i - (n - 1) / 2) * width for x in range(len(labels))]
            ax.bar(xs, [0 if math.isnan(v) else v for v in vals], width * 0.92, label=c, color=color[c])
        if ref is not None:
            ax.axhline(ref, color=ink, linewidth=1)
        if agg:
            ax.axvline(len(traces) - 0.5, color=ink2, linewidth=0.8, linestyle=":")
        ax.set_xticks(range(len(labels)))
        ax.set_xticklabels(labels, rotation=35, ha="right")
        if agg:
            ax.get_xticklabels()[-1].set_fontweight("bold")
        ax.set_ylabel(ylabel)
        ax.set_title(title)
        if pct:
            ax.yaxis.set_major_formatter(PercentFormatter(1.0))
        if log:
            ax.set_yscale("log")
        ax.set_xlim(-0.6, len(labels) - 0.4)
        ax.legend(ncol=n, loc="upper right", bbox_to_anchor=(1, 1.12))
        fig.tight_layout()
        for ext in ("png", "pdf"):
            fig.savefig(outdir / f"{fname}.{ext}")
        plt.close(fig)

    bars("speedup", others, f"Speedup over {args.base}", "IPC / baseline IPC", "speedup",
         agg=geomean, aggname="geomean", ref=1.0)
    bars("accuracy", others, "Prefetch accuracy", "useful / issued", "accuracy",
         agg=mean, aggname="mean", pct=True)
    bars("coverage", others, "Prefetch coverage", "demand misses removed", "coverage",
         agg=mean, aggname="mean", pct=True, ref=0)
    for l in LEVELS:
        vals = [v for c in configs for v in col(f"{l}_mpki", c) if not math.isnan(v) and v > 0]
        spread = (max(vals) / min(vals)) if vals else 1
        bars(f"{l}_mpki", configs, f"{l} demand MPKI", "misses per 1000 instructions"
             + (" (log scale)" if spread > 100 else ""), f"mpki_{l}", log=spread > 100)
    bars("dram_traffic_norm", others, f"DRAM traffic relative to {args.base}", "DRAM requests / baseline",
         "dram_traffic", agg=geomean, aggname="geomean", ref=1.0)

    # accuracy vs coverage: one panel per prefetcher, each point a trace
    fig, axes = plt.subplots(1, len(others), figsize=(6.4 * len(others), 5.6), squeeze=False)
    for ax, c in zip(axes[0], others):
        acc, cov = col("accuracy", c), col("coverage", c)
        pts = [(a, v, t) for a, v, t in zip(acc, cov, traces) if not (math.isnan(a) or math.isnan(v))]
        ax.scatter([p[1] for p in pts], [p[0] for p in pts], s=60, color=color[c],
                   edgecolor="white", linewidth=2, zorder=3)
        for a, v, t in pts:
            ax.annotate(t, (v, a), textcoords="offset points", xytext=(6, 4), fontsize=9, color=ink2)
        ax.set_xlabel("coverage")
        ax.set_ylabel("accuracy")
        ax.xaxis.set_major_formatter(PercentFormatter(1.0))
        ax.yaxis.set_major_formatter(PercentFormatter(1.0))
        ax.set_ylim(-0.03, 1.05)
        lo = min([0] + [p[1] for p in pts])
        ax.set_xlim(lo - 0.05, 1.05)
        ax.axvline(0, color=ink2, linewidth=0.8)
        ax.grid(True, axis="both")
        ax.set_title(f"{c}: accuracy vs coverage")
    fig.tight_layout()
    for ext in ("png", "pdf"):
        fig.savefig(outdir / f"accuracy_vs_coverage.{ext}")
    plt.close(fig)

    print(f"{len(traces)} traces x {len(configs)} configs")
    print(f"wrote {root/'summary.csv'}, {root/'summary.md'} and plots in {outdir}/")
    for c in others:
        print(f"  {c}: geomean speedup {geomean(col('speedup', c)):.3f}, "
              f"mean accuracy {100*mean(col('accuracy', c)):.1f}%, mean coverage {100*mean(col('coverage', c)):.1f}%")


if __name__ == "__main__":
    main()
