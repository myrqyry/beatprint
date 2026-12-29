# Native engine follow-up — December 2–5, 2026

Derived from the supplied 100-item JKPS architecture assessment. This
is an engineering shortlist, not a claim that all proposed features or
performance figures are validated. Earlier dated checkpoints describe
the state at their original implementation; later sections supersede
those limitations where explicitly noted. The native project is branded Beatprint. The legacy SFML application is retained separately in the public JKPS fork.

## December 4–5 checkpoint

Implementation revision `248215f`: 43/43 configured tests passed.
The December 4–5 series completed direct-buffer raster handoff,
worker prewarming and tick dispatch, optional shared affine lanes,
text/deck caches, adaptive idle cadence, shared immutable HUD and
telemetry snapshots, tablet recovery, mouse/tablet Companion aiming,
visual finger assignment, character and reaction previews, preferred
tosu WebSocket transport, connection diagnostics and four additional
telemetry panels. The benchmark results are recorded chronologically
in [PERFORMANCE.md](PERFORMANCE.md); no general gameplay performance
guarantee follows from those isolated measurements.

At that checkpoint, planned work included per-lane rhythm analytics, chord and burst statistics,
provider-supported configurable reactions, remaining input-device
and platform qualification, and live OBS/game/encoder contention
measurements. Cross-visit artwork caching still requires verified
immutable content identity. Keep async and shared lanes opt-in.

## Foundation first

| Audit items | Implementation direction | Verification gate |
| --- | --- | --- |
| 1–5: input timing and portability | Preserve source-clock intervals across video ticks; then introduce explicit read-only evdev device selection and an event-driven capture service. Retain X11 default. | Real XTest timing under variable drain delays, joystick wraps and reconnects; hardware-backed Wayland/evdev qualification; no global permission changes or implicit device aggregation. |
| 21–22, 30, 97, 99: telemetry | Reuse bounded HTTP transport, qualify the tosu WebSocket schema, share immutable observations per provider/port. Cache artwork with provider/port/map identity and byte budget. | Fixture connection counts, stale-state cancellation, multi-consumer lifecycle, actual provider qualification; distinguish configured director debounce from transport latency. |
| 11–20, 91, 93: raster performance | Establish frame-time and allocation baselines, cache reusable text resources, split pure render state from capture/OBS ownership. Only then add bounded worker buffers and adaptive pacing. | Real OBS pixel parity, measured render p95/p99 and CPU cost, stress resolution/settings changes, shutdown and sanitizer qualification. |

## User-facing follow-up

| Audit items | Direction |
| --- | --- |
| 31–32 | Linked panel sources sharing a UUID-keyed overlay snapshot; no extra input or network sessions. |
| 33–40 | Undo/redo, mirroring and explicit live binding tests before extending slot geometry and skin schema. |
| 81–90 | Selective skin import, local visual presets and quick setup. Do not delete cached assets based only on the current collection; other collections/exported scenes may reference them. |
| 9–10 | Stable tablet selection and active-area crop/rotation; qualify with actual devices. |
| 61–70 | Pointer-aware companion poses, reactive expressions and richer character authoring based on the existing shared renderer. |
| 71–80 | Director conditions and additional opt-in actions with target preflight, Studio Mode/manual protection, no unintended recording/replay operations. |
| 51–60 | Rhythm metrics after input timing qualification; distinguish physical key timing from chart judgments. |

Other catalog items remain candidates, including additional presets, MIDI,
platform support, GPU effects, community formats and packaging. Do not
promise sub-millisecond joystick accuracy, 0% idle CPU, universal Wayland
support or a 10x telemetry latency improvement without measurement.


## Verified telemetry checkpoint

Implemented shared tosu HTTP sessions with connection reuse and shared
StreamCompanion WebSocket sessions per endpoint, generation-protected
publication, compact snapshots, and off-callback worker retirement.
Artwork now coalesces active requests and shares decoded immutable images.
Loopback tests count actual TCP connections and polls, test multiple
consumers, endpoint changes and final unsubscribe, and check shared
artwork identity and fresh fetch on revisit.

