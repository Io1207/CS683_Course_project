#!/usr/bin/env bash
set -euo pipefail
INSCOUNT="${INSCOUNT:-$PIN_ROOT/source/tools/ManualExamples/obj-intel64/inscount0.so}"
tmp=$(mktemp)
if [ -f "$INSCOUNT" ]; then
  ROI_EXIT=1 "$PIN_ROOT/pin" -t "$INSCOUNT" -o "$tmp" -- "$@" >/dev/null 2>&1
  awk '{print $2}' "$tmp"
else
  ROI_EXIT=1 perf stat -x, -e instructions:u "$@" 2>"$tmp" >/dev/null
  cut -d, -f1 "$tmp" | tail -1
fi
rm -f "$tmp"
