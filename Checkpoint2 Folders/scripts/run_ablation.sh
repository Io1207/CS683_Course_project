#!/usr/bin/env bash
# examples:
#   scripts/run_ablation.sh ~/ChampSim ~/traces 8
#   scripts/run_ablation.sh ~/ChampSim ~/traces 8 '^(base|spp|rasp|full)$'
#   BIN=abl_lowbw scripts/run_ablation.sh ~/ChampSim ~/traces 8 '^(base|spp|rasp|full)$'
#   BIN=abl_4c CORES=4 scripts/run_ablation.sh ~/ChampSim ~/traces 4 '^(base|spp|rasp|full)$'
set -uo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
CS="$(cd "${1:?ChampSim dir}" && pwd)"
TR="$(cd "${2:?trace dir}" && pwd)"
JOBS="${3:-8}"
FILTER="${4:-.}"
BIN="${BIN:-abl}"; OUT="${OUT:-results_$BIN}"
W="${W:-10000000}"; S="${S:-30000000}"; CORES="${CORES:-1}"
mkdir -p "$OUT"

[ -x "$CS/bin/champsim_$BIN" ] || { echo "missing $CS/bin/champsim_$BIN (run scripts/build.sh)"; exit 1; }

traces=()
if [ -n "${TRACES:-}" ]; then
  for t in $TRACES; do traces+=("$(ls "$TR/$t"*.xz | head -1)"); done
else
  traces=("$TR"/*.xz)
fi

grep -v '^\s*#' "$HERE/variants.txt" | grep '|' | while IFS='|' read -r name env; do
  name=$(echo "$name" | xargs)
  echo "$name" | grep -Eq "$FILTER" || continue
  for t in "${traces[@]}"; do printf '%s\t%s\t%s\n' "$name" "$(echo "$env" | xargs)" "$t"; done
done | if [ -n "${REVERSE:-}" ]; then awk '{a[NR]=$0} END {for (i=NR; i>0; i--) print a[i]}'; else cat; fi \
  | tr '\n' '\0' | xargs -0 -P "$JOBS" -n 1 sh -c '
  name=$(printf "%s" "$0" | cut -f1); envs=$(printf "%s" "$0" | cut -f2); tr=$(printf "%s" "$0" | cut -f3)
  tn=$(basename "$tr" .xz); tn=${tn%.champsimtrace}
  out="'"$OUT"'/${name}__${tn}.txt"
  grep -qs "CPU 0 cumulative IPC" "$out" && exit 0
  set -- ; i=0; while [ $i -lt '"$CORES"' ]; do set -- "$@" "$tr"; i=$((i+1)); done
  env $envs "'"$CS"'/bin/champsim_'"$BIN"'" --warmup-instructions '"$W"' --simulation-instructions '"$S"' "$@" > "$out.part" 2>&1 \
    && mv "$out.part" "$out" && echo "done $name $tn" || echo "FAILED $name $tn (see $out.part)"'