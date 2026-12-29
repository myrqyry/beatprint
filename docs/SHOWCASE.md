# Refresh the Beatprint user guide

The captures in [site/screenshots](../site/screenshots/) show the native
OBS 32.2.0 interface with Colorway's Osaka Jade Perceptual theme and
Bricolage Grotesque. The scene backdrop is original illustrative art.
XTest presses on a disposable X server exercise the actual input capture;
a loopback StreamCompanion fixture publishes simulated chart data. Neither
the data nor the screenshots imply live game or hardware qualification.
The chart age of 15 ms is a **fixture assumption**, not a provider measurement.

The scene collection uses a shared four-key parent and independently placed
linked HUDs and companions. It contains disabled example scene rules.
No production OBS profile, streaming credentials, live capture or external
network traffic is used. The screen captures use real native windows.

On a Linux host with a matching OBS SDK and installed Colorway theme,
build the plugin and run the native fixture. Dependencies include
Python Pillow and websockets, Qt6 Widgets/Test, Xvfb, bubblewrap, XTest
and a normal OBS installation.

```sh
cmake -S . -B build/obs -DCMAKE_BUILD_TYPE=Release
cmake --build build/obs --target jkps-overlay
scripts/capture-showcase.sh /tmp/beatprint-showcase-new build/obs
# Review ALL captured PNGs and receipt before promotion.
python3 scripts/verify-showcase.py --promote /tmp/beatprint-showcase-new
python3 scripts/verify-showcase.py
# Optional browser qualification (requires Playwright and Chromium):
python3 scripts/verify-showcase.py --browser
```

The manifest ties every PNG to its digest, dimensions, module digest, OBS
version, exact native source content, probe and fixture. Source changes
require a new capture. Documentation-only commits do not. The Pages workflow
validates the captures and the mobile/desktop view before explicitly
deploying the static site. No executable OBS plugin is hosted by Pages.
