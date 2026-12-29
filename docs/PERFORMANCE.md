# Beatprint performance qualification

## Current verification reference

The December 15, 2026 development checkpoint at 37eced4 passed all
43 named CTests in 148.17 seconds (no failures or skips) in the
existing local RelWithDebInfo build. Local SDK metadata reports
32.0.1 and the OBS executable reports 32.2.0; these are not a
fresh pinned hosted SDK build. The exact configured inventory and
two caller adapter tests passed. Native integration tests cover
X11 capture, the linked HUD, both asynchronous paths, tosu and
StreamCompanion loopback fixtures, rhythm setup and the editor.
The real installed five-file CI payload and ten-file local archive
passed file/notice byte and executable checks, including the local
archive checksum. The latter includes the standalone workshop;
the shared CI artifact does not.

Beatprint run 49472128373 passed its Linux OBS 32.2.0 job at
fd1d6e3. Results apply to the tested source revision.
The fresh local suite is a correctness regression, not a latency
benchmark, hardware qualification or live gameplay test. No
installation or live OBS changes were performed.


At the historical implementation revision `248215f` the configured Linux OBS
suite passed **43/43** in 60.66 seconds. Earlier 38-test results
below belong to their recorded revisions; the five additional
tosu transport/native tests were added later. Earlier performance
measurements likewise retain their original workload, revision and
limitations, rather than being represented as a new benchmark of the
latest build. The December 5 entries record telemetry and sixteen-panel fixture coverage at that checkpoint, not the current 28-panel inventory.


## Reproduce

Build the normal RelWithDebInfo Linux target with tests enabled, then run:

```sh
scripts/benchmark-obs-linux.sh build/obs
```

The optional second argument names a new output directory. Each run
records the tested binary hash, repository revision, host metadata,
individual logs and summary. Use a quiet host for comparable results;
do not run benchmarks in parallel with builds or regressions. The
runner uses its own Xvfb displays, software OpenGL and standalone
libobs test processes. It does not use the live OBS scene collection,
physical input or the real X server. It does not inject into games.
Timings are diagnostics, not portable pass/fail thresholds.

## December 3, 2026 baseline

Runtime revision: b6fc200. Linux Mint 22.3, Ryzen 7 7700 (16 logical
CPUs), Mesa llvmpipe, OBS 32 SDK, RelWithDebInfo. The user's desktop
was running other work; no claim of an idle dedicated benchmark host.
Raw logs: build/obs/perf-20261203 (local, ignored by Git).

### Shared capture

120 alternating synthetic XTest edges per configuration, each
configured subscriber checked for the exact new edge, no overflow.
Time from before injection through all subscribers' queue drains,
including XSync and a 250 us polling sleep when necessary.

| Subscribers | Median (us) | p95 (us) | p99 (us) | Lost |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 36.5 | 337.8 | 342.9 | 0 |
| 4 | 36.2 | 335.3 | 344.1 | 0 |
| 8 | 40.5 | 340.7 | 345.1 | 0 |

The same physical XInput2 session was verified for all subscribers.
These are synthetic event-to-queue delivery times, not physical
device latency; the polling interval influences the tail.

### Text cache and paired native renderer

CPU-only 16-lane text workload: cache off/on p50 238/116 us,
p95 359/186 us, p99 422/213 us. Pixel parity passed.
Native paired cache off/on raster p50 1.005/0.734 ms,
p95 1.443/1.057 ms. Native callback p50 1.638/1.401 ms.
The separate sync/async paired fixture measured callback p50
1.502/0.649 ms, p95 1.888/0.814 ms. Async worker age at
consumption p50/p95/p99 27/31/33 ms. Native idle/reset parity passed.

### Paced rendering and scaling

Two seconds of idle draws (120 frames), then six seconds of active
draws (360 frames), target 60 Hz. A 16-lane layout with key counts,
trails, graph, rhythm and stats, no network telemetry or artwork.
Independent overlays share capture. Linked layout has one transparent
data-only parent and four separately rendered input, stats, graph and
rhythm panels. Their pixel coverage differs from independent full
overlays. Native targets are reused; the first visual input source
is read back every frame, with other sources drawn without readback.
60 injected alternating press/release edges, spaced six frames
apart with varying injection phase. Only the first input source is
checked for visual transitions, not every replica. A missed transition
means no matching state change was observed before the next injection,
not proof of a lost raw event.

| Mode | Idle CPU % | Active CPU % | Active sampled peak RSS MiB | Draw p50 / p95 / p99 ms | Active missed frame deadlines | Visual transitions observed / expected | Readback p50 / p95 / p99 ms |
| --- | ---: | ---: | ---: | --- | ---: | --- | --- |
| Sync single | 32.5 | 41.6 | 201.4 | 1.91 / 2.45 / 7.12 | 0 | 60/60 | 24.72 / 30.71 / 31.89 |
| Async single | 32.3 | 46.3 | 206.7 | 1.48 / 1.73 / 2.20 | 0 | 58/60 | 35.94 / 42.39 / 59.29 |
| Sync four | 116.7 | 132.3 | 222.5 | 5.40 / 6.45 / 7.97 | 0 | 60/60 | 17.03 / 28.71 / 29.49 |
| Async four | 113.0 | 144.5 | 244.9 | 3.86 / 5.57 / 12.08 | 2 | 60/60 | 40.65 / 47.60 / 71.88 |
| Parent + four HUDs | 29.8 | 33.5 | 198.0 | 1.44 / 1.97 / 7.46 | 1 | 60/60 | 24.00 / 30.51 / 40.87 |

CPU is whole benchmark process CPU time divided by wall time (100%
equals one logical core); excludes the separate X server and includes
libobs, llvmpipe, graphics driver, target draw and readback overhead.
RSS is sampled whole-process resident memory, not plugin allocation
or VRAM. Draw includes CPU elapsed time for all target draws and
one readback; missed deadline means completion after the next
scheduled frame. Input-to-readback is elapsed until the first
matching keycap pixel is read back, not monitor presentation,
game hit timing, or input-to-photon latency. Quantiles exclude
missed transitions, which are disclosed separately.

The initial async single run aborted on an unobserved transition;
the revised diagnostic counted and reported all misses rather than
aborting. The repeated single async run missed the first press and
following release. A separate cold-start probe used 300 ms between
transitions: the first press after idle was 87.3 ms async versus
20.0 ms sync; both observed all seven transitions in that probe.
The first-transition issue is not yet root-caused. Do not infer
that async reliably reduces latency or CPU consumption. It remains
experimental and opt-in; synchronous remains the default. Linked
panels appear promising but the visible pixel workloads differ.

### Runner repeat

A complete second run using the checked-in runner reproduced
the two missed initial visual transitions in single async mode.
Capture p99 was 345/351/348 us for 1/4/8 subscribers, no losses;
the eight-subscriber median moved to 330 us, demonstrating the
effect of polling/scheduling on measured latency. Active CPU
percent was 43.1/47.2/130.0/141.1/33.5 in the table's mode order.
The second cold-start first press was 19.9 ms sync and 102.7 ms
async. The full runner completed; logs and environment metadata
are in build/obs/perf-runner-20261203. All five focused regression
tests passed. No production source or installed module changed.

### Qualification still needed

