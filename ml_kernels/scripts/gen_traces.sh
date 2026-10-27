#!/usr/bin/env bash
set -uo pipefail
cd "$(dirname "$0")/.."

JOBS="${1:-4}"
TRACE_LEN="${TRACE_LEN:-40000000}"    # 40M: 10M warmup + 30M sim
OUT="${OUT:-traces}"
mkdir -p "$OUT" logs

# name | command (relative to ml_kernels/).  R = effectively-infinite reps.
R=1000000
TRACES=$(cat <<EOF
stream_relu_8M|bin/stream --mode=relu --n=1048576 --reps=$R
gemm_ijk_n512|bin/gemm --mode=ijk --n=512 --reps=$R
gemm_ijk_n2048|bin/gemm --mode=ijk --n=2048 --reps=$R
gemm_ikj_n1024|bin/gemm --mode=ikj --n=1024 --reps=$R
gemm_tiled_n1024_t16|bin/gemm --mode=tiled --n=1024 --tile=16 --reps=$R
conv_direct_c256|bin/conv2d --mode=direct --c=256 --k=64 --h=56 --reps=$R
softmax_c512K|bin/norm --mode=softmax --rows=32 --cols=524288 --reps=$R
attn_h16|bin/attention --L=512 --heads=16 --d=64 --reps=$R
emb_uni_256K|bin/embedding --rows=1024 --dim=64 --reps=$R
emb_uni_256M|bin/embedding --rows=1048576 --dim=64 --reps=$R
emb_zipf_256M|bin/embedding --rows=1048576 --dim=64 --dist=zipf --reps=$R
spmm_random_F32|bin/spmm --graph=random --V=262144 --F=32 --reps=$R
spmm_banded_F32|bin/spmm --graph=banded --V=262144 --F=32 --reps=$R
train_uniform|bin/training_step --dist=uniform --batch=128 --out=256 --steps=16
EOF
)
# training_step pre-generates indices for every step, so --steps is finite.
# If logs/train_uniform.log shows it exited before TRACE_LEN, raise --steps.

if [ "${LIST:-0}" = 1 ]; then echo "$TRACES" | awk -F'|' '{printf "%-24s %s\n", $1, $2}'; exit 0; fi

: "${PIN_ROOT:?set PIN_ROOT}"; : "${TRACER:?set TRACER to champsim_tracer.so}"

trace_one() {
  local name="${1%%|*}" cmd="${1#*|}"
  local out="$OUT/$name.champsimtrace"
  [ -f "$out.xz" ] && { echo "skip $name (exists)"; return 0; }
  local roi=(-start_symbol roi_begin -stop_symbol roi_end)
  if [ "${SKIP_MODE:-0}" = 1 ]; then
    roi=(-s "$(./scripts/find_skip.sh $cmd)")
  fi
  echo "trace $name  ($(date +%H:%M:%S))"
  # The raw trace is 64 B/instruction, so it never goes to disk: the tracer writes into
  # a FIFO and xz compresses on the fly. Output is written as .part and renamed only on
  # success, so an interrupted run is redone rather than skipped.
  local fifo="$OUT/.$name.fifo"
  rm -f "$fifo" "$out.xz.part"; mkfifo "$fifo"
  xz -T1 -c <"$fifo" >"$out.xz.part" &
  local xzpid=$!
  "$PIN_ROOT/pin" -t "$TRACER" -o "$fifo" "${roi[@]}" -t "$TRACE_LEN" -- $cmd >"logs/$name.log" 2>&1
  local rc=$?
  wait $xzpid; local xrc=$?
  rm -f "$fifo"
  if [ $rc -eq 0 ] && [ $xrc -eq 0 ] && [ -s "$out.xz.part" ]; then
    mv "$out.xz.part" "$out.xz"
    echo "done  $name ($(du -h "$out.xz" | cut -f1), $(date +%H:%M:%S))"
  else
    echo "FAIL  $name (pin rc=$rc, xz rc=$xrc) — see logs/$name.log"
    rm -f "$out.xz.part"
  fi
}
export -f trace_one; export OUT TRACE_LEN PIN_ROOT TRACER SKIP_MODE
echo "$TRACES" | xargs -P "$JOBS" -I{} bash -c 'trace_one "$@"' _ {}