The persistent tosu WebSocket v2 transport is implemented, with
bounded full-state reads, HTTP fallback and native linked HUD/Companion
qualification. Mods and explicit break state are now parsed, and
duplicate full/compact publications retain pointer identity. Independent shared-session health diagnostics and bounded retry backoff
are now implemented. Automatic WebSocket promotion from healthy HTTP
fallback and a cross-visit artwork LRU remain open. The current artwork routes are mutable; require verified
immutable identity before retaining images across map visits. No measured
gameplay latency or CPU reduction is claimed.


## Event-driven capture checkpoint

XInput2, joydev and tablet evdev now run on a per-source capture
worker with descriptor readiness, explicit wakeup, bounded queues,
generation retirement and reset boundaries. Isolated XTest tests
exercise bursts without video-side draining, held initialization,
binding changes, hiding/resuming, overflow recovery and shutdown.
Existing X11 clock mapping is retained. Native Wayland keyboard/mouse
capture, shared device fan-out, stable controller identity and physical
hardware timing/latency qualification remain outstanding. The current
worker uses a bounded polling fallback and does not promise zero idle
CPU. Rendering profiling is the next separate performance task.


## Render profiling checkpoint

The isolated paired native 16-lane fixture measured 242 redraws each.
Cache off/on raster p50 was 1.003/0.742 ms, p95 1.384/0.983 ms,
and callback p99 3.158/1.886 ms. Cache hits: 14488, misses: 274.
CPU-only raster median was 250/120 us. Pixel parity and 28 CTest
suites passed. These are single-host fixture results, not live game
CPU or GPU performance claims. Upload timings vary with scheduling.
Async rasterization and adaptive pacing remain separate tasks.


## Experimental async companion checkpoint

Implemented opt-in bounded worker handoff for the self-contained
Companion renderer, retaining synchronous first-frame and
invalidation/failure fallback. Unit and actual libobs fixtures check
pixel parity, live input, resize, generation retirement, visibility
and teardown. Ordinary overlays still require a complete immutable
render snapshot and safe SVG/artwork ownership separation. Adaptive
pacing and live-game latency qualification remain open. Do not
enable experimental async globally on the basis of isolated fixtures.


## Experimental async overlay checkpoint

The ordinary overlay now uses a detached render-state snapshot and
shared immutable SVG/beatmap bytes, with a private Cairo/Pango painter
and bounded latest-wins mailbox. OBS owns all GPU operations. Native
fixtures require actual uploaded worker frames; input, SVG transitions,
resize, reset, visibility and pixel parity are checked. A deterministic
gated mailbox fixture verifies in-flight generation retirement and
replacement of a pending backlog.

Paired isolated 16-lane libobs fixture, both with text caching enabled
(2026-12-02, 242 callbacks per source):

| Stage | Sync p50 / p95 / p99 (ms) | Async p50 / p95 / p99 (ms) |
| --- | --- | --- |
| Render callback | 1.391 / 1.764 / 2.233 | 0.711 / 1.090 / 1.888 |
| CPU upload call | 0.616 / 0.832 / 0.921 | 0.638 / 0.963 / 1.642 |
| Worker raster + pixel copy | — | 0.992 / 1.322 / 1.949 |

237 worker frames were uploaded; the initial synchronous draw and
reset also rendered synchronously. The async fixture recorded an
expensive cold synchronous frame; the measured reduction in median
callback duration is not a total CPU saving or input-to-display latency
guarantee. Both experimental worker modes remain opt-in. Measure
snapshot age, physical input latency, real-game contention, GPU
upload cost and memory usage before considering a default or adaptive
pacing policy.


## Adaptive raster pacing checkpoint

Both opt-in worker modes now use smoothed-cost animation cadence
(16–50 ms), urgent state-change bypass, sequence/timestamp metadata,
80 ms stale-result/no-progress protection and a one-second
synchronous cooldown. A no-progress deadline is not renewed by
replacing pending jobs. Idle sources with no outstanding work do
not trigger fallback. The native overlay fixture deliberately pauses
render consumption and verifies the current released key is rendered
instead of the old held frame; it then exercises new presses and
releases during cooldown. The pacing, companion and overlay suites
passed five consecutive repetitions.

