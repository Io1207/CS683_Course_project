#!/usr/bin/env bash
#
#   ./run_sims.sh TRACE_DIR NAME=BINARY [NAME=BINARY ...]
#
# Settings (environment variables):
#   WARMUP=10000000 warmup instructions (traces are 40M: 10M warmup + 30M sim)
#   SIM=30000000 simulated instructions
#
set -uo pipefail

if [ $# -lt 2 ]; then
  sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
  exit 1
fi

TRACE_DIR="$1"; shift
export WARMUP="${WARMUP:-10000000}"
export SIM="${SIM:-30000000}"
JOBS="${JOBS:-14}"
export OUT="${OUT:-results}"

shopt -s nullglob
TRACES=("$TRACE_DIR"/*.champsimtrace.xz "$TRACE_DIR"/*.trace.xz)
if [ ${#TRACES[@]} -eq 0 ]; then
  echo "No .champsimtrace.xz files in $TRACE_DIR" >&2; exit 1
fi

# Check binaries and work out which CLI each one speaks.
declare -a JOBLIST=()
for spec in "$@"; do
  name="${spec%%=*}"; bin="${spec#*=}"
  bin="${bin/#\~/$HOME}"
  if [ "$name" = "$spec" ] || [ -z "$name" ]; then
    echo "Bad argument '$spec' (expected NAME=BINARY)" >&2; exit 1
  fi
  if [ ! -x "$bin" ]; then
    echo "Binary for '$name' not found or not executable: $bin" >&2; exit 1
  fi
  if "$bin" --help 2>&1 | grep -q -- "--simulation-instructions"; then style=new; else style=old; fi
  echo "config $name: $bin ($style CLI)"
  mkdir -p "$OUT/$name"
  for t in "${TRACES[@]}"; do
    JOBLIST+=("$name" "$bin" "$style" "$t")
  done
done

run_one() {
  local name="$1" bin="$2" style="$3" trace="$4"
  local tname; tname="$(basename "$trace")"; tname="${tname%%.*}"
  local out="$OUT/$name/$tname.txt"
  if [ -s "$out" ] && grep -q "Region of Interest Statistics" "$out"; then
    echo "skip  $name/$tname (already done)"; return 0
  fi
  echo "start $name/$tname  ($(date +%H:%M:%S))"
  local start=$SECONDS rc
  if [ "$style" = new ]; then
    "$bin" --warmup-instructions "$WARMUP" --simulation-instructions "$SIM" \
           --hide-heartbeat "$trace" > "$out.part" 2>&1
  else
    "$bin" -warmup_instructions "$WARMUP" -simulation_instructions "$SIM" \
           -traces "$trace" > "$out.part" 2>&1
  fi
  rc=$?
  if [ $rc -eq 0 ] && grep -q "Region of Interest Statistics" "$out.part"; then
    mv "$out.part" "$out"
    echo "done  $name/$tname  ($((SECONDS - start))s, $(date +%H:%M:%S))"
  else
    echo "FAIL  $name/$tname  (exit $rc; see $out.part)"
  fi
}
export -f run_one

total=$(( ${#JOBLIST[@]} / 4 ))
echo "$total runs (${#TRACES[@]} traces x $# configs), $JOBS at a time, results in $OUT/"
printf '%s\0' "${JOBLIST[@]}" | xargs -0 -n 4 -P "$JOBS" bash -c 'run_one "$@"' _

ok=0
for spec in "$@"; do
  for t in "${TRACES[@]}"; do
    tname="$(basename "$t")"; tname="${tname%%.*}"
    [ -s "$OUT/${spec%%=*}/$tname.txt" ] && ok=$((ok + 1))
  done
done
echo "finished: $ok/$total result files in $OUT/"
[ "$ok" -lt "$total" ] && echo "Some runs failed. Re-run the same command to retry them."
exit 0
