#!/usr/bin/env bash
# Build one ChampSim binary per prefetcher, from your existing champsim_config.json
#
#   ./build_configs.sh CHAMPSIM_DIR NAME=PREFETCHER [NAME=PREFETCHER ...]
#
#   ./build_configs.sh ~/683work/ChampSim base=no ipstride=ip_stride spp=spp
#
set -euo pipefail

if [ $# -lt 2 ]; then
  sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'
  exit 1
fi

CS="${1/#\~/$HOME}"; shift
LEVEL="${LEVEL:-L1D}"
JOBS="${JOBS:-8}"
cd "$CS"

if [ ! -f config.sh ] || [ ! -f champsim_config.json ]; then
  echo "$CS has no config.sh / champsim_config.json." >&2
  if [ -f build_champsim.sh ]; then
    echo "This is the old ChampSim. Build each binary with build_champsim.sh instead" >&2
    echo "(run it with no arguments to see the argument order), then pass the" >&2
    echo "resulting bin/ files to run_sims.sh." >&2
  fi
  exit 1
fi

mkdir -p eval_configs
rm -f bin/champsim_*
CONFIGS=()
for spec in "$@"; do
  name="${spec%%=*}"; pf="${spec#*=}"
  if [ "$pf" != "no" ] && [ ! -d "prefetcher/$pf" ]; then
    echo "No prefetcher/$pf in $CS. Available: $(ls prefetcher | tr '\n' ' ')" >&2
    exit 1
  fi
  python3 - "$name" "$pf" "$LEVEL" <<'PY'
import json, sys
name, pf, level = sys.argv[1:]
cfg = json.load(open("champsim_config.json"))
cfg["executable_name"] = f"champsim_{name}"
if level not in cfg:
    sys.exit(f"champsim_config.json has no '{level}' section")
cfg[level]["prefetcher"] = pf
json.dump(cfg, open(f"eval_configs/{name}.json", "w"), indent=2)
print(f"eval_configs/{name}.json: {level} prefetcher = {pf}")
PY
  CONFIGS+=("eval_configs/$name.json")
done

./config.sh --join chain "${CONFIGS[@]}"   # chain = one binary per file (default merges them)
make -j"$JOBS"

echo
echo "Built:"
for spec in "$@"; do ls -l "bin/champsim_${spec%%=*}"; done