Paired 16-lane native fixture, 242 callbacks per configuration and
237 uploaded async worker frames:

| Measurement | p50 / p95 / p99 |
| --- | --- |
| Sync callback | 1.345 / 1.825 / 2.037 ms |
| Async callback | 0.787 / 1.040 / 2.217 ms |
| Worker raster/copy | 0.989 / 1.344 / 1.573 ms |
| Async submission age at consumption | 27 / 32 / 34 ms |
| Model tick age at consumption | 38 / 47 / 50 ms |

No watchdog/stale fallback occurred in this steady paired fixture;
the deliberately stalled native test verifies fallback separately.
The synthetic fixture alternates sources and sleeps between draws,
so these ages are not representative of real gameplay latency.
Median callback cost fell, but p99 did not improve in this run.
The adaptive path is still opt-in. Further work should measure
input-to-display latency, total CPU/GPU cost and live contention,
as well as shared device capture and independent linked HUD panels.


## Shared device capture checkpoint

The capture hub now shares one XInput2 session across different
keyboard/mouse binding maps, one joydev stream per selected device
index across independent thresholds and one tablet state session per
selected path. Each source retains a bounded queue, decoder state,
statistics and reset boundary. Attach/reconfigure seeds held state,
detach retires only the departing subscription. Last detach closes
joystick/tablet descriptors asynchronously and disables XI2 raw-event
delivery until a new subscriber activates the dormant transport. Unconfigured event history is
not stored. The old per-source worker was replaced rather than
layered underneath a second capture mechanism.

Real XTest fan-out verifies independent maps, aliases, late joins,
atomic reconfiguration and retirement. Pipe-based joydev tests
exercise distinct thresholds, shared timestamp wrap, late-state seeds
and disconnect releases. A read-only probe on the development host
confirmed two different subscribers share the actual js0 session
and negotiate capabilities. Physical button/axis movement and
tablet hardware have not been qualified. The native two-overlay
fixture checks source-local counters, reset, hide/resume and peer
destruction through actual rendered pixels.

The next architectural work is independently positionable linked
HUD panels. Native Wayland capture, stable hardware identities and
live gameplay latency/CPU measurement remain open. A shared worker
can couple slow device operations; no measured resource reduction
or zero-overhead capture guarantee is claimed.


The initial shared-worker teardown reproduced a libXext double-free
under ASan when separate X11 displays closed simultaneously. Retaining
an inactive, unsubscribed X11 transport until ordered module shutdown
avoids that normal detach/close race. LeakSanitizer then found libXi
event-cookie leakage in XSync(discard=True); the inactive transition
now explicitly consumes and frees queued GenericEvent cookies after
clearing selection. Ten consecutive isolated shared-capture ASan/UBSan
runs passed with leak detection enabled, including idle reactivation
and ordered shutdown. The real joystick probe also passed under the
sanitizers. This is not a general thread-safety guarantee for external
Xlib clients or disconnected X servers.


## Modular linked HUD checkpoint

Added the native `jkps.linked-hud` source, initially with twelve
presentation modes and now sixteen, UUID parent selection, independent dimensions, and data-only
transparent parent mode. Visible subscribers share detached parent
model, telemetry and immutable artwork snapshots. No HUD acquires a
capture/telemetry/artwork subscription. Parent reset, bindings,
visibility, rename, deletion, panel resize and SVG reload propagate
through the normal native source lifecycle. Idle static snapshots
are reused; active time-dependent state uses a bounded publication
cadence with state-change bypass.

