#!/usr/bin/env bash
set -euo pipefail
CS="$(cd "${1:?usage: build.sh /path/to/ChampSim}" && pwd)"
HERE="$(cd "$(dirname "$0")/.." && pwd)"

cp -r "$HERE/prefetcher/rasp" "$HERE/prefetcher/spp_hint" "$CS/prefetcher/"
mkdir -p "$CS/cfg_abl"
python3 - "$CS" <<'EOF'
import json, copy, sys, os
cs = sys.argv[1]
c = json.load(open(os.path.join(cs, "champsim_config.json")))
out = os.path.join(cs, "cfg_abl")

def abl(name, **mods):
    d = copy.deepcopy(c)
    d["executable_name"] = "champsim_" + name
    d["L1D"]["prefetcher"] = "rasp"
    d["L1D"]["virtual_prefetch"] = True
    d["L2C"]["prefetcher"] = "spp_hint"
    d["STLB"]["prefetcher"] = "rasp"
    d["STLB"]["pq_size"] = 8
    d["STLB"]["prefetch_as_load"] = True   # the PTW only serves its read queue
    for f in mods.get("fns", []):
        f(d)
    json.dump(d, open(os.path.join(out, name + ".json"), "w"), indent=2)

def lowbw(d): d["physical_memory"]["data_rate"] = d["physical_memory"]["data_rate"] // int(os.environ.get("LOWBW_DIV", "2"))
def four(d): d["num_cores"] = 4
def hp(d):
    d["page_size"] = 2 * 1024 * 1024
    d["virtual_memory"]["num_levels"] = 3  # 5 levels x 12 bits above 2 MiB overflows 64-bit addresses

abl("abl"); abl("abl_lowbw", fns=[lowbw]); abl("abl_4c", fns=[four]); abl("abl_hp", fns=[hp])

d = copy.deepcopy(c); d["executable_name"] = "champsim_spp_orig"; d["L2C"]["prefetcher"] = "spp_dev"
json.dump(d, open(os.path.join(out, "spp_orig.json"), "w"), indent=2)
EOF
cd "$CS"
./config.sh --join chain cfg_abl/*.json
make -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"
ls -1 bin/champsim_abl bin/champsim_abl_lowbw bin/champsim_abl_4c bin/champsim_abl_hp bin/champsim_spp_orig
