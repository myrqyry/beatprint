#!/usr/bin/env bash
# Controlled local diagnostics; no live OBS config, input, or session access.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
build=$(realpath "${1:-$root/build/obs}")
out=${2:-"$build/benchmark-$(date +%Y%m%d-%H%M%S)"}
mkdir -- "$out"
out=$(realpath "$out")
for binary in jkps-capture-test jkps-render-perf-test jkps-obs-test jkps-overlay.so; do
  test -f "$build/obs/$binary" || { echo "Missing built artifact: $binary" >&2; exit 1; }
done
command -v xvfb-run >/dev/null
unset JKPS_ASYNC_OVERLAY JKPS_ASYNC_COMPANION JKPS_DISABLE_TEXT_CACHE JKPS_RENDER_PROFILE JKPS_DEADLINE_RASTER
export JKPS_BENCH_ISOLATED=1 LIBGL_ALWAYS_SOFTWARE=1
{
  date -Iseconds
  git -C "$root" rev-parse HEAD
  git -C "$root" status --short
  sha256sum "$build/obs/jkps-overlay.so"
  uname -sr
  lscpu | grep -E 'Model name|^CPU\(s\):'
  free -h
} > "$out/environment.log"
"$build/obs/jkps-render-perf-test" > "$out/text-cache.log" 2>&1
xvfb-run -a "$build/obs/jkps-capture-test" --benchmark-capture > "$out/capture.log" 2>&1
for mode in profile profile-async-overlay bench-single bench-async bench-four bench-async-four bench-linked bench-cold-sync bench-cold; do
  echo "Running $mode"
  xvfb-run -a "$build/obs/jkps-obs-test" "$build/obs/jkps-overlay.so" "$root/obs" "--$mode" > "$out/$mode.log" 2>&1
done
{
  cat "$out/text-cache.log"
  grep '^CAPTURE ' "$out/capture.log"
  grep -hE '^BENCH |^COLD |Transition not observed' "$out"/bench-*.log
} | tee "$out/summary.txt"
echo "Logs: $out"