The native fixture exercises all sixteen modes and invalid parent
selection, actual XTest taps, shared counters/reset, transparent
parent, stable dimensions during unavailability and retirement.
Loopback tosu renders real signed errors, map cursor and artwork
pixels in separate sources while retaining one parent poll cadence
and one artwork fetch. Disabling the parent's provider stops polling
even with HUD sources still visible. Parent features must currently
be configured explicitly. Each HUD uses synchronous native raster
and its own GPU texture; actual many-panel CPU/GPU cost has not been
measured. The next UI work can build on this source architecture:
selective skins, layout undo/redo, mirroring and setup conveniences.
Stable physical device identities, native Wayland input and real
gameplay latency qualification remain open.


## Layout editing checkpoint

Added bounded undo/redo for complete layout drafts, coalesced label
editing, redo branch invalidation and span-aware horizontal/vertical
mirroring. The native Qt fixture tests history through real dialog
controls, restores removed lanes and verifies no-op apply after
undoing all edits, plus mirror persistence and SVG identity. Layout
history remains editor-local rather than an OBS-wide undo stack.
Selective skin imports and visual effect galleries remain separate
UI tasks.


## Selective portable skin checkpoint

The native skin importer now offers separate appearance, effects,
SVG artwork, layout/bindings and panel choices without changing the
v1 file format. Defaults retain the existing layout, devices and
panel settings. Case-insensitive input-name mapping prevents
reordered bindings from inheriting another lane's accents or SVG
assignments. Only selected referenced assets are extracted. A
full import remains available by selecting all five components.
Tests cover partial and full imports, reordered/unmatched lanes,
layout-only preservation, malformed packs, modal cancel and actual
OBS source settings. Visual skin and effect galleries and automated
multi-source setup remain open.


## Native visual preset gallery checkpoint

Added a four-tab gallery with 35 built-in visual cards derived from
the existing palette/style/press-motion/trail property catalogs.
Thumbnails and the selected animated synthetic demo use the real
native overlay rasterizer. Preview never modifies the live source.
The native Qt fixture exercises all four categories, actual preview
pixel changes, cancellation and targeted settings apply. Saved
skin-file library browsing/favorites, multi-source setup automation,
native Wayland and hardware-backed timing remain open.


## Local skin library checkpoint

Named local skin packs, explicit save/add, native saved-layout preview,
persistent favorites and search/filter are now available. The native
editor fixture exercises both save and file-add paths, preview,
favorite persistence, filtering, cancellation and selective application
to a different input layout. The storage tests cover validation,
duplicate protection, traversal names and symlink rejection. Library
previews are static and selection-driven; community sharing, animated
library previews, management UI for rename/delete and automated
multi-source setup remain separate work.


## Automated linked HUD setup checkpoint

The regular Overlay property action can now create selected missing
HUD panels in an existing scene with a visible direct parent.
It preserves existing items/transforms and other scenes, skips
duplicates, and uses an explicit global data-only option. Initial
placement is a scaled vertical stack, not an obstacle-aware layout.
Nested scenes/groups, collision-aware arrangements, and cross-plugin
setup conveniences remain open. No live user scene was modified by
the qualification tests.


## Cross-plugin rhythm setup checkpoint

Rhythm Setup brings the existing Scene Director, Aftermarket Cue
Triggers and Timeline Rhythm Triggers editors into one guided session.
The hub refreshes provider status and optional menu availability on
return from each editor. Configuration remains independently owned,
with no automatic enablement or shared configuration transaction.
Current consumer actions are discovered by exact native menu title;
renamed actions may be unavailable until the compatibility mapping
is updated. A future versioned capability interface could remove
that title dependency and support richer cross-plugin diagnostics.
The independent Aftermarket filter-graph changes are outside this
checkpoint.


## Persistent Linux device selection checkpoint

Regular overlays and independent companions retain their legacy
numbered joystick settings and can explicitly select a Linux
persistent by-id/by-path alias. The visual layout draft and input
capture use the same selection and preserve missing aliases and
undo history. Portable skins omit the local selection. The shared
worker resolves aliases to current node identities, verifies opened
descriptors and coalesces joystick/tablet aliases. Missing or invalid
explicit selections never fall back to numbered devices; re-resolution
is bounded by a 250 ms cache while active. A hardware read-only probe
verified a real numbered and persistent joystick alias share one
session, with different subscriber thresholds and missing-selection
isolation. Filesystem fixtures cover renumbering, replacement,
wrong interface, traversal and missing paths. Physical unplug/replug,
identical controller serial collisions, tablet hardware and native
Wayland remain unqualified.


