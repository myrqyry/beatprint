#!/usr/bin/env bash
# Compare both schedulers using the same built native module, no live OBS.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
build=$(realpath "${1:?build directory required}")
out=${2:-"$build/deadline-$(date +%Y%m%d-%H%M%S)"}
mkdir -- "$out"
out=$(realpath "$out")
repeats=${3:-1}
shared=${4:-0}
[[ "$shared" == 0 || "$shared" == 1 ]]
modes=(bench-async bench-cold)
if [[ "$shared" == 1 ]]; then modes+=(bench-async-eight); fi
[[ "$repeats" =~ ^[1-9][0-9]*$ ]] && ((repeats<=10))
export JKPS_BENCH_ISOLATED=1 LIBGL_ALWAYS_SOFTWARE=1
unset JKPS_ASYNC_OVERLAY JKPS_ASYNC_COMPANION JKPS_ASYNC_RENDER_DISPATCH JKPS_SHARED_RASTER_WORKERS JKPS_DEADLINE_RASTER JKPS_DISABLE_TEXT_CACHE JKPS_RENDER_PROFILE
{
  date -Iseconds
  git -C "$root" rev-parse HEAD
  git -C "$root" status --short
  sha256sum "$build/obs/jkps-overlay.so"
  uname -sr
  lscpu | grep -E 'Model name|^CPU\(s\):'
} > "$out/environment.log"
for ((i=1;i<=repeats;i++)); do
  for mode in "${modes[@]}"; do
    shared_workers=0; if [[ "$mode" == bench-async-eight ]]; then shared_workers=1; fi
    order=(0 1); if ((i%2==0)); then order=(1 0); fi
    for deadline in "${order[@]}"; do
      name="$mode-$deadline-$i"
      echo "Running $name"
      JKPS_DEADLINE_RASTER="$deadline" JKPS_SHARED_RASTER_WORKERS="$shared_workers" xvfb-run -a "$build/obs/jkps-obs-test" "$build/obs/jkps-overlay.so" "$root/obs" "--$mode" > "$out/$name.log" 2>&1
    done
  done
done
grep -hE '^BENCH |^COLD |deadline qualified_renders|worker_service count|ready_age count|pacing stale=' "$out/"*.log | tee "$out/summary.txt"
echo "Logs: $out"
