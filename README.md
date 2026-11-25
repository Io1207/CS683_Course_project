# RASP: Run-Aware Stride Prefetcher, with ablation switches

RASP is a ChampSim L1D prefetcher that targets the checkpoint-1 failures. It has four optional
ideas you can switch on or off **at run time**, plus an SPP variant that takes RASP's hints. One
binary per memory system covers every ablation.

## What's in it

**RASP core** (always on, at L1D):
- Strides are learned per IP on virtual addresses and cross pages
- Each IP's accesses are split into runs. RASP learns the run length (lookahead stops at the
  run's end) and the outer stride between run starts (whole future runs are prefetched only once
  that stride repeats)
- Runs of 8 strides or fewer get no inner prefetching
- Run tracking tolerates reordered loads (lattice + window)

**Ablation switches** (`RASP_FEATURES`, comma list):

| switch | idea | what it does |
|---|---|---|
| `tlb` | 1 | A RASP instance on the **STLB** prefetches translations along the stride. It needs STLB `pq_size: 8` and `prefetch_as_load: true`, because the page walker only serves its read queue (without that, ChampSim deadlocks) |
| `fill2` | 2 | Two-level fill. Prefetches within 4 strides (and the next run) go into L1D; up to 2× further go only into L2; far blocks are re-requested into L1D once they get near |
| `hint` | 3 | Run-end hints for **`spp_hint`** at L2. Demand misses look the hint up by (cpu, IP) in a shared table; RASP's own prefetches carry the hint in their metadata. SPP drops lookahead candidates past the run end and skips GHR page-crossing bootstraps when the run ends inside the page |
| `late` | 4 | Per-IP distance feedback. A demand access that hits an in-flight prefetch (late) adds +4 to the distance. A prefetched block evicted unused (early) subtracts 4. Adjustments happen every 32 events, within [−16, +32] |

Other switches: `RASP_L1=0` turns the L1D instance off, `SPP=0` turns spp_hint off, and
`SPP_HINTS=0` makes spp_hint ignore hints.

**Idea 5 (contention)** is a choice of build: `champsim_abl_lowbw` (DRAM `data_rate` / 2; ¼
deadlocked upstream ChampSim for base/SPP) and `champsim_abl_4c` (4 cores sharing LLC and DRAM).
**Idea 1's diagnostic** is `champsim_abl_hp`: 2 MiB pages with a 3-level page table.

**spp_hint** is spp_dev plus my own fixes for the two crashes on your caveats slide (accuracy
clamped to 100, a GHR victim always found, bounded lookahead with larger queues), plus hint
support. `patches/spp_dev_to_spp_hint.diff` shows the exact changes, if you'd rather port the
hint part into your own patched SPP. `champsim_spp_orig` is your own `spp_dev` at L2, for
checking against checkpoint 1.

## Running it

```bash
tar xzf rasp_pkg.tar.gz && cd rasp_pkg
scripts/build.sh ~/ChampSim

scripts/run_ablation.sh ~/ChampSim ~/traces 16
python3 scripts/summarize.py results_abl --order variants.txt --csv abl.csv

scripts/run_ablation.sh ~/ChampSim ~/traces 16 '^(base|spp|rasp|rasp\+fill2|full)$'
BIN=abl_lowbw scripts/run_ablation.sh ~/ChampSim ~/traces 16 '^(base|spp|rasp|rasp_spp|full)$'
BIN=abl_4c CORES=4 scripts/run_ablation.sh ~/ChampSim ~/traces 4 '^(base|spp|rasp|full)$'
BIN=abl_hp TRACES="gemm_ijk_n512 gemm_ijk_n2048" scripts/run_ablation.sh ~/ChampSim ~/traces 4 '^(base|rasp|rasp\+all)$'
```

Each run prints `RASP[cpu0_L1D] ... late/timely/early_evict/l2_only/upgrades/hints` and
`SPP_HINT[cpu0_L2C] ... hint_dropped`. The results from each trace's run are in results_abl