## Explicit event-device backend checkpoint

Added opt-in Linux event-device keyboard/mouse capture with
independent explicit paths, canonical node sharing, monotonic
kernel timestamps, repeat suppression, wheel pulses, sync recovery
and existing visibility/subscriber retirement. X11 remains the
automatic backend on X11; native Wayland automatic keyboard/mouse
capture is disabled rather than silently using XWayland. Existing
permissions are required and no raw history is retained. Decoder
tests include physical names, all built-in game presets, sync
recovery and disconnect, with actual read-only descriptor
open/clock/close on a joystick event node. Mixed backend tests
verify absent and disabled event inputs cannot receive X11 edges.
The host session is X11; native Wayland compositor qualification,
actual physical keyboard/mouse events, high-resolution-only wheels
and gameplay latency/resource measurements remain open.


## Controlled capture and rendering performance checkpoint

See [PERFORMANCE.md](PERFORMANCE.md) for reproducible host measurements,
including shared capture scaling, text-cache parity, paced native
draws, readback latency, whole-process CPU and sampled RSS. Synthetic
XInput2 delivery to eight subscribers remained below 0.35 ms p99
in this run, without lost transitions. Synchronous rendering retains
the default: async reduces draw time but raises measured total CPU
and readback latency, and two initial visual transitions were missed
in the single-overlay 100 ms cadence fixture. Cold-start probe found
an 87.3 ms first async press versus 20.0 ms synchronous. Keep the
failure as an investigation target, not a claimed raw-input loss.
Actual gameplay, hardware GPU and native Wayland qualification remain
open. No runtime behavior change was made by the measurement pass.

## December 4 assessment — next implementation slices

The new 100-item assessment has a different numbering scheme from
the December 2 shortlist above. Preserve these as separate references.

- New catalog #1: direct-buffer async raster for Overlay and Companion
  implemented; see PERFORMANCE.md for verification and limits.
- #2: Pango default font maps are thread-local since 1.32.6. On the
  local 1.52.1 runtime, three simultaneous painters used distinct
  maps and matched the uncached reference pixels. Keep the existing
  ownership model; no redundant private map allocation is needed.
- #3–4: opt-in mailbox profiling now includes all attempted paints.
  Three isolated native runs measured first paints of 108–241 ms
  versus sub-1.1 ms median, with first-job queue delays of 0.09–1.04 ms.
  The watchdog retired the initial paint in each run. The next step was to prewarm
  the real painter on a current snapshot off the graphics callback,
  retaining synchronous delivery until a worker is ready. Implemented:
  preparation begins on the first eligible tick after a synchronous
  upload; warmup frames are discarded and generation-safe. Three
  post-warmup first-press measurements improved to 36–41 ms, with
  no watchdog fallbacks. Subsequent paired native benchmarks with
  tick-first dispatch reduced async single-source readback medians
  from 36–38 ms to 16–20 ms and first press after idle from 35.67
  to 19.26 ms. Keep async opt-in; timing depends on actual tick/render
  phase. The expensive first paint remains; exact
  substage is not isolated. #5 now includes settled Companion
  keycap raster reuse with byte-exact cached/direct parity and
  warmed CPU raster improvements on dense decks; animated keys,
  unsafe edge tiles, aiming and guitar decks remain direct.
  Text-layout lookup is now indexed above 16 entries, with bounded
  LRU node recycling and measured 64/128-entry lookup gains. Broader
  static/dynamic layering, gameplay and multicore contention measurements
  remain open. #6/#9: Linked HUD projections now retain immutable
  parent model/SVG data instead of deep-copying each publication.
  Render consumers retain immutable provider snapshots; graph and
  rhythm-statistic scratch uses bounded stack storage. Parent model
  publication still copies its live history once; finer-grained
  sharing across successive publications remains open. #7:
  optional shared affine raster lanes implemented with fair
  per-mailbox turns and latest-wins replacement. Four/eight-source
  paired tests reduced thread counts and active process CPU,
  but increased median readback latency. Keep dedicated async
  workers as default; shared scheduling is a diagnostic opt-in.
