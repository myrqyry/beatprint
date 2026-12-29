#!/usr/bin/env bash
# Native screenshots, isolated X server, network namespace, temporary OBS profile.
set -euo pipefail
cd "$(dirname "$0")/.."
repo="$PWD"
out=$(realpath -m "${1:?New output directory}")
build=$(realpath "${2:?Built CMake directory}")
[[ ! -e "$out" ]]
mkdir -p "$out"
work=$(mktemp -d /tmp/beatprint-showcase.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work"/{modules,resources/jkps-overlay,resources/probe,bundled,empty,assets,shots,home/config/obs-studio/themes,home/runtime,home/data/fonts/colorway}
chmod 700 "$work/home/runtime"
cmake --build "$build" --target jkps-overlay -j2 >"$out/build.log" 2>&1
cp "$build/obs/jkps-overlay.so" "$work/modules/jkps-overlay.so"
g++ -std=c++20 -fPIC -shared -I/usr/include/obs obs/tests/showcase/probe.cpp $(pkg-config --cflags --libs Qt6Widgets Qt6Test x11 xtst) -lobs -lobs-frontend-api -o "$work/modules/probe.so"
bundled=/usr/lib/x86_64-linux-gnu/obs-plugins
for m in obs-ffmpeg obs-x264 obs-outputs rtmp-services obs-transitions image-source obs-filters text-freetype2; do cp "$bundled/$m.so" "$work/bundled/"; done
cfg="$work/home/config/obs-studio"
installed="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio"
variant=Colorway-Neumorphic-OsakaJade-Perceptual.ovt
cp "$installed/themes/Colorway.obt" "$installed/themes/Colorway-Neumorphic.obt" "$installed/themes/$variant" "$cfg/themes/"
cp -a "$installed/themes/icons" "$cfg/themes/"
cp "${XDG_DATA_HOME:-$HOME/.local/share}/fonts/colorway/BricolageGrotesqueVariable.ttf" "$work/home/data/fonts/colorway/"
theme=$(sed -n "s/^    id: '\([^']*\)';$/\1/p" "$cfg/themes/$variant")
[[ "$theme" =~ ^com\.myrqyry\.Colorway\.Neumorphic\. ]]
python3 obs/tests/showcase/fixture.py setup "$cfg" "$work/assets" "$theme"
cp obs/tests/showcase/fixture.py "$work/fixture.py"
printf 'Source revision: %s\nTheme: %s\nModule SHA256: %s\nProbe SHA256: %s\n' "$(git rev-parse HEAD)" "$theme" "$(sha256sum "$work/modules/jkps-overlay.so"|cut -d' ' -f1)" "$(sha256sum obs/tests/showcase/probe.cpp|cut -d' ' -f1)" >"$out/provenance.txt"
obs --version >>"$out/provenance.txt"
set +e
env -i PATH=/usr/bin:/bin LANG=C.UTF-8 TMPDIR="$work" HOME="$work/home" XDG_CONFIG_HOME="$work/home/config" XDG_DATA_HOME="$work/home/data" XDG_CACHE_HOME="$work/home/cache" XDG_RUNTIME_DIR="$work/home/runtime" OBS_PLUGINS_PATH="$work/modules" OBS_PLUGINS_DATA_PATH="$work/resources" BEATPRINT_SHOTS="$work/shots" QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true LP_NUM_THREADS=2 DBUS_SESSION_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" DBUS_SYSTEM_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" PULSE_SERVER="unix:$work/home/runtime/nonexistent-pulse" CUDA_VISIBLE_DEVICES="" xvfb-run -a -s '-screen 0 1600x1000x24' timeout --kill-after=5 85 bwrap --unshare-net --die-with-parent --ro-bind / / --bind "$work" "$work" --tmpfs /home --tmpfs /run/user --dev /dev --proc /proc --ro-bind "$work/bundled" "$bundled" --ro-bind "$work/empty" /usr/local/lib/obs-plugins --ro-bind "$work/assets" /mnt --chdir "$work" /usr/bin/python3 "$work/fixture.py" run /usr/bin/obs --multi --disable-shutdown-check --disable-missing-files-check --collection "Beatprint demo" --profile Untitled >"$out/obs.log" 2>&1
rc=$?
set -e
cp -a "$work/shots/." "$out/"
grep BEATPRINT_SHOWCASE "$out/obs.log" || true
echo "OBS_EXIT=$rc" >>"$out/provenance.txt"
[[ "$rc" == 0 ]] && grep -qx PASS "$out/receipt.txt"
