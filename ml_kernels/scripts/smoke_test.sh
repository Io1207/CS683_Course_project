#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

fail=0
for b in bin/*; do
  for sym in roi_begin roi_end; do
    nm "$b" | grep -qE "[ _]${sym}\$" || { echo "MISSING symbol $sym in $b"; fail=1; }
  done
done

run() { echo "+ $*"; "$@" || { echo "FAILED: $*"; fail=1; }; }
run bin/stream --mode=relu --n=4096 --reps=2
run bin/stream --mode=adam --n=4096 --reps=2
for m in ijk ikj tiled bt; do run bin/gemm --mode=$m --n=64 --tile=16; done
run bin/conv2d --mode=direct --c=4 --k=4 --h=16
run bin/conv2d --mode=im2col --c=4 --k=4 --h=16
run bin/norm --mode=softmax --rows=8 --cols=256
run bin/norm --mode=layernorm --rows=8 --cols=256
run bin/attention --L=64 --heads=2 --d=16
run bin/embedding --rows=1024 --dim=16 --batch=64 --pool=8
run bin/embedding --rows=1024 --dim=16 --batch=64 --pool=8 --dist=zipf --sorted=1
for g in random powerlaw banded; do run bin/spmm --graph=$g --V=1024 --deg=4 --F=8; done
run bin/stride_probe --stride=4096 --streams=4 --accesses=256
run bin/training_step --batch=32 --in=16 --out=32 --rows=1024 --pool=4 --steps=2

[ $fail -eq 0 ] && echo "ALL OK" || { echo "SOME CHECKS FAILED"; exit 1; }