- #11–20: #20 bounded tablet draining now participates in immediate
  buffered-event polling, retries interrupted reads, and reseeds
  after synchronization loss. Deterministic fixtures exercise batch
  boundaries and disconnect classification; physical hardware recovery
  and latency remain unqualified. Do not change the capture clock or
  idle scheduling without evidence. Keep existing explicit
  device selection and permission boundaries. #19 lock-key, page-key
  and keypad navigation aliases are implemented and regression-tested;
  the guided picker and wider alias parity remain open.
- #21–22: preferred tosu v2 WebSocket with HTTP fallback, supported
  mods/break fields, dynamic map demand and publication deduplication
  implemented. Four real loopback transport failure modes and a native
  linked HUD/Companion fixture cover delivery and retirement. Actual
  provider/runtime compatibility and remaining #23–30 work stay open.
- #41–43, #15: opt-in tablet aiming rig implemented for independent
  and linked Companions, with left/right assignment, normalized crop,
  rotation, pressure and proximity-aware sleep. Deterministic recipes
  unchanged. Synthetic pose/pixel parity and native source settings
  are qualified. Mouse aiming now supports explicit independent or
  parent-shared X11 cursor sampling, binary contact, idle timeout
  and the same calibration. Native isolated X11 cursor-to-texture
  tests verify both source modes and no linked fallback.
  Optional four-digit tapping paws, per-lane assignments and
  activity-driven expression strength are implemented. Pose, pixel
  parity, settings and native chord readback regressions cover them.
  Visual finger assignments now participate in layout editor
  undo/redo, lane removal and cancellation; linked mode uses
  a read-only parent grid with stale-edit rejection.
  Physical tablet-to-texture delivery, native Wayland mouse aiming,
  pressure-optional devices remain open. Opt-in provider-driven
  reactions now cover observed combo milestones, miss/slider-break
  increments, explicit provider break periods and entry into results.
  Initial snapshots, retries and provider epochs rebaseline rather
  than replay old events. The Workshop now previews all reaction types,
  articulated fingers and interactive synthetic aiming without live
  capture; species-specific silhouette and idle/rest motion refinements
  preserve recipes, with activity and telemetry-driven mouth shapes.
  Adaptive cadence now reduces sleeping raster updates from 17 to 7
  per two-second native fixture phase; awake and active cadence unchanged.
  Exact hit-level events and verified
  successful-clear distinctions remain open.
- #5–10, #31–40, #61–80, #91–100: later candidates for HUD scaling,
  physical metrics, Director, modular rendering and qualification.
  The remaining audit catalog is a candidate backlog, not accepted
  functionality or verified performance promises.

The synchronous default stays unchanged. Full-frame direct writes are
not zero-copy GPU uploads. Cold-start, real game latency and platform
qualification remain separate evidence gates.

### December 5 — telemetry detail, diagnostics and continuity

The modular HUD now includes judgment counters/score, beatmap
metadata, recent signed timing summary and provider connection
health. Provider schema fields and SC subscription/delta paths
are qualified using local fixtures. Failed acquisition cycles
back off exponentially (1–8 s), with live failure/recovery
coverage. Artwork is keyed by telemetry continuity as well as
map identity; a gap requires a fresh current-image fetch even
if a reader did not observe the transient null state. No
cross-visit cache of mutable provider routes. Director and
renderers use shared immutable telemetry identity without
redundant copies/deep comparisons. Remaining: actual provider
and live gameplay measurements, richer per-lane analytics,
additional reactions with verified outcome semantics, optional
healthy-HTTP WebSocket promotion and immutable artwork caching
only where a provider offers verified content identity.


### December 5 — input analytics and reaction controls

