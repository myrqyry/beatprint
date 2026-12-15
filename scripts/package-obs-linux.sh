#!/usr/bin/env bash
# Stage a Linux x86_64/X11 OBS plugin archive, without altering the installed plugin.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
build=$(realpath "${1:-$root/build/obs}")
output=$(realpath -m "${2:-$root/build/packages}")
mkdir -p "$output"
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
cmake --install "$build" --prefix "$stage"
module="$stage/jkps-overlay/bin/64bit/jkps-overlay.so"
test -f "$module"
workshop="$stage/jkps-tools/jkps-workshop"
test -x "$workshop"
if ! readelf -h "$module" | grep -q 'Advanced Micro Devices X86-64'; then
  echo "Only x86_64 Linux packages are supported by this script." >&2; exit 1
fi
if ldd "$module" "$workshop" | grep 'not found'; then
  echo "Unresolved module dependencies." >&2; exit 1
fi
cp "$root/docs/QUICKSTART.md" "$stage/QUICKSTART.md"
cp "$root/LICENSE" "$stage/LICENSE"
cp "$root/LICENSE-JKPS-MIT" "$stage/LICENSE-JKPS-MIT"
cp "$root/LICENSE-SYNAPSE-ARTWORK" "$stage/LICENSE-SYNAPSE-ARTWORK"
{
  echo "Built for Linux x86_64, X11, OBS 32 with matching Qt6/libobs."
  echo "Runtime libraries must match the build system; this is not a universal Linux binary."
  echo "Source revision: $(git -C "$root" rev-parse HEAD)"
  echo "Working tree: $(if test -z "$(git -C "$root" status --porcelain)"; then echo clean; else echo modified; fi)"
  echo "Build host: $(. /etc/os-release && echo "$PRETTY_NAME")"
  echo "Workshop SHA256: $(sha256sum "$workshop" | cut -d' ' -f1)"
  echo "Module SHA256: $(sha256sum "$module" | cut -d' ' -f1)"
  echo
  ldd "$module" "$workshop" | sed -E 's/ \(0x[0-9a-f]+\)//'
} > "$stage/COMPATIBILITY.txt"
name="jkps-obs-linux-x86_64-$(git -C "$root" rev-parse --short HEAD).tar.gz"
tar -C "$stage" -czf "$output/$name.tmp" jkps-overlay jkps-tools QUICKSTART.md LICENSE LICENSE-JKPS-MIT LICENSE-SYNAPSE-ARTWORK COMPATIBILITY.txt
mv -f "$output/$name.tmp" "$output/$name"
(cd "$output" && sha256sum "$name" > "$name.sha256")
printf '%s\n' "$output/$name" "$output/$name.sha256"