Real gameplay on hardware OpenGL, native Wayland/evdev physical
keyboard and mouse events, physical controller and tablet hotplug,
GPU execution/VRAM measurements, OBS compositor/encoder contention,
and actual input-to-photon latency. A controlled physical-input
and display measurement requires hardware instrumentation. This
benchmark does not claim zero impact on osu! gameplay.

### December 3 — bounded asynchronous pixel-buffer reuse

Following a review of Hammer's resource reuse approach, independently
implemented a CPU buffer recycler in the existing shared raster mailbox.
No external engine, Vulkan dependency, renderer rewrite, or copied code.
The actual Companion raster worker test renders 60 consecutive
360×320 BGRA frames after warmup and checks that every returned output
uses the original allocation (460,800 bytes). Existing reference
pixel parity and generation retirement tests remain in place.
Mailbox regression covers ownership while a newer frame is rendered,
recycling after release, stale generation rejection, and the 16 MiB
retained-capacity bound. These are deterministic allocation/lifetime
checks, not a throughput or latency benchmark. The async path remains
opt-in; the default synchronous renderer is unchanged.

The focused native worker/ownership regression and all 38 configured
CTest cases passed at the recycler checkpoint. No new renderer backend
or change to the default sync policy is included. See the
[asynchronous rendering guide](../README.md#experimental-asynchronous-rendering)
for enabling the experimental workers and their memory/lifetime bounds.
The earlier cold-start and gameplay-latency limitations still apply.


### December 4 — direct-buffer asynchronous raster

Both async painters now wrap the mailbox's leased output vector with
a temporary Cairo ARGB32 image surface. The worker-owned layout cache
survives same-size frames; the surface and all contexts retire before
publication. This removes the intermediate full-frame CPU copy and
persistent private image surface. The 16 MiB output limit and existing
generation/ownership rules remain unchanged.

The direct-buffer regression checks pointer identity, exact pixel
parity, retained cache hits, resize, disabling the cache and invalid
dimensions. Vector initialization and the OBS texture upload remain.
No new throughput or cold-start measurements are implied by these
checks. Async remains opt-in.

Qualification on the local Linux build: 37/38 CTest cases passed,
including both native asynchronous OBS paths and the direct-buffer
regression. The Qt editor smoke test timed out at 30 seconds both
in the full suite and in isolation. The older December 3 staged
module (distinct SHA-256, exact source revision not established)
also timed out at 35 seconds at the same last reported source
creation stage. This is evidence of a pre-existing/environmental
test problem, not conclusive root cause or a clean full-suite pass.
No test was disabled or timeout increased.


### December 4 — font-map qualification and isolated editor fixture

Pango 1.52.1 was observed locally. The documented default PangoCairo
font map is thread-local since 1.32.6, not process-global
(https://docs.gtk.org/PangoCairo/type_func.FontMap.get_default.html).
The render regression now checks three simultaneously live distinct
maps and exact concurrent cached/uncached output, including rotated
text. No extra per-worker map is allocated. This is not a sanitizer
qualification or proof that all library internals are race-free.

Two debugger interruptions of the editor fixture caught filesystem
access during the hang, with the second tracing Qt's icon lookup from
QFileSystemModel. The host has 1.3 GiB of system icon themes. The test
now starts file pickers in its temporary fixture directory and uses
only temporary icon search paths. The actual editor test passed in
6.79 seconds with its original timeout and all assertions intact.
Production Qt theme behavior is unchanged. The combined isolation
fix is verified; the individual contribution of each setting was
not measured.

The full configured suite then passed 38/38 (51.95 seconds,
editor 6.82 seconds). The physical key alias regressions and concurrent
raster regression are included in that run.

### December 4 — cold-start remeasurement after direct-buffer raster

Revision a819aba; isolated Xvfb/llvmpipe, same 60 Hz cold fixture,
one source, seven transitions 300 ms apart. Sequential sync and async
runs, not a quiet dedicated host. Raw logs and binary hash are in
build/obs/cold-direct-buffer-20261204 (local, ignored).

| Mode | First press readback | Active readback p50 | Active CPU | Observed transitions | Watchdog |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sync | 21.05 ms | 13.16 ms | 44.34% | 7/7 | 0 |
| Async | 104.60 ms | 22.28 ms | 46.78% | 7/7 | 1 |

Direct-buffer rendering did not eliminate the cold-start delay.
Uploaded worker paints had p50 0.757 ms and p99 7.765 ms (50 samples);
discarded or unfinished jobs are not represented in these percentiles.
The watchdog fired once. This does not establish font loading as the
cause: instrument worker startup, first-job queue delay and first paint
including discarded work, then qualify a warm-up protocol before
relaxing any freshness limit. Keep synchronous default.

### December 4 — all-attempt mailbox diagnostics

The opt-in profiler now measures thread launch to painter construction,
enqueue to actual paint start (including startup on the first job),
and every attempted paint, including failed and retired work.
It keeps bounded samples and reports pending replacement/retirement,
publication, consumption and completed-frame replacement/retirement
counts. No diagnostic sample arrays or additional clock reads are
used when mailbox profiling is disabled. The original uploaded-frame
timings remain separate. No scheduling policy or timeout was changed.

Three sequential isolated cold runs, same fixture as above, with
instrumented build based on 528de68. Logs and binary hash in
build/obs/cold-mailbox-metrics-20261204 (local, ignored).

| Run | Startup | First queue | First paint | Median all paints | First press readback | Retired / watchdog |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1.003 ms | 1.037 ms | 241.314 ms | 1.064 ms | 110.686 ms | 1 / 1 |
| 2 | 0.075 ms | 0.097 ms | 112.881 ms | 0.798 ms | 104.774 ms | 1 / 1 |
| 3 | 0.070 ms | 0.091 ms | 108.014 ms | 0.777 ms | 104.568 ms | 1 / 1 |

All runs observed 7/7 transitions; the first paint finished after
retirement. Startup is included in queue time, not additive. First
paint includes the actual painter call (surface allocation, Cairo,
Pango/text and other render work); no attribution to a particular
library substage is established. The previously reported upload-only
paint quantiles missed this expensive work. Keep the 80 ms freshness
limit and synchronous default; the next experiment should qualify
off-callback prewarming without publishing stale results. The host
was not dedicated to benchmarks; these are not gameplay guarantees.

The gated mailbox regression accounts for retired first paint,
pending replacement and invalidation, publication and consumption,
and opt-in behavior. It passed 20 consecutive repetitions.

Full native regression: 38/38 passed in 49.85 seconds.

### December 4 — generation-safe async painter prewarming

After the first synchronous upload, an eligible visible video tick
submits a current detached snapshot to the actual worker painter.
The mailbox never publishes preparation pixels. It retains bounded
storage and worker-owned caches only for successful current-generation
preparation, then marks the worker ready. The render callback stays
synchronous until ready; failures remain synchronous. Retirement
invalidates incomplete preparation, and a successfully warmed painter
survives generation retirement (spare capacity is released). The
normal freshness budget remains 80 ms. No synchronous-default change.

Three sequential isolated cold runs, instrumented build based on
fe4b0e1. Logs and hash in build/obs/cold-prewarm-20261204 (ignored).

| Run | Preparation paint | First press readback | Active readback median | Active CPU | Missed deadlines | Watchdog |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 350.65 ms | 41.26 ms | 41.26 ms | 44.21% | 4 | 0 |
| 2 | 189.87 ms | 39.21 ms | 39.21 ms | 47.09% | 4 | 0 |
| 3 | 183.57 ms | 36.13 ms | 38.65 ms | 45.45% | 0 | 0 |

All observed 7/7 transitions, one successful warmup, no failed or
retired paints and no stale-frame rejection. Median first-press
readback was 39.21 ms versus 104.77 ms in the preceding three runs
(62.6% lower). The benchmark includes two seconds of idle rendering
before the first press; this measures preparation before activity,
not an instant press at source creation. The expensive first paint
still occurs and competes for CPU; the host is not dedicated and the
runs are sequential, not a controlled hardware/gameplay comparison.
Do not infer steady-state latency improvement: active readback
medians vary and two new runs missed four render deadlines each.

Gated regressions verify retired warmups cannot signal readiness,
warmup pixels are never delivered, failed warmups reject live
submission, and buffer reuse and counters remain bounded. Native
Overlay and Companion fixtures require successful actual preparation
and uploaded production frames; the overlay fixture still forces
stale-frame/watchdog fallback and tests current input during cooldown.

Full configured native regression: 38/38 passed in 49.78 seconds.

### December 4 — bounded tablet drain and recovery

Tablet reads retain the 2048-event budget but now request an
immediate shared capture pass after exhaustion, while libevdev has
queued events, or while synchronization is incomplete. EINTR no
longer disconnects the device. During synchronization the last
complete report is retained until a current-device-state seed is
available; fresh normal reports then resume. A fatal read clears
device state, requests identity re-resolution and applies retry
backoff to the old session. No device permission or driver changes.

Synthetic libevdev-status fixtures cover interrupted reads, a report
split across the batch budget, a synchronization sequence spanning
the budget, reseed followed by fresh events, fatal disconnect and
idle polling. Native build and all four focused capture/device tests
passed; full configured CTest suite passed 38/38 in 49.42 seconds.
These tests exercise the actual drain policy but do not emulate a
physical tablet, quantify the latency reduction, or establish native
Wayland/OTD behavior.

### December 4 — tablet-aware Companion qualification

Pose regressions cover left/right aiming, independent tapping,
crop and rotation, pressure, proximity exit and idle sleep.
The real asynchronous Cairo renderer matches synchronous pixels
for synthetic moving, rotated and released pen poses. The native
OBS fixtures exercise handedness and the unavailable-device deck,
as well as property visibility for independent and linked input.
Full configured suite: 38/38 passed in 51.06 seconds. Physical
tablet-to-texture delivery and actual gameplay cost are not measured.

### December 4 — X11 mouse aiming qualification

One opt-in shared pointer sampler queries default-root coordinates,
current root geometry and primary button state at a nominal 16 ms
interval. It retains only the latest sample; pointer-only subscribers
do not subscribe to raw keys. Mouse-only feed updates do not invalidate
the parent overlay raster or HUD. Deterministic tests cover idle,
held/released buttons, invalid samples and visual invalidation.
Isolated X11 capture fixtures verify shared samples, opt-in isolation
and retirement. Native OBS readback verifies independent and linked
cursor-to-texture movement and no independent fallback for a parent
without mouse sharing. Synthetic mouse poses match synchronous and
asynchronous raster bytes. Full configured native suite: 38/38
passed in 50.58 seconds. Actual gameplay overhead, multi-screen
behavior beyond the default X11 root, short sampled clicks and
native Wayland aiming are not qualified.

### December 4 — Companion individual fingers and expression

Optional presentation settings assign up to four digits per tapping
hand and scale facial/body expression from current pose energy.
Deterministic pose tests cover chord targets, held-vs-released
priority, duplicate assignments, reserved aiming hand and sleep.
Real worker/reference raster comparisons verify byte parity and
visible changes from both options. Native OBS isolated X11 tests
exercise a held chord, source settings and texture readback; editor
tests exercise property visibility. Full configured native suite:
38/38 passed in 51.37 seconds. No gameplay cost measurement or
physical fingering inference; expression is not a game judgment.

### December 4 — visual finger assignment

The independent Companion layout editor supports per-lane finger
selection and undo/redo, retaining assignments with surviving lanes
on removal. The linked Companion uses the parent grid in read-only
mode and commits only the child's mapping. Native Qt modal tests
verify cancellation, undo/redo, removal, linked parent isolation
and concurrent parent layout changes rejecting stale commits.
Full configured native suite: 38/38 passed in 52.02 seconds.
Mappings remain positional across later external parent edits.

### December 4 — telemetry-driven Companion reactions

Documented tosu v2 hit counters and StreamCompanion miss,
sliderBreaks and isBreakTime tokens feed a bounded per-source
reaction tracker. Tests cover milestone crossing, duplicate
observations, misses, slider breaks, break periods, results,
rewinds, epoch change and expiry. Loopback HTTP tests verify
continuity after a data gap; WebSocket fixtures verify subscription
and delta retention. Native OBS readback exercises linked and
independent milestone/miss/results reactions and disable/relink
retirement. All five reaction types match synchronous/worker
raster pixels. Full configured native suite: 38/38 passed in
52.42 seconds. Real game/provider timing, hit-level completeness
and successful-clear discrimination remain unqualified.

Provider schema references:
- https://github.com/tosuapp/tosu/wiki/v2-websocket-api-response
- https://piotrekol.github.io/StreamCompanion/development/SC/api.html

### December 4 — Workshop animation preview and visual review

Fresh native OBS frames of all seven presets, three deterministic
seeds and a custom recipe were exported and inspected. The dark
coat contour, fox tail, axolotl gill/fin silhouette and robot
chassis were refined; the shared head highlight was softened.
The Workshop's 14-mode preview covers articulated fingers,
interactive mouse/tablet aiming and all five reaction types.
Qt modal regression tests exercise the new modes and local pointer
interaction; source cancel/apply semantics remain intact. A
custom robot paw-color raster regression protects recipe tinting.
The visual review is subjective, not a measured gameplay
performance improvement. No recipe schema or seed mapping change.

Final qualification: 38/38 configured tests passed in 53.34 seconds.

### December 4 — species secondary animation

Pure motion tests cover all seven species, bounded idle/sleep motion,
active-input attenuation, reaction selection and expiry. The actual
Cairo worker and synchronous renderer agree byte-for-byte for each
species' sampled idle, sleep, smile and surprise frames. All 38
configured tests passed in 52.77 seconds. Existing render cadence
and capture paths are unchanged; incremental rendering cost has not
been measured in live gameplay.


### December 4 — adaptive Companion cadence

The new `--bench-companion-idle` native fixture uses a single
360x320 independent synchronous Companion in isolated Xvfb with
software GL. It samples 120 frames at approximately 60 Hz in each
awake/sleep phase, waits for the 12-second sleep threshold, and
injects press/release on the isolated X server. Fresh baseline
(1b19f58) and changed-build runs were sequential, one each.

| Metric | Before | After |
|---|---:|---:|
| Awake changed frames / 120 | 17 | 17 |
| Asleep changed frames / 120 | 17 | 7 |
| Press readback from sleep, ms | 17.60 | 17.43 |
| Release color-threshold readback, ms | 114.72 | 117.27 |
| Total raster redraws | 40 | 30 |
| Texture reuse callbacks | 229 | 239 |
| Sleep-phase process CPU, % of one core | 16.02 | 16.16 |

Sleeping visual updates fell 58.8%; total raster redraws in this
specific fixture fell 25%. Release readback includes existing key
color fade, not raw capture latency. Overall CPU includes software
rendering and readback; no measurable CPU saving was established.
No live gameplay or hardware-GPU latency claim follows from this
single pair. Raw logs: build/obs/idle-cadence-20261204/.
Unit regressions cover transitions, sleep disable, held keys,
pointer wake, persistent break periods, transient reactions and
linked visual feed changes (including same-timestamp lane changes).

Full configured suite: 38/38 passed in 53.82 seconds.


### December 4 — settled Companion keycap raster cache

`JKPS_BENCH_DECK=1 build/obs/obs/jkps-companion-raster-test` runs
the existing pixel-parity tests plus a warmed CPU raster comparison.
Three sequential runs, each with 30 warmup frames per mode and
400 timed frames per mode and lane count; cached/direct order
alternates. Same 360x320 Cairo target, normal text cache enabled,
same procedural character, one lane alternates held/idle, other
lanes settled. No OBS GPU upload, capture or readback in this
measurement. Median of the three run medians, microseconds:

| Lanes | Direct | Cached | Reduction |
|---:|---:|---:|---:|
| 2 | 533.4 | 513.0 | 3.8% |
| 4 | 571.3 | 529.8 | 7.3% |
| 16 | 693.4 | 490.8 | 29.2% |
| 32 | 770.9 | 499.5 | 35.2% |

All runs built one image per configuration. Raw logs:
build/obs/deck-cache-20261204/. The warmed 2-key benefit is small;
cold build cost, end-to-end latency, GPU contention and live
gameplay CPU are not established by this test. Each painter can
retain up to 1.76 MiB of pixel storage; an asynchronous Companion
can have both a sync and worker cache. Tests compare actual cached
and direct pixels across size, label/font/geometry changes, deck
types, pressure and active/fading lanes. Native async Companion
fixture asserts cache hits in the synchronous and uploaded worker
paths. `JKPS_DISABLE_DECK_CACHE=1` bypasses at source creation.

Full configured suite: 38/38 passed in 54.44 seconds.


### December 4 — indexed text layout cache

Run `JKPS_BENCH_TEXT_LOOKUP=1 build/obs/obs/jkps-render-perf-test`
to measure full TextCache::get hits (including environment checks).
Each working-set size uses 100 batches of 4096 lookups with a
deterministic permutation, all keys preloaded. Three sequential
baseline and final runs; medians of the run medians:

| Cached entries | Linear (ns) | Hybrid indexed (ns) | Reduction |
|---:|---:|---:|---:|
| 4 | 42.49 | 43.86 | -3.2% |
| 16 | 55.25 | 55.96 | -1.3% |
| 64 | 149.71 | 53.49 | 64.3% |
| 128 | 217.96 | 58.27 | 73.3% |

The existing 16-lane cached CPU raster fixture median decreased
from 122.637 to 116.216 us (5.2%). Wolfram verified the arithmetic.
Small working-set differences are minor; no statistical significance
claim follows from three sequential runs. Raw logs:
build/obs/text-index-20261204/{before,after,final}-*.log.
The intermediate eight-entry threshold was superseded by a
16-entry threshold and node recycling. The full cache preserves
LRU order and key/environment invalidation; tests exercise caller
string lifetime, all key fields, 1024 repeated replacements,
concurrent painters and exact reference pixels. Container nodes
are recycled at capacity; Pango layout and string allocations remain.
No gameplay or GPU latency measurement.

Full configured suite: 38/38 passed in 54.44 seconds.


### December 4 — immutable HUD projections and bounded scratch

Native `jkps-linked-hud` profiling counted 31 parent publications
and 374 shared panel projections across its twelve valid panel
types (plus an invalid-link fixture). Each shared projection
retains the detached parent model and SVG vector instead of
deep-copying them. For that observed sequence the prior code
would have copied the model another 374 times; this is an
operation-count comparison, not a measured CPU or RSS reduction.
Parent publication still makes one independent model snapshot.
Panel presentation settings and rendering/upload costs remain.
The poller additionally exposes immutable shared full/compact
telemetry publications; overlay ticks and worker snapshots no
longer copy telemetry arrays. Value equality is preserved for
visual invalidation when a provider republishes identical data.

Graph sample generation supports a caller-owned span, and the
native graph painter uses a 301-element stack buffer. Rhythm
median/MAD uses 16 stack elements for normal bounded history;
oversized externally constructed histories fall back safely.
The hold-duration panel avoids computing unused tap metrics.
Regression coverage includes sample boundaries and capacity,
median/MAD for odd/even intervals, oversized history, shared
telemetry identity and retained-publication lifetime after
disconnect, native parent reset and retirement, SVG changes,
panel switch and actual provider pixels. Raw focused test log:
build/obs/hud-sharing-20261204/focused.log.
End-to-end gameplay CPU and memory savings are not measured.

Full configured suite: 38/38 passed in 53.52 seconds.


### December 4 — consolidated qualification of the seventeen-commit series

Tested e72c63e1f78a822b3a0d3774366deebbb7aa9f77, clean tree,
on the existing RelWithDebInfo Linux build. Ryzen 7 7700, 16
logical CPUs, isolated Xvfb and software OpenGL. Sequential
runs; no concurrent build or test launched by this qualification.
Host was not dedicated (load average 3.27, 15 GiB swap occupied
at start). Binary hashes and host state are recorded in
build/obs/consolidated-20261204/provenance.txt.

| Mode | Idle CPU % | Active CPU % | Active sampled peak RSS MiB | Draw p50 / p95 / p99 ms | Missed deadlines | Observed edges | Readback p50 / p95 / p99 ms |
|---|---:|---:|---:|---|---:|---:|---|
| Sync single | 30.4 | 39.7 | 201.8 | 1.80 / 2.25 / 5.39 | 0 | 60/60 | 14.98 / 24.26 / 24.88 |
| Sync four | 107.4 | 130.4 | 223.6 | 5.46 / 6.54 / 8.00 | 0 | 60/60 | 14.29 / 23.33 / 26.43 |
| Parent + four HUDs | 27.4 | 32.2 | 198.6 | 1.27 / 1.74 / 1.86 | 0 | 60/60 | 24.13 / 30.61 / 31.13 |
| Async single | 34.1 | 43.8 | 206.0 | 1.45 / 2.34 / 5.86 | 0 | 60/60 | 40.32 / 46.46 / 48.08 |
| Async four | 119.3 | 136.4 | 237.6 | 4.00 / 4.59 / 5.93 | 0 | 60/60 | 45.54 / 49.99 / 50.05 |

Same fixture structure and measurement definitions as December 3.
These are fresh observations, not a controlled A/B comparison
with the historical revision. All 300 first-target visual edges
were observed, with zero deadline misses, stale frames or watchdog
fallbacks. Linked mode published 187 snapshots and shared them
across 748 projections. Its different visible pixel coverage
precludes a like-for-like comparison with four complete overlays.

Repeat single-source probes: sync median draw 1.86 ms, input
readback 25.09 ms, CPU 41.2%, sampled RSS 201.8 MiB; async
1.37 ms, 39.12 ms, 43.1%, 205.6 MiB. Both 60/60 edges and
zero deadline misses. The synchronous readback variation reflects
phase/scheduling sensitivity; async remained slower in both
runs. Keep synchronous as default. Async reduces graphics
callback occupancy, not overall latency or CPU in this fixture.

Cold probes (first press after roughly two seconds of idle):
sync 20.27 and 20.16 ms; async 35.55 and 35.82 ms. Both
runs per mode observed 7/7 transitions; no watchdog, stale
frames or missed deadlines. Earlier pre-prewarm async probes
were 87–105 ms; this is consistent with prior warmup qualification,
not an isolated causal estimate of all seventeen commits.
Current first-round warmup paints took 47–73 ms across six
workers; median all-attempt paints 0.53–0.70 ms.

| Capture subscribers | p50 us | p95 us | p99 us | Lost edges |
|---:|---:|---:|---:|---:|
| 1 | 32.9 | 339.8 | 343.6 | 0/120 |
| 4 | 48.2 | 340.6 | 344.4 | 0/120 |
| 8 | 39.7 | 339.6 | 344.6 | 0/120 |

Capture latency includes polling and is not physical device
latency. Raw per-mode logs and GNU time reports are retained
locally under build/obs/consolidated-20261204/. Process RSS
in the table uses the existing fixture's sampled /proc/self/statm
values, rather than the distinct GNU time peak accounting.
The full suite passed 38/38 at this same code revision before
the benchmarks. No source/install/default changes in this pass.
Physical hardware input, game/compositor/encoder contention,
GPU/VRAM, actual input-to-photon and controlled historical
A/B comparisons remain unqualified.

Companion idle repeat: 17 changed awake frames and 7 changed
sleeping frames per 120 samples; wake readback 17.54 ms.
This reproduces the earlier cadence result. Whole-process CPU
was 15.25% awake and 16.27% asleep, again not evidence of a
CPU reduction. Across the main and repeat scaling/cold probes,
448/448 visual transitions were observed with zero missed
deadlines. Companion press/release checks and the separate
360-edge capture probe also passed.


### December 4 — early async raster dispatch

Previously, tick collected input but render took completed work
before submitting a new job, so the new snapshot could not appear
until a later callback. Warm, actively rendered sources now submit
eligible work at the end of tick, under the existing source mutex.
No blocking wait or GPU operation is introduced. Render keeps the
sole acceptance/upload/watchdog responsibility. Tick dispatch
requires a matching texture, eligible pacing and a recent render
callback (50 ms); it stops when the consumer pauses. Render-only
dispatch can be restored with `JKPS_ASYNC_RENDER_DISPATCH=1`.

Paired sequential native benchmarks used the same changed binary
and toggled only the dispatch diagnostic. Single-source mode was
repeated in reverse order; four-source and cold probes ran once
per mode. Isolated Xvfb, software GL, 60 Hz targets, same test
inputs and measurement definitions as the consolidated pass.

| Mode | Dispatch | Draw p50 ms | Readback p50 / p95 ms | Active CPU % | Sampled peak RSS MiB |
|---|---|---:|---|---:|---:|
| Single | Render | 1.30 | 37.78 / 43.76 | 40.64 | 205.9 |
| Single | Tick | 1.38 | 15.97 / 24.68 | 42.12 | 207.6 |
| Single repeat | Tick | 1.25 | 20.26 / 26.55 | 40.48 | 205.9 |
| Single repeat | Render | 1.37 | 36.48 / 43.04 | 41.58 | 205.9 |
| Four | Tick | 3.87 | 28.54 / 33.11 | 145.10 | 250.6 |
| Four | Render | 3.65 | 33.35 / 43.37 | 139.79 | 237.2 |
| Cold | Render | 1.36 | 41.26 / 46.71 | 40.89 | 205.8 |
| Cold | Tick | 1.41 | 21.60 / 28.73 | 44.54 | 205.8 |

Cold first press after idle: 35.67 ms render, 19.26 ms tick.
Across all eight runs, 374/374 visual transitions observed;
zero stale frames, watchdog fallbacks or missed deadlines.
Single-source tick mode dispatched 350/357 and 358/358 live
jobs at tick; render-only controls dispatched zero there.
Median accepted frame age dropped from 17 ms to 8–9 ms in
the single-source runs. Four-source median frame age was
13–16 ms rather than 17 ms. Native regressions require actual
tick submissions and worker uploads and retain the stale-output
fallback exercise after render pauses.

The phase of OBS tick relative to graphics callback is critical:
a native scene may give the worker less time than the isolated
readback loop. Higher CPU/RSS in the four-source tick run and
the single-source draw variability preclude a general CPU
or memory improvement claim. Synchronous remains default;
physical hardware input, live scene/encoder contention and
actual gameplay remain unqualified. Raw logs and binary hash:
build/obs/tick-dispatch-20261204/.

Full configured suite: 38/38 passed in 53.20 seconds.


### December 5 — optional shared affine raster lanes

Same changed binary, tick dispatch enabled, isolated Xvfb/software
GL. Four- and eight-overlay async scaling fixture, one sequential
run per executor and source count, reverse order for eight.
`JKPS_SHARED_RASTER_WORKERS=1` opts into two lazy affine lanes;
unset it for dedicated workers. The existing fixture now samples
whole-process thread count alongside RSS and adds
`--bench-async-eight`.

| Sources | Executor | Peak sampled threads | Active CPU % | Peak sampled RSS MiB | Draw p50/p95/p99 ms | Readback p50/p95 ms | Missed deadlines |
|---:|---|---:|---:|---:|---|---|---:|
| 4 | Dedicated | 48 | 139.34 | 246.3 | 3.57/4.86/6.65 | 12.25/27.63 | 0 |
| 4 | Shared | 44 | 132.08 | 233.0 | 3.55/4.28/5.12 | 16.71/26.60 | 1 |
| 8 | Dedicated | 56 | 282.06 | 283.8 | 7.26/10.24/21.02 | 16.64/28.95 | 9 |
| 8 | Shared | 44 | 266.42 | 283.1 | 7.48/9.12/10.86 | 31.86/34.46 | 0 |

All four runs observed 60/60 first-target transitions, no stale
frames or watchdog fallback. The shared eight-source queue
median varied from 0.08 to 1.76 ms across sources (p99 up to
3.76 ms); dedicated median 0.013–0.054 ms. Lower sampled
thread count reflects the whole process, including library
threads, not just the two vs four/eight raster workers.
The tail improvement and CPU reductions are observations
from one pair per scale, not proof of a portable speedup.
Eight-source shared median input readback was substantially
worse. Keep dedicated async workers and synchronous defaults;
shared lanes are optional for evaluation. The pool does not
reduce per-source output or texture storage. Same-lane paints
are nonpreemptive and teardown can wait for peer work.

Deterministic mailbox tests cover coalescing, peer service
before requeued flood, retirement, peer survival after shutdown,
and thread-affine painter construction/use/destruction. Existing
native async Overlay/Companion fixtures require shared executor
and tick dispatch when enabled; real worker and pixel parity
tests passed in shared mode. Raw logs and binary hash:
build/obs/shared-raster-20261205/. Hardware GPU and actual
gameplay contention remain unqualified.

Full suite: shared executor 38/38 in 52.65 s; dedicated executor
38/38 in 52.45 s.


### December 5 — persistent tosu v2 transport and publication reuse

The documented general endpoint is /websocket/v2; /json/v2 is its
HTTP counterpart. Schema references:
https://github.com/tosuapp/tosu/wiki/v2-websocket-api-response
and https://github.com/tosuapp/tosu/issues/429 (newer beatmap.isBreak
payload), with the 4.2.0 changelog confirming break-field addition.
The documented play.mods.name and explicit boolean beatmap.isBreak
are parsed, with absent/malformed fields left unavailable.

The shared Beast transport retains SC delta semantics while tosu
uses complete v2 observations, one connection per provider/port,
dynamic map demand and a 2 MiB message bound. EOF, malformed,
oversized and silent streams retire their observations and fall
back to bounded persistent HTTP polling. HTTP-only fixtures
verify exactly one failed socket probe and connection reuse during
healthy fallback. Healthy fallback does not periodically reconnect;
a failed HTTP poll or new subscription triggers another attempt.
Full/compact publication equality preserves pointer identity on
duplicate observations (including a compact view whose full view
gains map data). Compact creation avoids copying the graph arrays.
The native OBS fixture verifies actual signed-error marks, map
cursor, linked Companion break reaction, and replacement/retirement
on HTTP fallback. The transport tests use local protocol fixtures,
not a live tosu or osu! process. No provider bandwidth, CPU or
gameplay latency improvement has been measured; streaming may
increase message parsing frequency compared with 200 ms polling.

Full configured suite: 43/43 passed in 58.90 seconds.


### December 5 — four telemetry detail panels and recovery policy

New linked panels: judgments (104 px high), metadata, recent
timing and connection health (96 px each). The existing wizard
and panel picker use the same registry of sixteen modes.
Native linked-HUD fixture validates all modes, real provider
changes, pixel colors for mixed early/late and late-only hit
error distributions, existing shared polling/artwork counts,
and parent disable/retirement. The test initially reversed
the OBS BGRA channels; the corrected assertion matches the
existing ABGR drawing helper and native signed-error palette.

Provider fields follow the tosu v2 example and SC documented
token response:
https://github.com/tosuapp/tosu/wiki/v2-websocket-api-response
https://piotrekol.github.io/StreamCompanion/development/SC/api.html
SC real socket fixture checks subscription and delta updates
for judgment counts, score, best combo, mapper, mStars and
map maxCombo. Recent error mean and population SD are
calculated from at most 64 reported samples; not a full-map
UR calculation. The health tests verify shared state,
duplicates, WebSocket-to-HTTP transition, detached reset,
real repeated failure retry interval increase and successful
reset. Retry ceiling is 8 seconds, so recovery detection
can take longer after repeated failure. Health polling is
local memory only and limited to linked health consumers.
Artwork tests verify same-map new-epoch invalidation/refetch.
The Director now reads the immutable publication; duplicate
observations no longer require a second renderer deep compare.
No timing, CPU, GPU or bandwidth gain claimed. New panels
still incur independent raster/texture costs. The native
fixtures use loopback synthetic telemetry, not live osu!.

Full configured suite: 43/43 passed in 60.66 seconds.


### December 5 — bounded physical-input analytics and reaction policy

The existing linked HUD fixture now exercises nineteen panels and
verifies real XTest presses in the lane-share bar, expiry of the
250 ms current burst while peak/total remain, distinct-lane chord
ratio pixels, and parent reset. Pure history tests cover the
12-second cutoff, inclusive 20 ms chord anchor, repeated-lane split,
same-lane consecutive transitions, exact open-left rolling burst
boundary, 2,048-sample truncation and warning retirement, and future
or invalid-lane exclusion. The reaction tests exercise custom
milestones, duration scaling, disabled reactions, rebaseline on
policy changes and clearing disabled results. The real loopback
tosu/native fixture verifies disabling an active rest badge and
the editor verifies policy defaults and visibility. The initial
implementation compile caught an extra closing parenthesis, which
was corrected before the passing focused qualification. No live
gameplay, CPU, memory or latency performance improvement is
claimed by this feature batch.

Full configured suite: 43/43 passed in 60.95 seconds.


### December 5 — hold completeness, lane cadence and stream activity

Three additional linked HUD modes reuse retained parent history.
The native linked-HUD fixture now exercises 22 modes, checking
independent dimensions, ongoing hold output, tracked occupancy
pixels, same-lane cadence changes, rapid XTest stream bar and
expiry with retained longest run, plus reset parity. Pure
model tests check complete hold mean/SD/longest, initial held
seed and synthetic release exclusion, reset, recovery seed,
window clipping and full completed duration, hold-cap warning,
per-lane interval moments, stream group rate and idle expiry.
Joystick pipe coverage verifies ordinary release versus
initialization/recovery/disconnect. The first UI edit script
failed an anchor assertion before writing the plugin file;
the corrected edit and rebuilt focused tests passed.
No live gameplay or additional-panel cost measurement has
been performed. Tracked down time across incomplete intervals
is not exact physical occupancy during a capture gap.

Full configured suite: 43/43 passed in 61.60 seconds.


### December 5 — configurable analytics and shared summary qualification

The pure model tests verify bounded custom policy values, retained
history boundary, configurable chord/burst/cadence/stream thresholds,
presets, hold window and histogram counts. The linked HUD native
fixture now exercises 23 modes, including a live 1000 ms burst
policy restoring a still-retained press after the default 250 ms
window expired, restoration of Standard, actual XTest input filling
the 50–99 ms histogram bin, and parent reset. The editor tests
verify five profile choices, six controls and original defaults.
The first focused run observed 124 analytics summary builds and
868 shared analytics projections (124 parent HUD publications,
2854 total shared projections). These are operation counts, not
measured CPU/latency savings. The new histogram uses positive
group-anchor gaps <= the configured stream gap; bins are 50 ms
wide, with an overflow bin from 400 ms. Named presets are
heuristics, not calibrated game timing windows.

Full configured suite: 43/43 passed in 61.91 seconds. The final
native fixture recorded 125 analytics builds and 875 shared
analytics projections, confirming the seven-view reuse path.


### December 5 — spatial activity and release-aware trail qualification

The linked HUD fixture now covers 24 modes, including actual
XTest lane heat, recent chord connection, expiration, reset and
custom multirow layout. Pure tests cover chord mask boundaries,
latest-single-group clearing, configured chord threshold,
note geometry and clipping, finite release-ring envelope,
synthetic release, held reconciliation and seeded release closure.
The red regression reproduced an artificial release ring before
the completeness flag was propagated to decorative trails.
Native FX fixture includes both new modes and tests visible
pixels and expiry with alternating trail direction; editor
fixture checks the expanded 16-choice gallery, animated preview
and cancel behavior. Initial gallery count assertion required
updating for the two new options. Focused suite passed 5/5 in
7.57 s after correction. No actual-game or additional rendering
cost benchmark was performed.

Full configured suite: 43/43 passed in 63.87 seconds.
Raw suite log: build/obs/spatial-visuals-20261205/ctest.log.


### December 5 — specialized Companion controller gestures

Focused model tests cover explicit guitar hand roles, directional
strum envelopes, held attack expiry, independent drum gestures,
arcade contact, keyboard fallback and aiming/finger precedence.
Raster fixtures compare actual worker and synchronous pixels for
all three controller styles; native XTest fixture exercises live
source updates and physical-input feedback, and editor coverage
includes the expanded 17-mode Workshop. The specialized gestures
use bounded pure timestamp envelopes and existing lane snapshots.
No measured gameplay performance gain is claimed.

Full configured suite: 43/43 passed in 66.22 seconds. Actual
native frame exports were reviewed for all three decks. The guitar
remains a layout-preserving compact controller, not a full instrument
prop. Raw log and frame sheet:
build/obs/controller-gestures-20261205/ctest.log and deck-review.jpg.


### December 5 — instrument props and smooth controller recovery

Context7 supplied Cairo source/API context. Wolfram Language
symbolically verified the cubic recovery polynomial
1 - 3 t^2 + 2 t^3 on [0,1]: endpoint values 1 and 0,
endpoint derivatives 0 and 0, bounded and monotonically
nonincreasing. At 90 ms of a 180 ms recovery it is 0.5
(previous quadratic 0.25). This is a presentation-envelope
change, not measured input latency improvement. Focused model
tests verify exact preset recognition, geometry bounds, custom
layout/aim/finger fallback and recovery endpoints.
No new capture backend or game protocol is introduced.

Full configured suite: 43/43 passed in 66.09 seconds.
Native XTest verifies the canonical guitar's fret response and
neck geometry; worker/direct raster parity includes canonical
and fallback geometry. Actual native drum and guitar frame
exports were visually reviewed. Raw log and review sheet:
build/obs/instrument-props-20261205/ctest.log and instrument-review.jpg.
No physical instrument or live gameplay cost measurement.


### December 5 — digital rotary and scratch presentation

Model tests verify independent signed directions, opposing
held cancellation, recent release pulse expiry, nonadjacent
layout fallback and aim/finger bypass. Focused Companion,
worker raster and Workshop fixtures passed before the final
native input tests were added. Rotary animation is derived
from captured digital state/timestamps, with fixed 900 ms
period and no measured analog angle or velocity. No new input
backend or persistent rotation state. Recognized rotary decks
bypass the settled-keycap cache to preserve direct/worker
pixel parity with merged control geometry. No overall cost
or gameplay latency benefit claimed.

Full configured suite: 43/43 passed in 68.05 seconds. The native
XTest fixture verifies held rotation, changing pixels during the
hold and cancellation when both directions are pressed, for both
volume and scratch layouts. Worker/direct parity covers rotation,
neutral return and reversed scratch direction. Actual exported
frames were visually inspected; dial/platter diameter remains
limited by the original layout cells.
Raw log and review sheet: build/obs/rotary-gestures-20261205/
ctest.log and rotary-review.jpg.


### December 5 — selectable controller appearances

The model tests verify preset-specific expanded rectangles,
nonoverlap and bounds, custom-layout fallback, grid selection,
aiming/finger precedence and unknown-setting defaults. Geometry
and finish live in the Companion presentation, not capture
bindings. The alternate finishes intentionally bypass the classic
opaque settled-tile cache. This is a correctness choice, not a
claimed performance improvement. The Workshop selectors preview
these treatments without editing source settings or recipes.
No measured physical encoder angle or velocity is introduced.

Full configured suite: 43/43 passed in 70.47 seconds.
Native OBS fixture verifies expanded USC/IIDX input response,
live chassis finish changes and linked-child finish changes while
preserving the parent's settings and held input. Worker/direct
pixel parity covers geometry and all finishes, including restoration
of the original appearance. Workshop preview selectors were
exercised by the native editor fixture. Actual expanded Pearl
controller frame exports were visually inspected.
Raw log and review sheet: build/obs/controller-appearance-20261205/
ctest.log and appearance-review.jpg.


### December 5 — current analog axis qualification

Context7 supplied the official Linux joystick API documentation:
https://www.kernel.org/doc/html/latest/input/joydev/joystick-api.html
The documented calibrated range is -32767 through 32767.
Wolfram Language verified that Clip[x/32767,{-1,1}] is bounded
for the signed 16-bit range, maps both negative endpoint values
to -1, zero to 0, and 32767 to 1. The separate dead-zone
calculation was explored but not applied. Pipe-based joystick
tests verify current samples, configured-only mappings,
subthreshold samples, independent hysteresis, late seeds and
disconnect invalidation. Capture/model tests verify opt-in
invalidation and same-axis opposite-direction matching.
The renderer displays measured position with a bounded visual
deflection, not actual physical encoder angle or speed.
No live physical joystick or encoder performance measurement.

Full configured suite: 43/43 passed in 69.74 seconds.
Worker/direct raster tests verify opposite signed deflections,
neutral/digital fallback, subthreshold magnitude bars on settled
keycaps, and opt-out. Native editor verifies the off-by-default
setting. This qualifies isolated transport, model and raster
behavior, not a connected physical analog controller in OBS.
Raw suite log: build/obs/analog-axis-20261205/ctest.log.


### December 5 — relative encoder capture and qualification

Implementation follows the Linux input event code documentation:
https://www.kernel.org/doc/html/latest/input/event-codes.html
Relative movement commits at SYN_REPORT; SYN_DROPPED starts a new
continuity segment, because missing relative movement cannot be
reconstructed. The renderer uses a source-local counts-per-turn
scale (default 120, not calibrated hardware). Net counts, absolute
travel and the latest valid packet rate are separate from digital
button edges. Relative-only reports do not dirty ordinary overlays.
No throughput or gameplay-latency gain is claimed.

The focused suite passed all five event/capture/model/raster/editor
tests. Pure fixtures cover report boundaries, signed motion,
travel including opposite movements, bounded channels, loss/sync
discard, reattachment and rate initialization. Raster tests verify
actual worker/direct parity, retained orientation and opt-out.
Two explicit optional integration probes were run on this host:
the capture fixture creates a temporary uinput dial with only
REL_DIAL capability, verifies real kernel reports shared by two
subscribers, late join, no fabricated key edges, reader retirement,
and device removal. The isolated native OBS fixture verifies
quarter-turn changes in both independent and linked Companion
textures, exact return after opposite travel, digital opt-out,
and removal invalidation. The initial capture probe attempted
attachment before the new event node became readable; waiting
for existing udev permissions resolved that test startup issue.
No permissions were changed.

Reproduce with existing uinput and event-device access:
    build/obs/obs/jkps-capture-test --probe-relative
    LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a build/obs/obs/jkps-obs-test "$PWD/build/obs/obs/jkps-overlay.so" "$PWD/obs" --probe-relative

The probes are explicitly invoked, not a new default CI permission
requirement. Logs: build/obs/relative-encoder-20261205/
capture-probe.log, native-probe.log and ctest.log.
No actual physical controller calibration or gameplay cost
measurement has been performed.

Full configured regression: 43/43 passed in 69.31 seconds.


### December 5 — responsive rate and five-minute peaks

Model tests cover aggregate/per-lane counts, sensitive burst
estimation, expiry, a nonmonotone suffix sequence where early
termination would miss the maximum, capped history disclosure,
per-second peak boundaries, carryover during silence, retention
and reset. Rate comparison uses the shared immutable parent
summary; the additional reverse scan is bounded by the existing
2,048 hits. Peak storage is bounded to 301 sparse bins and does
not keep additional raw events. Dedicated peak-history readers
request one-second aging updates. No measured gameplay cost
or performance improvement is claimed.

Focused model/rhythm/native linked HUD/editor tests: 4/4 passed
in 7.98 seconds. Native XTest validates both new panels, per-lane
highlighting, peak history updates and reset. Full configured
regression: 43/43 passed in 69.63 seconds. Local documentation
links resolved. Logs: build/obs/responsive-kps-20261205/
focused.log and ctest.log.


### December 5 — independent practice statistics

The practice tracker observes existing accepted capture edges,
retains compressed time bins for 1s and 3s windows per scope,
and publishes only aggregate summaries to linked panels. The
two live scopes are bounded by 8,000 total distinct timestamp
bins plus 32 map records; there is no new capture session or
unbounded history. Session counters run on the regular parent;
attempt telemetry is opt-in. Model coverage includes an
independent rolling-window oracle, exact boundaries, near-chord
and long-gap exclusion, separate mods, delayed edges, duplicate
results, observed retries, partial mid-play attachment,
recovery seeds, known loss and manual reset. Native XTest and
loopback tosu verify separate session/attempt updates, result
records and a retry preserving the session and prior record.
No measured gameplay cost, official PB or persistent data claim.

Final configured native regression: 43/43 passed in 70.34 s
after the recovery-seed refinement. Build and CTest logs:
build/obs/practice-20261205/{build,ctest}.log. The linked HUD
fixture passed in 9.40 s.


### December 6 — native split Taiko drum

The single drum surface reuses the existing render state and
Cairo painter, and its four sector colors derive from captured
lane states. No additional capture, timer or image assets.
The native regression initially failed against the old capsule
preset, then passed with the new style; the gallery fixture
also exercised animated preview/cancel. No live gameplay cost
measurement is claimed.

Final native regression: 43/43 passed in 96.06 s. The native
Keys-only linked HUD fixture verifies each individual strike,
unaffected sectors, release to idle, and custom-layout fallback.
Five actual GPU readback frames were exported and visually
reviewed (build/obs/taiko-drum-20261206/actual-drum-review.png).
Build and regression logs are in the same directory.


### December 6 — circular Taiko Companion instrument

Shares the existing four-sector native drum geometry and painter.
The model test first failed because the selectable Taiko prop was
absent; the new model verifies the target sectors, contact/lift
endpoints, default pad layout and incompatible-layout fallbacks.
No additional event capture, timer or raw history. The circular
surface bypasses the settled-keycap cache; no new gameplay cost
measurement is claimed.

Focused Companion model/raster/native OBS/editor: 4/4 passed
in 46.89 seconds. Actual native readback verifies all four
independent sectors in linked and standalone Companions, a
four-input chord, and switching from pads to the circular
instrument. Synchronous/worker parity and held-input recovery
passed. Actual seven-frame review sheet:
build/obs/taiko-companion-20261206/actual-companion-review.png.
Full configured regression: 43/43 passed in 88.93 seconds.
Build, focused and full-suite logs are in that directory.


### December 6 — circular Taiko rapid-roll animation

The feed adds two small scalar fields per drum lane derived
from the last two retained holds. Recovery estimation considers
at most four timestamps per hand; no raw event queue, added
capture session, or extra animation timer. Observed same-hand
intervals adapt the cubic attack to 55–180 ms; held state is
separate from strike validity. Model tests cover fast repeats,
cross-hand independence, near-chord exclusion, recovery seeds
and smooth return. The original separate pad motion is retained.
No live-game latency or frame-rate improvement claimed.

Focused model/Companion/raster/Workshop/native OBS tests:
5/5 passed in 46.86 seconds. The final rebuild removes an
unused renderer variable and the full configured regression
passed 43/43 in 73.97 seconds. Logs:
build/obs/taiko-roll-20261206/{build,focused,final-build,ctest}.log.


### December 6 — relative encoder diagnostics HUD

Pure tests cover fresh negative rate, exact 180 ms expiry,
future timestamps, unchanged idle state, unavailable versus
ready, and balanced reports. The new test initially failed to
compile without the display projection. The three focused
event-input, linked HUD and editor tests passed in 9.40 s.
The optional native uinput/OBS probe also passed: independent
left and right real kernel event channels update only their
respective HUD rows, reversing direction retains total travel
despite zero net displacement, ordinary physical statistics
are unchanged, and removal invalidates both channels. Existing
linked and independent Companion rotation and digital opt-out
assertions remain in the probe. No physical instrument,
calibration accuracy or gameplay cost measurement claimed.
Logs: build/obs/encoder-hud-20261206/{build,focused,native-probe}.log.

Full configured regression: 43/43 passed in 74.06 seconds.
Log: build/obs/encoder-hud-20261206/ctest.log.

### December 7 — actionable Linked HUD properties

RED: editor regression failed because the recovery controls did not exist.
GREEN: actual loaded module and existing property collection exercise
no parent, added parent, explicit selection, hidden/visible status,
rename, removal and retained missing UUID. Existing native linked HUD
rendering and retirement regression passes without changing the render
path. Full rebuilt configured regression: 43/43 passed in 74.65 seconds.
Visibility is a point-in-time property check, not feed readiness; real
desktop Properties presentation and live broadcast remain unqualified.
No live installation or publication.

### December 29 — deadline-aware raster experiment

The optional `JKPS_DEADLINE_RASTER=1` tracks a small measured render
cadence window and p90 submission-to-worker-ready service time including
queueing, chooses a predicted consumer slot, and suppresses redundant
animation-only submissions while a qualified frame is pending. Urgent
inputs bypass the policy; uncertified/idle cadence uses existing
pacing. Worker-ready age is now separately observable from submission
age. The synchronous default, watchdog and generation checks remain.

A/B on Ryzen 7700, isolated Xvfb software rendering; same module within
each pair. Single-source runs were repeated twice with order reversed.
The eight-source run used two shared raster lanes and the equivalent
bounded insertion-sort quantile implementation. No physical gameplay
or display scanout measured.

| Active fixture | Baseline p50 / p95 / p99 readback ms | Deadline option p50 / p95 / p99 ms |
| --- | --- | --- |
| One source warm, repeat 1 | 22.14 / 28.43 / 28.91 | 20.24 / 26.64 / 27.14 |
| One source warm, repeat 2 | 19.52 / 25.78 / 26.56 | 22.09 / 28.67 / 29.38 |
| One source cold, repeat 1 | 13.12 / 21.25 / 21.25 | 19.05 / 24.89 / 24.89 |
| One source cold, repeat 2 | 18.77 / 24.61 / 24.61 | 13.15 / 21.22 / 21.22 |
| Eight sources, shared lanes | 16.58 / 32.62 / 37.06 | 16.86 / 28.23 / 43.94 |

All 194 expected transitions per arm were observed across these five comparisons. Each warm single
and shared-eight arm observed 60/60; each cold arm observed 7/7. The
option had zero deferrals in single-source runs and eight deferrals
across the eight-source shared run. Shared-eight CPU was 268.45% vs
272.07%; one missed render deadline in each arm, zero missed input
transitions and zero watchdog fallbacks. The shared p95 improved but
p99 worsened; single-source direction reversed by repetition.

**Decision:** retain strictly opt-in for research, no claim of a general
latency or CPU win, and do not promote it over the current default.
Reproduce with `scripts/benchmark-deadline-linux.sh BUILD OUT 2 1`
(the last argument includes shared-eight contention), and inspect the
[aggregate receipts](receipts/deadline-20261229.json). Repeat across
real games, differing FPS, queues, cold starts and hardware before
considering promotion.