Added three physical-input linked HUD projections (nineteen modes
total): 12-second per-lane balance, distinct-lane anchored chord
groups, and current/peak rolling 250 ms bursts. The bounded existing
history is reused; cap truncation is visible, reset and aging clear
the metrics, and no telemetry is required. Companion reactions now
have per-kind enablement, configurable milestone step and duration
scale, preserving defaults and continuity semantics. Still open:
physical hardware qualification, deeper interval/hold/finger
analytics, mode-specific chart outcomes and actual gameplay cost.


### December 5 — detailed hold and cadence analytics

Added lane hold statistics, lane cadence and stream activity
(22 linked panel types). Completed hold moments exclude
synthetic and seeded intervals while tracked occupancy remains
visible. Press intervals and group runs are bounded by the
existing history. Pure model, joystick pipe and native XTest
fixtures qualify actual data flow, sample boundaries, expiry
and parent reset. These are input heuristics rather than
provider judgment analytics. Remaining work includes
configurable analytics thresholds, chart-mode-specific
feedback, physical device testing and live performance.


### December 5 — configurable analytics profiles and shared summaries

Added parent-level Standard, Rapid tapping, Chord-heavy, Long
holds and Custom profiles, with six bounded threshold controls.
Standard preserves prior behavior. Rhythm consistency adds a
native group-interval histogram (23 linked modes). All seven
analytics projections now share a single immutable computed
summary per parent publication. Native fixtures verify live
profile edits and shared summary use. Thresholds are heuristic,
not chart-calibrated. Remaining: physical-device validation,
live rendering cost, mode-specific provider outcomes and richer
input visualizations.


### December 5 — spatial activity and new trail styles

Added a layout-aware Input activity map (24 linked modes), using
shared analytics, recent chord connectivity and relative input
heat. Added note heads/sustains and release rings to the trail
catalog/gallery, with complete-release gating and finite expiry.
No existing game preset or source defaults are changed.
The next visual work can build on the existing layout/character
system; actual gameplay costs and physical hardware testing
remain open.


### December 5 — specialized Companion controller gestures

Drum sticks, guitar fret/strum hand roles and directional pick
motion, and arcade fingertip contact now complement the generic
keyboard rig. The Character Workshop has 17 preview modes.
Aiming and articulated fingers override the specialized gestures.
No new capture or provider dependency. Named guitar roles are
limited to explicitly recognized labels; unknown labels retain
spatial behavior. Analog knob motion, physical strum hardware
and actual gameplay costs remain unqualified.


### December 5 — instrument props and smooth recovery

The canonical Clone Hero deck gains a recognizable guitar
silhouette and fixed instrument control positions; noncanonical
layouts retain the compact deck. Drum pads gain rim and mounting
detail. The 180 ms strike/strum recovery uses a smooth cubic
envelope. Remaining instrument work includes selectable appearances,
analog control feedback and broader hardware qualification.


### December 5 — rotary and scratch gestures

The existing Sound Voltex / USC and IIDX arcade layouts now
present adjacent direction pairs as knobs and a scratch platter.
Digital held/recent direction drives signed animation and paw
contact. Custom nonadjacent or ambiguous layouts, aiming and
finger modes retain existing control geometry. The Workshop
offers 19 preview modes. Analog encoder capture, selectable
instrument appearances and physical controller qualification
remain open.


### December 5 — interchangeable controller appearances

Added source-local Automatic/Grid/Expanded geometry and
Classic/Pearl/Neon finishes, with Workshop preview-only selectors.
Exact USC and IIDX presets can use larger rotary/scratch controls
without modifying input bindings; custom layouts and aiming/finger
rigs retain their normal geometry. Genuine analog capture remains
open: the existing joydev backend thresholds axis samples into
digital edges. Nonclassic finishes currently bypass the settled
keycap cache; hardware and live performance remain unqualified.


### December 5 — calibrated axis observations and deflection

Current configured joydev axis positions now reach shared capture
status and Companion feeds independently of digital hysteresis.
Optional presentation provides magnitude bars and matched-pair
signed deflection. Existing digital defaults, input counting and
parent repaint isolation are retained. This covers absolute
calibrated axis samples, not relative encoder or cyclic hardware
motion. Explicit evdev encoder support, real hardware qualification,
and actual gameplay performance remain open.


### December 5 — explicit relative encoder support

Selected EV_REL channels now share the existing evdev device
worker, with signed count accumulation, absolute travel, recent
direction and packet-rate estimates. Completed reports, channel
retirement and loss continuity are bounded. Recognized rotary
and scratch Companions can opt into calibrated relative visual
rotation, with source-local counts-per-turn settings. Isolated
kernel uinput and native OBS probes qualify the real transport,
linked/independent presentation, opt-out and device removal.
Physical rhythm-game encoder hardware, device-specific calibration,
a dedicated motion diagnostics HUD, and actual gameplay rendering
cost remain open.


### December 5 — responsive KPS and peak history

Added aggregate/per-lane rolling and sensitive rate comparison
and five-minute per-second rolling peak history (26 linked modes).
Retains bounded history and the existing exact KPS counter.
Inspired by osu!kps; evaluates all candidate windows rather than
terminating at a local maximum. Windows capture backend,
independent automatic reset policies and real gameplay
qualification remain open.


### December 5 — independent practice statistics

Added a practice HUD (27 total modes), session and observed
attempt counts, rolling one-/three-second peaks, qualifying
lane-switch percentage and bounded in-memory per-map records.
Optional provider-driven attempt starts/retries reset only
the attempt, while interrupted/partial observations cannot
qualify as records. Persistent records, explicit attempt-only
manual controls, real game/hardware qualification and precise
event-to-game timing remain open.

Desktop HUD reference: [tosu-overlay-qt](https://github.com/K4zoku/tosu-overlay-qt)
is a Linux Qt/WebEngine transparent overlay, with X11 and
selected Wayland compositor support, edit/click-through modes,
and D-Bus/KWin attachment. Evaluate native-renderer reuse
via a small versioned local feed in a separate desktop process.
No Qt WebEngine dependency or compositor hook in the OBS module.


### December 6 — native split Taiko drum

Both full Taiko presets and the key-style selector now expose
a single circular four-sector drum surface (not the Companion
deck). Original configured lanes and capture remain unchanged.
Linked Keys only supports isolated drum placement.


### December 6 — circular Taiko Companion instrument

The Companion's selectable Taiko geometry reuses the native four-sector
drum painter and adds sector-targeted stick motion and independent
impact marks. Automatic retains the original separate drum pads.
The Workshop previews both with its Drum strikes mode. Existing
capture and linked feed identities remain unchanged.


### December 6 — circular Taiko rapid-roll animation

Adaptive per-hand recovery, smooth neutral return and
observed-edge-only strike effects, plus synthetic roll and
chord preview modes. Existing pad geometry and capture remain
unchanged. Physical high-rate gameplay timing remains unmeasured.


### December 6 — relative encoder diagnostics

Added a dedicated linked motion HUD (28 modes) with independent
channel status, signed net counts, total travel and freshness-gated
packet rate. This provides live calibration observations without
opening another device. Automatic capability detection, guided
calibration and physical encoder qualification remain open.


### December 29 — conditional chart clock and deadline-aware raster research

Implemented separate transport receipt provenance and opt-in chart
calibration. The physical-input profile, KPS, holds and attempt records
remain unchanged. Chart grouping is restricted to the covered stable
tempo segment; grid offsets are uncertainty-bounded and never assigned
to provider judgments. The latency assumption is explicitly configurable
and not asserted for real providers. See [clock calibration](CLOCK-CALIBRATION.md).
The original unconditional phase-lock claim was falsified by delay/phase
aliasing. Live provider age qualification and exact event-to-note timing
remain open.

Optional `JKPS_DEADLINE_RASTER=1` uses measured local render cadence and
worker-ready service time, preserving urgent dispatch, generation safety,
watchdog, and synchronous defaults. It is experimental; comparative
benchmarks may show regressions or no advantage, and must govern promotion.
