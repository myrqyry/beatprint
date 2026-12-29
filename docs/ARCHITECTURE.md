# Beatprint — native architecture

This is the native OBS plugin and local Character Workshop derived from
Tonetfal/JKPS. The retired SFML desktop application and its architecture
reference remain in commit `beb1a7f` (local archival branch
`archive/legacy-sfml-20261202`). Neither native target depends on it.

## Build and distribution

The root CMake project builds the C++20 native tools by default. There
is no legacy SFML build option. The supported target is Linux x86_64
with X11 and matching OBS 32/libobs/frontend API and Qt 6 SDKs.

| Target | Purpose |
| --- | --- |
| `jkps-overlay` | OBS module registering Overlay, Linked HUD and Companion plus the scene director |
| `jkps-telemetry` | Internal static library for local telemetry and beatmap art, including native AppBridge datagrams |
| `jkps-workshop` | Standalone Qt character editor sharing the native renderer |
| `jkps-*-test` | Unit and native integration tests |

The installed module is still `jkps-overlay/bin/64bit/jkps-overlay.so`;
the standalone executable is staged in `jkps-tools/`. The
[packaging script](../scripts/package-obs-linux.sh) creates a
host-compatible archive and checksums, not a universal Linux binary. The shared CI caller checks the same installed module, workshop executable and three license notices, then stages a module-only archive with corresponding source. The local packaging script includes the workshop. Existing jkps.* source IDs and package paths are compatibility contracts, not the display name.

## Source ownership and runtime

```
OBS module
  Overlay source (jkps.key-overlay)
    Shared device hub -> source-local subscription / bounded queue -> Model
    shared telemetry/artwork services -> bounded snapshots
    Model + settings + snapshots -> Cairo/Pango -> OBS BGRA texture
    visible input feed -> linked Companion instances
    detached immutable render snapshots -> Linked HUD subscribers
  Linked HUD source (jkps.linked-hud)
    selected parent UUID -> presentation projection -> native Cairo/Pango -> own OBS texture
    no capture, network or artwork subscription
  Companion source (jkps.companion)
    independent inputs OR visible overlay feed -> pose -> shared renderer
  Rhythm Scene Director
    independent telemetry subscription -> stable state -> validated scene actions
    game-state signal -> optional Aftermarket / Timeline consumers

Standalone Character Workshop
  draft CharacterRecipe + synthetic input -> shared renderer -> Qt preview
  explicit local import/export and recipe library
```

`obs/plugin.cpp` owns source registration, configuration, capture,
dimensions, painting and texture upload. Each source has an `Overlay`
instance with a mutex protecting its settings, model and render state.
The video tick drains captured lane edges and updates history. By default,
painting and texture upload occur on the render path only when dirty.
Opt-in async painters consume detached snapshots (normally dispatched
from the video tick once warm); texture upload remains graphics-owned. Premultiplied Cairo
pixels use premultiplied-alpha blending in OBS. The texture is recreated
on dimension changes and destroyed in the OBS graphics context.

One process-wide capture hub owns the active physical sessions:
one XInput2 connection, one joydev descriptor per resolved joystick
node and one tablet descriptor per resolved event node. It waits on device descriptors
and an eventfd for subscription changes/shutdown, with a 100 ms fallback
for internally buffered events and retries. It never calls OBS or
mutates the video model. Each source owns an independent subscription,
binding map, alias validation, joydev decoder/hysteresis, 8192-edge
queue and reset boundary. The worker fans out mapped lane edges with
shared source-clock timestamps, and publishes the latest tablet/status
snapshot. Unconfigured raw edges are transient; only current physical
state is retained to seed new subscribers. No raw history is recorded.

Joining or atomically replacing a subscription seeds held state
without counting old presses. It does not reopen an unchanged physical
session or retire another subscriber's queue. Overflow discards only
the affected subscriber backlog and reconciles held state without
fabricating presses. Hide/destruction immediately retires that
subscription; the worker closes unreferenced joystick and tablet
descriptors on its next pass. With no keyboard subscribers it clears
the server-side XI2 event mask, synchronizes and explicitly releases
queued GenericEvent cookies, clears held state and excludes the dormant
X11 transport from polling. The transport is reused with a new
subscription epoch and fresh held-state query; it closes during the
ordered module teardown. The hub sleeps with no subscriptions and
joins at module teardown. There is no extra capture subscription for a linked
companion. Source reset drains its own queue and establishes its own
reset boundary. A late subscriber may miss transitions before its
worker-side initialization; it does not replay a raw history.

The shared worker serializes device access; synchronous X11 server
operations and other device stalls may affect multiple subscriptions.
The worker resolves numbered input nodes and persistent by-id/by-path
aliases into canonical node paths and filesystem/device/inode
identities. Distinct paths to the same node share the existing session.
Resolution is cached for up to 250 ms; device opens verify the
descriptor identity and device kind, and joystick disconnects
invalidate the resolution cache. When a selection resolves differently
or disappears, its decoder releases held state and the new session
seeds currently held inputs without replaying historical presses.
Explicit persistent selections never fall back to the legacy index.
Tablet paths may point to numbered event nodes or persistent event
aliases; pressure-capability validation still applies. Numbered
indices and Linux persistent links are not universal hardware
identifiers: identical devices can share by-id naming and by-path
follows a port. Actual physical hotplug and tablet alias behavior
still need hardware qualification. A linked
companion uses a UUID-keyed weak feed registry and a bounded snapshot
rather than owning or activating its overlay source. Missing/hidden
feeds do not fall back to independent capture. Companion idle
animation can still redraw periodically; this is not a zero-overhead
renderer.

## Component map

| Files (under `obs/`) | Responsibility |
| --- | --- |
| `overlay_model.hpp`, `rhythm.hpp` | Per-lane press/release state, counts, rolling KPS, bounded trails and timing history |
| `capture_worker.*`, `shared_pad.hpp` | Shared descriptor ownership, independent subscriber mappings, bounded queues, resynchronization and lifecycle |
| `x11_input.hpp` | XInput2 capture and physical binding resolution |
| `event_input.hpp` | Explicit read-only Linux event-device capture and physical code decoding |
| `gamepad_input.hpp`, `tablet_input.hpp` | Nonblocking Linux joystick and explicit evdev tablet inputs |
| `layout.hpp`, `game_presets.hpp` | Bounded grid geometry, parsing and game layouts |
| `animation.hpp`, `trail_fx.hpp` | Timestamp-driven key motion and bounded visual trails |
| `svg_art.hpp`, `svg_settings.hpp` | Validated, cached per-input SVG artwork |
| `layout_editor.*`, `skin_pack.*` | Native draft editing, binding capture and portable overlay skins |
| `tosu.*`, `stream_companion.*`, `local_http.hpp` | Local provider parsing, transport and worker lifecycle |
| `beatmap_view.hpp`, `beatmap_artwork.*`, `artwork_theme.hpp` | Map normalization, bounded artwork decoding and perceptual colors |
| `companion.hpp`, `character.hpp`, `companion_renderer.*`, `draw_helpers.hpp` | Shared procedural geometry, deterministic generation and pose rendering |
| `character_recipe.*`, `character_workshop.*`, `photo_palette.*`, `workshop_main.cpp` | Portable character recipe, local preview/editor, photo palette and standalone entry |
| `director.*`, `director_policy.hpp`, `director_actions.hpp` | Global state observation, debounce, rule selection, frontend preflight and actions |

Input backends expose configured lane edges rather than text/keylogs.
The model accepts timestamped input and separates initial held-state
seeding from counted presses.
XInput2 timestamps are mapped to the host monotonic clock with a
private-window PropertyNotify calibration. The joystick decoder retains
a device-specific clock anchor across batches and handles 32-bit wraps.
Late delivery is no longer clamped to the previous video tick; the model
preserves chronological accepted edges and reset boundaries separately.
Side mouse buttons are seeded using XIQueryPointer. X11 and joydev still
expose millisecond timestamps; initial joydev calibration is an estimate,
and events that arrive out of order across different devices can still
be clamped to preserve chronology. The capture worker decouples event collection from presentation, but
explicit evdev keyboard/mouse support is implemented but physical end-to-end
latency accuracy remains open.
Visual bindings, held duration and
manual timing reference are not claims of game hit accuracy. Provider
timing/strain data is optional and must not be fabricated when absent.

Network work is kept out of input/render processing. Workers use fixed
localhost provider routes, bounded responses, cancellation and snapshot
publication. The telemetry registry maintains a single worker per
(provider, port), independent of individual source visibility. The
shared Beast WebSocket transport accepts full-state tosu v2 messages
and StreamCompanion token deltas with separate parsing policies.
Tosu prefers one loopback socket, bounded to 2 MiB messages,
250 ms connect and 500 ms handshake timeouts, and a two-second
valid-message inactivity limit checked approximately every 100 ms.
EOF, bad/oversized/nontext messages and silence retire the stream;
HTTP fallback starts immediately, retains a reusable CURL handle,
and polls at 200 ms when healthy; failed acquisition cycles back off
1/2/4/8 seconds, reset on valid data, and can be cancelled immediately
while waiting.
Healthy HTTP fallback is not repeatedly probed; a failed poll
or new subscription triggers a fresh WebSocket attempt. Map-detail
demand is sampled on each complete tosu message; StreamCompanion
expands its token subscription once when needed. Immutable full/compact snapshots are
published together. Compact creation excludes the graph arrays
without copying them. Equal full/compact observations independently
retain existing immutable pointer identity; transport retirement
creates a new continuity epoch. Overlay tick and raster consumers retain const
shared pointers instead of copying telemetry arrays. Pointer identity
short-circuits repeat observations; changed publication identities
trigger visual invalidation without another deep comparison. The Director
also retains the immutable observation rather than copying it. Generations reject stale completions after
retirement. The last subscriber clears observations and cancels work;
a registry reaper joins inactive sessions off the OBS callback thread.

Artwork is separate: a single worker coalesces requests by
(provider, port, reported map identity, telemetry continuity epoch), shares immutable decoded
images while consumers remain attached, and discards retired
completions. It serializes requests, so a slow endpoint can delay
another endpoint within the configured timeouts. Current-image HTTP
routes do not prove the returned image belongs to a particular map;
no long-lived cross-visit cache is retained. Missing telemetry does
not imply that gameplay ended.

## Modular HUD snapshot ownership

The UUID-keyed feed registry accepts regular Overlay sources only. A
visible HUD acquires the parent's feed and registers one reader; hide,
relink and destruction retire that reader. The feed carries an
immutable detached `RenderState` snapshot alongside the lightweight
companion input data. Only parents with visible HUD readers publish the
full snapshot; all readers share that publication. The last reader
releases the retained snapshot. Input edges, reset, settings and
provider/artwork changes trigger refresh, with an approximately 33 ms
interval for time-dependent motion and statistics; idle unchanged data
does not continually republish. The reader does not hold a strong
reference to the OBS parent, invoke its callbacks or keep it showing.

Each HUD retains the shared immutable parent publication and copies
only presentation settings and small scalar state to configure its
selected panel and dimensions. Read-only model and SVG accessors
resolve to that retained publication; no mutable parent references
or per-panel deep copies of input history are required. It reuses the native painter with its own Cairo
surface, bounded text cache and OBS texture; all HUD rendering remains
synchronous for this checkpoint. SVG and beatmap bytes are immutable
shared assets. No live Cairo surface or OBS object is part of the
snapshot. Settings, reset and same-path SVG reload invalidate the
published snapshot. Hide/destruction unregisters the parent and clears
data; the next HUD tick clears the old publication reference, retaining the
last known geometry for unavailable status. A link is by source UUID,
not display name; no chains or cycles are supported.

The parent-only `publish_only` setting keeps dimensions at 1×1 with
transparent output and releases raster/texture storage on its render
callback, but preserves input, telemetry and artwork configuration.
The parent must remain showing. The mode is not a portable skin
property. Optional data features must be enabled on the parent;
linked panel selection changes presentation only. Copies of the
bounded model/history and per-panel raster work still have a cost;
there is no measured performance claim for a large number of HUDs.

## Settings and persistence

- OBS source settings own layouts, bindings, palettes, effects, source
  links and applied character recipes. Existing source IDs and setting
  keys are deliberately unchanged.
- `.jkps-skin` v1 contains allowed appearance/layout fields and
  validated, bounded SVG assets. It excludes device/provider
  configuration. Imported assets use the module's local cache.
- `.jkps-character` v1 resolves species, component colors, geometry
  parameters and built-in accessory transforms. Recipes contain no
  executable code or external image paths. The searchable personal
  library lives under `$XDG_DATA_HOME/jkps/characters` (normally
  `~/.local/share/jkps/characters`).
- The character editor uses the same renderer as the OBS companion.
  Synthetic poses avoid opening live input devices. Apply commits the
  draft; cancel leaves the source unchanged. Photo import extracts
  bounded local color palettes only. Foreign skin imports are explicitly
  partial color conversions.
- Scene director rules are stored in the OBS scene collection, with
  stable scene UUIDs and scene-item/source identity checks. Transition
  selectors use type and name because built-in transition UUIDs change
  across restarts.

## Scene automation and integration

The global director runs independently of overlay visibility, using
its own subscription to shared telemetry and a Qt frontend timer. Monitoring and scene switching
are independently opt-in. A stable-state delay debounces observations;
disconnects cancel pending work without treating unknown as idle.
Mode-specific rules take precedence over any-mode rules. Manual scene
changes can suppress automation until the next known game state.
Studio Mode and rule editing suspend scene dispatch.

Before applying a rule, targets and scene items are validated; explicit
transitions temporarily override scene settings and restore them.
The optional global libobs signal
`jkps_game_state_changed(int state, int mode, bool connected)`
is a GUI-thread observation, not confirmation of scene action success.
Aftermarket and Timeline subscribe independently and queue their
actions; neither is required to load this module. See the README for
the event values and integration configuration.

## Qualification and limitations

Use a fresh native configure, build and CTest run:

```sh
cmake -S . -B build/obs -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/obs
ctest --test-dir build/obs --output-on-failure
```

Unit tests check models, geometry, animation, decoders and recipe
validation. Xvfb/XTest, Qt Test and libobs tests exercise real input
events, texture pixels, dialog workflows and fixture telemetry.
Some integration tests are omitted when their optional dependencies
are missing; check the enumerated suite count rather than interpreting
a partial run as complete. The opt-in `obs/tests/director_frontend.py`
test also runs an actual isolated OBS frontend; it can include the
optional Aftermarket and Timeline modules.

Physical controller/tablet behavior, real osu! gameplay, latency
benchmarks and non-X11 backends are not fully qualified. Keep
platform/ABI claims scoped to the verified build. Do not run input
capture with elevated privileges or change device permissions as a
setup shortcut.

The original MIT attribution is preserved in [LICENSE-JKPS-MIT](../LICENSE-JKPS-MIT). Beatprint uses [GPL-3.0-only](../LICENSE).


## Raster cache and profiling

The serialized painter owns its image surface and bounded 128-entry
Pango layout cache. Animated transforms bypass reuse. Surface lifetime,
font map, device scale and font options define invalidation boundaries.
The opt-in render profiler retains 2048 timing samples per stage and
reports raster, CPU upload call and callback percentiles on destruction.
No cross-thread Pango layout sharing is introduced.


## Experimental companion raster handoff

When explicitly enabled, companion rendering passes a value-only
snapshot to a lazily started CPU worker. The worker owns and destroys
its own Cairo/Pango resources, without OBS calls. The worker paints premultiplied BGRA pixels directly into a leased
output vector and publishes it in a bounded completed-frame slot; the
graphics callback consumes that frame and uploads it. At most one
job is pending, one is in progress and one result is published.
Generation retirement drops old work after settings/size/link
changes and hiding; first frames and invalidations render
synchronously. The worker is joined before graphics teardown.
Ordinary overlay rasterization is unchanged. The optional path may
add presentation delay and has not been qualified against live-game
GPU contention, so it is off by default.


## Experimental ordinary-overlay raster handoff

`RenderState` is a value-only snapshot shared by the synchronous painter
and experimental overlay worker. The live `Overlay` owns capture,
telemetry subscriptions, settings, feed registration, GPU texture and
OBS callbacks; its render state is copied under the source mutex before
submission. The worker never receives a live OBS source or GPU object.
The shared `paint_pixels` renderer consumes that snapshot and a privately
owned image surface. Artwork fades use a captured paint timestamp.

SVG raster assets now consist of shared immutable premultiplied pixel
buffers. Each draw constructs its own read-only Cairo source wrapper;
the decoded bytes are retained by the snapshot, never a live Cairo
surface from another thread. Beatmap images already use immutable
shared pixel buffers. Pango layout caches are private to each serialized painter. Synchronous
painters attach the cache to their persistent surface; asynchronous
painters own the cache independently of their temporary frame surface. Only a completed BGRA byte buffer crosses to the graphics
thread for texture upload.

Both overlay and companion use the same mailbox with one in-flight
job, one replaceable pending job and one replaceable completed frame;
no unbounded frame queue. A single generation-scoped spare vector
retains up to 16 MiB of CPU output storage. The painter takes ownership
of that storage before writing a new frame; a replaced completed frame
or the consumer's returned frame can replenish the spare. The graphics
thread returns a frame only after the synchronous CPU copy inside
`gs_texture_set_image` has completed. A taken frame remains exclusively
owned by the consumer until return, even while the next job is
painting. Invalidation releases the spare and rejects old leases;
shutdown joins the worker. Cairo wraps the leased output vector directly;
its drawing contexts and surface retire before publication. This removes
the separate raster-to-output CPU copy, not the OBS texture upload.
Vector resizing can still initialize memory.
Generations reject retired completions. Reset, configuration/size
changes, hide, link availability and telemetry/artwork identity
changes invalidate queued work and force a synchronous redraw.
Destruction joins the workers before graphics teardown. Overlay
worker buffers are limited to four million pixels per frame
(4,194,304 pixels); larger surfaces remain synchronous. Source state
copying, output initialization, old-frame presentation and retained
bounded cache/storage remain tradeoffs. The worker is opt-in via
`JKPS_ASYNC_OVERLAY=1`, independently of `JKPS_ASYNC_COMPANION=1`.
Live-game timing qualification remains outstanding.

Both worker paths use a source-mutex-serialized `RenderPacer`.
Once the painter is warm and the current texture matches source
dimensions, the end of video tick submits eligible detached work
if a render callback ran within 50 ms and the watchdog has not
expired. Render may submit remaining eligible work. Only render
accepts completed frames and touches GPU textures; no worker wait
is added. Retirement, warmup, failure and cooldown preserve their
existing synchronous paths. When a render consumer stops, tick
dispatch stops after the short recency window. The diagnostic
`JKPS_ASYNC_RENDER_DISPATCH=1` restores render-only submission.
Sequence
numbers and submission timestamps travel with the value snapshot and
completed buffer. The animation-only interval is twice the smoothed
raster time, clamped to 16–50 ms; urgent changes bypass it. A
replacement does not extend the no-progress deadline. The next
render callback rejects results aged at least 80 ms or falls back
if an outstanding request has made no progress for 80 ms. It retires
the generation, redraws synchronously, then stays synchronous for
one second before permitting another async request. No independent
timer interrupts OBS or the painter. Idle sources without outstanding
work do not trigger the watchdog; retirement/reset clears pacing
state. The actual GPU upload and fallback raster may still take
arbitrarily long under contention.

Optional profile output includes worker submission and model-snapshot
age at the consuming callback, plus counts of stale results,
watchdog fallbacks, deferred callbacks, urgent submissions and
tick/render dispatch counts.
These are render pipeline observations, not input-to-photon latency.


## Visual layout editing history

The Qt layout editor keeps a dialog-local history of at most 41
complete draft states (40 undo steps), including selected lane,
geometry, bindings, labels, explicit accents, SVG specifications,
automatic-layout mode and controller configuration. No device
or GPU resources are stored in history. Accepted operations record
state changes; consecutive edits in one label session coalesce.
Undo/redo restores controls with signals blocked, and a branch edit
discards later states. Only OK commits changed source settings.
Mirroring validates the original slots then reflects within their
occupied bounds, preserving order and spans. It does not infer or
replace physical key bindings. No-op reflections leave the draft
unchanged.


## Selective skin import

The v1 portable skin format is unchanged. The importer validates the
whole whitelist, schema, original grid and bounded SVG assets before
composing a category-filtered settings patch. Five independent
categories cover every portable scalar setting plus artwork.
When retaining the current layout, matching input names determine
per-lane color and artwork assignments; unmatched lanes are left
unchanged. When replacing the layout without replacing colors or art,
retained metadata is remapped by name. Layout plus artwork explicitly
replaces the artwork assignments. Only selected referenced content
hashes are staged on disk, before applying the OBS settings patch.
An unchecked category cannot write artwork files. Asset cache writes
are individually atomic; a failed write can leave unreferenced
content-addressed files, but does not apply a partial settings patch.

The native dialog defaults to appearance, effects and artwork, and
requires explicit selection of layout or panels. Cancel does not
write settings or files. Source removal and concurrent changes during
the modal file/component dialogs prevent apply. No new portable
device, provider, scene or data-only fields are exposed.


## Native appearance/effect gallery

The regular Overlay property action builds its four card catalogs from
the same OBS property-list definitions used by the existing controls.
The preview is a detached two-lane `RenderState` with synthetic
chronological events, no capture subscription, provider requests,
live history, SVG or beatmap assets. Static thumbnail images and one
20 Hz selected preview use `paint_pixels` with a private Cairo surface;
the QImage copies the pixels before the surface is destroyed. No OBS
source or graphics texture is created for previews. Palette selection
reuses the actual appearance preset function; style, motion and trail
selection apply only their property key. Source removal/concurrent
settings changes prevent apply. The existing dropdowns remain the
authoritative detailed configuration UI. Geometry and effect strength
are normalized for previews, not applied to the actual source.


## Local skin library

The library uses the OS generic data directory under `jkps/skins`,
with named portable v1 files and separate favorite markers. Save
validates the existing importer schema without extracting artwork,
rejects path separators and duplicate names, and uses QSaveFile
under a library write lock. Listings ignore symbolic links and
out-of-bounds files, sort favorites first and show at most 128
entries. No remote catalog or source/device settings are stored
outside the existing portable whitelist.

The native browser retains only its selected validated pack and
preview. It uses the common source settings reader and real raster
painter with the saved layout, SVG and portable panel settings,
synthetic chronological inputs, and a scaled output bounded to
720x480. Full import validation and temporary artwork extraction
occur before rendering; the temporary directory is scoped to
that preview. No live OBS source is created. A selected pack is
held in memory until the user explicitly chooses components,
ensuring the applied pack is the one previewed. Source removal or
concurrent source settings edits prevent apply. Permanent artwork
uses the existing content-addressed cache only on import. Favorites
and saves are explicit library mutations separate from source apply.


## Modular HUD setup action

The regular Overlay properties provide an explicit scene selection
and panel checklist. Discovery enumerates existing scenes and direct
visible parent items; existing direct linked HUDs are matched by parent
UUID and panel mode. A common projection function calculates panel
availability and dimensions for both the live HUD and the setup
action. The modal dialog does not change any scene or source settings
until accepted. On acceptance it reacquires the chosen scene by UUID,
checks that the parent remains present and visible, and compares the
parent's effective settings against the dialog-opening fingerprint.

Only selected missing and available panel modes are created. New
source references are held until scene insertion succeeds. Failed
insertion removes the items created by that invocation. The initial
transform is a top-left aligned vertical stack with a common scale
bounded by the canvas; existing transforms are not modified. It does
not solve overlap with unrelated scene items, inspect nested items,
switch scenes, or alter optional data settings. The explicit
data-only choice changes the parent's global source setting after
panel insertion. Cancel does not mutate the scene. Existing hidden
direct linked HUDs count as existing and are not made visible.

The isolated native Qt fixture constructs real libobs scenes with
visible/hidden parent items and an existing linked panel, exercises
cancel, create, repeat setup, source settings and transforms, then
explicitly removes fixture scene items and drains libobs's deferred
destruction queue before shutdown. The original fixture's immediate
shutdown raced the asynchronous scene destruction; the corrected
test uses ordered teardown.


## Linked HUD property recovery

The HUD properties retain a dialog-owned selected UUID, initialized from
the source's existing link. A modified callback and explicit refresh
enumerate regular, non-removed Overlay sources, preserve missing selections
and explain absent, unselected, hidden or visible parents. This is a
point-in-time visibility check, not proof that a particular data feed is
ready. No source, scene or capture mutation occurs in the refresh callback;
the existing OBS property application path remains responsible for link
changes. The rendered HUD fallback and detached snapshot retirement are
unchanged. The editor fixture exercises the real registered properties
before a parent exists, then adds, selects, shows, renames and removes
a parent while retaining the same property collection.

## Rhythm setup entry point

The director owns a second frontend Tools action, Rhythm Setup. It
presents provider/port, monitor-only or automation status and three
configuration entries. Optional consumers are resolved through the
actual QMainWindow menu action tree by exact existing title; only a
unique visible enabled action is accepted. QPointer guards action
lifetime. The hub closes before dispatching an existing owner action,
then reopens with freshly discovered actions and director status.
Collection changes and exit reject the hub and invalidate the
session generation. No settings are copied between modules and no
consumer symbols or hard dependencies are introduced. Each native
owner retains its own edit transaction and runtime safety gates.
Opening the hub alone does not pause automation.

The native Qt test checks action discovery, absent/disabled/ambiguous
consumers, selection and cancellation. A test-only frontend module
(not installed) exercises actual Tools menu discovery, all available
native owner dialogs, return-to-hub, and missing consumers using
the isolated director_frontend.py fixture. Pass --setup-probe
followed by the built jkps-rhythm-setup-probe.so to that fixture.
No live user OBS configuration is used by the probe.


## Explicit Linux event-device keyboard/mouse backend

The source stores a local backend selection and independent explicit
keyboard/mouse event paths. Automatic mode retains X11 on X11 and
disables keyboard/mouse capture on native Wayland; explicit event
mode never falls back to XInput2. Controller/tablet subscriptions
remain independent. No enumeration of all keyboard event streams
or privilege changes occur. The worker resolves the supplied paths
with the existing bounded identity cache, coalesces aliases within
the event backend and verifies the opened descriptor. libevdev uses
nonblocking read-only descriptors and CLOCK_MONOTONIC. Opening is
only attempted for selected nodes with configured binding lanes.
The worker holds one descriptor per resolved event node in this
backend, uses poll and libevdev pending-event detection, and retires
unreferenced sessions.

Bindings map to physical Linux key codes, mouse buttons and legacy
wheel directions. The per-subscriber mapping deduplicates aliases.
Only matching edges leave the decoder; no text reconstruction, raw
history or network delivery occurs. Initial and newly joined lanes
seed held state without replaying old events. Repeats are ignored;
legacy wheel detents generate bounded press/release pairs. Sync
recovery discards missing analytics and seeds current held keys,
with a monotonic time floor to preserve post-sync event ordering.
Disconnect releases subscribed held lanes; collected pre-disconnect
edges are retained. This backend does not report the number of
events lost by the kernel, and high-resolution-only wheels are not
supported. Capture is device-wide while the source is showing, not
limited to a focused game. The focused Qt layout editor uses native
XKB scan codes when available and physical-code identity checks
without requiring an X connection in event mode.

Tests qualify synthetic event decoding, preset coverage, kernel sync
policy via a deterministic read sequence, unavailable and disabled
backend isolation alongside actual XInput2, skin exclusion of local
paths, and real libevdev descriptor open/clock/close on a joystick
interface. A native Wayland compositor, real keyboard/mouse events,
hardware hotplug and gameplay latency are not qualified. This is
not a portal-mediated capture implementation.


### Tablet-aware Companion input

The bounded Companion feed now includes a value-only normalized tablet
sample (readiness, position, pressure, touch, proximity and activity).
The linked Companion consumes that sample without another device
subscription. Independent aiming explicitly selects a pen device and
uses the existing shared capture hub. The Companion presentation config
chooses which paw aims; calibration and deck geometry are applied in
the common pose/renderer path, not to the device or parent feed.
Synchronous and asynchronous jobs use the same presentation snapshot.
The input feed does not retain a tablet motion history.


### X11 mouse aiming

The capture hub owns one separate core-X11 pointer-query connection.
It lazily opens only for explicit position subscribers and samples
the default screen cursor and primary three buttons, with current
root geometry, at a nominal 16 ms interval. It does not select raw
events or query keys; the existing XInput2 lane path is independent.
All interested clients receive the same latest sample, and the
connection becomes dormant with cleared state when none remain.
The pointer state carries only the latest normalized position,
binary contact, readiness and last activity. A stationary released
mouse becomes inactive after 1.5 seconds; no pointer history is
retained. Linked sources inherit parent samples and choose their
aiming device at presentation time. Mouse-only changes publish the feed
without invalidating the parent raster or HUD. The OBS native Wayland backend
does not request this X11 sampler.


### Performance animation

Finger assignments and expression strength are presentation-only
Companion settings, applied after resolving independent or linked
input. The common pose evaluator maintains at most four targets
per tapping hand and uses stable lane-order automatic assignments;
a shared digit prefers held over released lanes, then newest
press timestamp. The aiming hand never receives tapping digits.
The renderer uses the targets for articulated procedural paths and
uses bounded pose energy for facial and body changes. No recipe
schema change, new capture subscription, or animation history.


The visual layout editor carries finger assignments in its undoable
draft alongside other lane metadata for independent Companions.
Linked Companions reuse the grid in finger-only mode, with layout
movement and binding/device edits disabled. The parent is held by
reference, its settings are checked again before applying, and
only the Companion mapping is written. This does not change the
lane-order mapping format or subscribe to any extra devices.


### Telemetry-driven Companion reactions

The existing shared telemetry session publishes a continuity epoch
with its immutable full and compact snapshots. A fresh publication
after an observed transport/data gap gets a new epoch, even if a
consumer never read the missing snapshot. The epoch is assigned
under the publication lock; allocation and map-detail compaction
remain outside it. The per-Companion tracker consumes a compact
value observation containing provider activity, map identity,
epoch, chart time, optional counters and optional break-period flag.
Linked sources receive this observation through their existing
parent feed; independent sources use the same shared provider registry.
Only the resulting bounded current reaction is rendered; there is
no judgment queue or historical reconstruction. Map/epoch changes,
time rewind and counter reset rebaseline. Results indicate the
observed screen transition, not a verified successful clear.


### Workshop preview and silhouette refinement

The Workshop selects synthetic CompanionInput and CompanionReaction
values for all animation families. Preview pointer interaction is
local Qt widget input, normalized to the miniature aiming area;
leaving the widget resumes the synthetic motion. Preview state
is separate from the character draft/history and never opens a
capture or telemetry session. It uses the same Cairo renderer as
the live source and standalone tool.

The procedural renderer refines dark-coat contours with a continuous
luminance-based blend, shapes fox and axolotl tails with closed paths
and contained color accents, anchors bilateral gill fronds to the
axolotl head, and distinguishes robot chassis and articulated hands
from animal silhouettes. Preset identifiers, color palettes, seed
mapping and recipe schema are unchanged.


### Species-specific secondary animation

A pure timestamp-driven character motion evaluator combines species,
the current input pose and an active bounded reaction into bob, ear,
tail, breathing and mouth parameters. Idle motion is attenuated by
pose energy; reaction expiry and sleep use the existing pose state.
The shared Cairo renderer applies these values to the species'
existing geometry and display, including recipe tint overrides.
No new capture path, scheduler, random state or recipe version.


### Adaptive Companion raster cadence

Both linked and independent Companions select active (33 ms),
awake (100 ms) or asleep (250 ms) raster intervals using held and
recent input, the selected pointer, reaction state and the existing
12-second sleep threshold. Mode changes bypass cadence as urgent
requests. Linked feeds compare visible lane state, layout, accent,
deck and selected pointer independently of telemetry; independent
telemetry updates only invalidate the reaction or artwork path when
their visible state changes. Existing async freshness and fallback
rules remain in effect. OBS still draws the most recent texture on
every callback, and input sampling is unchanged.


### Settled Companion keycap raster cache

Each synchronous Companion painter and its optional worker own a
separate lazy cache; RenderState snapshots never contain Cairo
objects. The cache stores one ARGB32 image, at most 720x640
(1,843,200 bytes of pixel storage), plus bounded lane metadata.
Rebuilding may temporarily retain both the old and new image.
The shell is still drawn directly over animated character art.
Idle keycap tiles are composited with SOURCE only where their
pixel-aligned bounds lie entirely inside the opaque rounded shell
and do not share device pixels with another lane. Active and fading
keys render directly. Guitar, aiming, unsupported dimensions or
nonstandard transforms/clips bypass the cache. The key includes
size, deck, slot positions, labels, font, font-map identity/serial,
font options, antialiasing and tolerance. No cross-thread surface
sharing or additional GPU textures. Optional profiling distinguishes
synchronous hits from hits in accepted uploaded worker frames.


### Indexed text-layout LRU

The 128-entry painter-local cache keeps its existing LRU order and
environment invalidation rules. Up to 16 entries are searched directly;
larger sets use an unordered index whose string views refer to
immutable list-node keys. Lookup does not allocate or copy key strings.
At capacity, a replacement key and Pango layout are prepared before
extracting the old index node, replacing the list entry, rekeying and
reinserting the index node, and moving the entry to the front.
The index reserves capacity before insertion; both container nodes
are reused. Key strings and new Pango layouts may still allocate.
Invalidation destroys the index entries before their backing strings.
No shared global cache or worker ownership change.


### Graph and rhythm scratch

Graph rendering fills a caller-provided span over a 301-element
stack buffer (one sample per 100 ms for up to 30 seconds, plus the
live point). The vector-returning model helper remains available.
Median and median absolute deviation sort a 16-element stack
buffer in place for the normal bounded interval history; an
externally constructed oversized history uses a vector fallback.
Hold-duration panels do not compute tap-interval metrics.


### Experimental shared raster lanes

`JKPS_SHARED_RASTER_WORKERS=1` assigns async source mailboxes
round-robin to two process/module-local lazy FIFO lanes, common
to both painter types. The mailbox retains its one pending job,
one completed frame, bounded spare, generation and warmup state.
An intrusive ticket per mailbox means replacement does not add
queue entries or allocate a scheduler node. One turn processes
one latest job before rejoining the tail if newer work exists.
No lane mutex is held while invoking a mailbox. The source mutex
and existing mailbox protocol still serialize producer and
consumer operations; rendering remains non-waiting with respect
to actual paints. Pango/Cairo construction, use and destruction
for each painter occur on its fixed lane. Shutdown retires queued
data and waits for that mailbox's affine cleanup; peer work can
delay cleanup. The pool outlives source mailboxes and its threads
join on module teardown. It does not bound total per-source
cache/texture memory, preempt expensive paints, balance lanes
after source churn, or guarantee deadlines. Dedicated workers
and the synchronous default are unchanged. Profiling identifies
the executor; shared-mode startup includes the first lane wait
and painter construction, not just thread launch.

### Telemetry detail panels and health

The existing Linked HUD source gained four telemetry detail modes at this checkpoint (sixteen total then).
Judgment counters and metadata retain provider-specific semantics,
with bounded, optional validated numbers. Score integers are limited
to JSON double's exact-integer range; invalid or missing fields are
not replaced by zero. The timing summary uses Welford population
variance over the recent finite signed hit errors; the three-way
bar shows the sample proportions, not timing-window judgments.
It does not estimate full-run accuracy or convert sample standard
deviation into provider UR. SC delta merges preserve omitted
unchanged fields and clear play-specific counters on retry/state
transitions under the existing token rules.

Session health is generation-protected alongside publications.
Valid observations (including repeats) reset the failed-cycle retry
interval. Attempts count HTTP requests and WebSocket acquisitions;
failures count failed HTTP requests or ended socket sessions, not
necessarily unexpected protocol errors. Waiting can also indicate
no valid game observation while an SC connection is alive. No
provider payload is retained in diagnostic counters. Parent Overlay
samples health every 500 ms only with a linked connection-panel
reader; the sample updates shared HUD publication state without
requiring the parent's own raster to change. No additional provider
subscription is created. Unsubscribe retires health with the
observations, and a new subscription resets counters.

### Bounded input analytics and per-source reaction policy

Three additional linked HUD projections read the detached parent
model: lane balance, chord activity and input bursts. The renderer
scans the existing chronological 12-second/2,048-hit history only
for these panels, without retaining another raw event stream.
A fixed 32-element count array, distinct-lane bitmask and sliding
iterator window require no analytics heap allocation. The cap
eviction timestamp marks incomplete history until those discarded
samples age out. Invalid lanes and future observations are excluded.
Grouping uses a fixed inclusive 20 ms anchor, with repeated lanes
starting another group; the boundary clips historical groups. This
is separate from the original interval-median grouping. Burst
counts use (t-250 ms, t], not extrapolated sustained rates.

The feed tracks analytics readers alongside health and general HUD
readers. While recent history remains, interested feeds publish on
100 ms time-bucket changes when an earlier state-change/motion
publication has not already occurred. This ensures expiration of
metrics even with a shorter configured timeline. Parent reset and
retirement clear the projections normally; no new devices, network
sessions or persistent raw history. Each panel still renders a
separate texture and computes its own bounded summary.

Reaction policy is stored in Companion source settings, not the
appearance recipe or parent feed. All five reaction types are enabled
within the existing opt-in master switch by default. A bounded combo
step and transient duration scale preserve prior defaults. Disabled
events do not preempt enabled reactions. A changed policy clears the
tracker and seeds a fresh observation; disabled results clear the
previous gameplay reaction. Explicit break rest follows observed
provider state independently of the duration scale. No judgment
events or success semantics are inferred from physical inputs.


### Hold completeness, per-lane cadence and stream activity

The linked HUD registry now has 22 modes. Three additional
analytics projections read the existing detached model. Holds
carry an observed-completeness flag and each lane records the
most recent capacity eviction endpoint. Ordinary captured
press/release pairs contribute full durations for releases
inside the twelve-second window. Initial held seeds, same-state
recovery seeds, reset-held segments and synthetic disconnect/
suspension releases are incomplete. Evdev recovery flags are
retained on both edges; joystick disconnect releases are marked
as synthetic. Existing visual held-state/trail closure behavior
is retained. Tracked occupancy clips all retained hold intervals
to the window, including incomplete intervals; unknown device
state between recovery observations cannot be reconstructed.
The cap is still 256 hold intervals per lane.

The press-history summary uses fixed-size per-lane Welford
moments for consecutive same-lane intervals up to 1 second.
The existing anchored chord groups also feed a stream heuristic:
at least three groups with positive anchor gaps no greater
than 250 ms, longest retained run, current run and group
interval rate. The current run expires after 250 ms from
its last anchor. All measures use the same bounded 2,048-hit
history; cap or capture loss can undercount. No new per-event
queues or statistics heap allocation are introduced. The
analytics-reader publication condition now includes retained
hold history, including held seeds with no press history,
so aging does not freeze these projections. Each panel retains
its own raster and texture.


### Configurable analytics and shared summaries

The linked HUD registry now has 23 modes. The parent settings
select a bounded AnalyticsPolicy (standard, rapid, chord, hold or
custom). Defaults preserve the original 12 s / 20 ms / 250 ms /
1000 ms / 250 ms / 3-group policy. The presentation policy never
changes capture bindings or the original timeline grouping. Retention
remains fixed at 12 seconds, 2,048 press edges and 256 holds per
lane; shorter windows operate on that retained history, so changing
policy does not erase or reconstruct observations.

When an analytics reader is attached, the next detached HUD
publication includes a single immutable InputAnalyticsSummary
containing policy, press/cadence/group/stream statistics, and 32
bounded hold summaries. All seven analytics projections read that
summary directly. A newly attached analytics reader requests a
publication even on an otherwise idle parent. No summary is built
when there are no analytics readers. Detached presentation previews
have a local fallback. The per-publication summary adds bounded
work to the parent tick; it is not an assertion of a wall-clock
speedup or an elimination of separate raster/texture costs.
Group interval moments and nine histogram bins are accumulated
during the existing group scan, using positive anchor gaps up to
the selected stream gap. The final bin includes all gaps >=400 ms.


### Spatial activity and release-aware effects

The registry now includes 24 linked HUD modes. Input activity
map is the eighth analytics consumer. Its heat scale is each
lane's retained count divided by the maximum retained lane
count; zero-count lanes remain idle. The existing group scan
retains a 32-bit mask of the latest group only when it is a
distinct-lane chord within the burst window. A subsequent
single-lane group clears it. The renderer draws a centroid
connection under the configured layout slots and outlines held
or recently grouped lanes. No new event queue, device, provider,
or independent summary scan is introduced.

Decorative trail intervals retain observed completeness, using
the existing Trail flag. Reconciliation invalidates open
intervals, and seeded release closes an open trail. Note
heads/sustains draw observed press heads, bounded interval
bodies and complete-release caps; clipped heads do not reappear
at the far boundary. Release rings use a finite timestamp-based
release envelope and do not request animation while held.
Synthetic/incomplete intervals cannot emit rings. Both are
bounded by the existing per-lane draw limit and clip rectangle,
with no offscreen blur or new texture allocation. Existing
trail effect choices are unchanged.


### Deck-specific controller gestures

The existing Companion pose uses named guitar fret/strum labels
when the guitar deck is selected and neither aiming nor articulated
fingers are enabled. Recognized frets use the left paw and explicit
strum directions use the right; unknown labels retain the spatial
assignment. Drums add two stick gestures and arcade adds fingertip
contact. Stick and strum attack envelopes decay over 180 ms from the
latest press even when held; no repeating strike timer, capture
changes or extra event queue. Rendering uses the existing layout
rectangles and source-local character palette. These dynamic layers
paint after static deck tiles, leaving the bounded keycap cache
independent. The same renderer is used by both CPU raster paths
and the three additional synthetic Workshop preview modes.


### Canonical instrument prop geometry

The exact nine-lane Clone Hero preset (five fret labels, two
strum labels, STAR, WHAMMY and its original five-column layout)
selects a bounded procedural guitar silhouette. Its fixed
presentation rectangles place fret controls along the neck and
the remaining controls on the body. Input identities and
capture bindings are unchanged. All other layouts and modes
fall back to the ordinary deck geometry, including aiming
and individual-finger modes. The Workshop's guitar preview
uses the same canonical layout. Drum pad embellishments use
the existing shared keycap painter, preserving cache parity.
The attack envelope is now (1-t)^2(1+2t), with t=age/180 ms
on [0,1] and zero outside the valid press-age interval.
It is monotone on that interval with zero endpoint slopes.
No new persistent animation state or repeating timer.


### Digital rotary and scratch presentation

Arcade deck recognizes explicit VOL L−/+, VOL R−/+ and SCR−/+
labels (ASCII minus is also accepted). A unique complete pair
must occupy adjacent horizontal or aligned vertical slots.
The left side uses the volume pair preferentially if present;
scratch is otherwise the left-side role. Ambiguous duplicate
or nonadjacent pairs stay as ordinary buttons. Aiming and finger
modes bypass recognition. Valid pairs share the union of their
original control rectangles without moving other lanes. A fixed
two-entry pose derives signed direction from held state or the
most recent press within 180 ms. Opposing held directions cancel.
Held animation cycles once per 900 ms; recent nonheld presses
use a bounded deflection envelope. No persistent angle or
analog velocity is inferred, and older held inputs return to
neutral on release rather than simulating inertia. Left/right
hand roles use the corresponding pair, with a rotating contact
marker. The full keycap cache is bypassed for a recognized rotary
deck because the pair's merged geometry differs from cached tiles.
Two more synthetic Workshop previews exercise the same renderer.


### Source-local controller presentation

Companion presentation snapshots carry ControllerAppearance and
ControllerFinish independently of capture configuration and the
linked parent's raw feed. Automatic keeps prior geometry; Grid
bypasses merged rotary and canonical guitar props. Expanded uses
bounded nonoverlapping rectangles for exact USC and IIDX preset
labels/slots, with the rest of the normal controller behavior
unchanged. Noncanonical grids, articulated fingers and pointer
aiming retain existing layout geometry. Classic keeps the original
chassis colors. Pearl and Neon change the chassis treatment without
replacing input accents. Nonclassic finishes bypass the settled
keycap cache conservatively, because its opaque tiles contain the
classic deck backing; no stale tiles can overwrite a new finish.
The Workshop geometry and finish controls affect synthetic previews
only and are not serialized into portable character recipes.
Joydev axis capture currently emits thresholded digital edges;
this pass does not claim analog encoder angle or velocity support.


### Current calibrated axis observations

Each PadDecoder retains a fixed 32-entry lane-indexed sample array
(axis number, bound direction, signed raw value; invalid until a
matching event is observed). Only valid configured axis bindings
are exposed, independently of digital hysteresis. Existing shared
PadStream initial/recovery events and late-subscriber seeds populate
the array without inventing presses. Disconnect clears it. The
capture worker publishes the array in CaptureStatus only for a ready
pad session, and Companion feeds carry it alongside the lane model.
Parent texture/HUD invalidation ignores analog-only changes, and
linked children compare these samples only if their local analog
presentation is enabled. There is no new device session, raw
event queue or history. Normalization clamps raw/32767 to [-1,1],
including defensive handling of the int16 minimum. Regular keycap
magnitude bars are drawn after settled tile reuse. Matched rotary
pairs require both valid observations, same axis number, opposite
directions and equal raw values; the positive-label binding
determines the sign of a bounded +/-120 degree visual deflection.
The measured marker is distinct from digital rotary animation.
No angle integration, wrap detection or encoder interpretation.


### Explicit relative encoder capture

The CaptureHub resolves explicitly selected encoder paths through
the existing device-identity validation and shares EventInput
sessions with any other configured readers of that event node.
A client requests up to two distinct supported relative channels;
only those channels are accumulated. No keyboard or pointing
device is implicitly selected. The session's RelativeMotion holds
a fixed REL_MAX+1 array and commits pending signed displacement
and absolute travel at SYN_REPORT. A selected channel starts a
new continuity segment when attached after an idle/unrequested
interval or after SYN_DROPPED recovery; incomplete and sync-phase
reports are discarded. Reopened devices receive a new session
identity. Late subscribers receive the current shared channel
segment, not a replay. Removing one reader does not reset a
channel still requested by another. No unbounded sample history
or additional input edges. Accumulators saturate defensively at
2^50 counts. Rate is net packet displacement / elapsed time from
the preceding nonzero report, valid only for positive intervals
up to 250 ms; it is a counts-per-second estimate, not angular
velocity or an indefinitely current instantaneous rate.

CaptureStatus publishes the two channel summaries; normal Overlay
texture/HUD invalidation ignores relative-only changes. Companions
compare relative samples only when locally enabled. The source-local
counts-per-turn scale maps accumulated signed counts modulo the
configured revolution to a visual angle. Valid relative data
takes precedence over measured absolute-axis and digital animation
for recognized arcade pairs; a directional paw gesture expires
after 180 ms, while accumulated orientation persists. Relative
movement contributes to wake/active cadence without adding input
presses. Unavailable channels fall back to prior presentation.
Aiming, finger and separate-grid modes retain existing geometry.
The channel-selection and calibration settings do not alter
capture bindings or portable character recipes.


### Responsive input rate and five-minute peak history

The registry now has 26 linked HUD modes. Rate comparison uses
the ninth shared analytics projection. A bounded reverse scan of
the retained 2,048-edge history considers every valid suffix
younger than 2.5 s. The maximum of count/max(2/3, age in seconds)
is computed separately for aggregate and per-lane observations,
without allocation or early termination at a local maximum.
The exact one-second per-lane counts come from the same scan and
are flagged incomplete if its retained observation cap affects
the lookback. Existing aggregate rolling KPS is displayed from
Model and remains unchanged. Profile thresholds do not alter
these fixed rate windows.

The parent model retains sparse one-second peak buckets (300
visible slots plus at most one future carryover slot), with no
additional raw event history. A new observed press updates the
current bin's maximum using the existing rolling press count;
the next bin also receives the boundary carryover from the subset
of presses still in the window at that boundary. Between presses
the count only falls. Empty intervals are zero. A fixed 300-value
array is rendered with maximum pooling when fewer horizontal
pixels are available. A dedicated peak-history subscriber count
allows one-second aging publications while retained peaks exist,
without extending idle publications for other HUDs. Delayed
delivery beyond the existing model's rolling retention and input
loss can affect observed peaks; they are not a reconstructed
hardware event trace. Both features reset with the parent.

Algorithmic inspiration: UnnamedOrange/osu-kps (MIT), specifically
source/src/kps_calculator.hpp. No upstream renderer or monitoring
backend is copied.


### Independent practice observations

The registry now has 27 linked HUD modes. PracticeTracker lives
on the parent Overlay (not the detached RenderState); only its
small PracticeView is published to linked HUDs. The existing
ordered capture application optionally observes accepted rising
edges and recovery seeds. No second device capture or raw event
log. Session and current-attempt counters maintain compressed
millisecond count bins for one- and three-second rolling windows
(at most 1000/3000 distinct bins respectively, per counter);
expiry is amortized constant time. Peaks measure maximum observed
counts, with three-second count divided by three for display.
Consecutive lane transitions with gaps in (20,250] ms contribute
to switch percentage, excluding near-simultaneous presses and
long gaps. They do not imply hand/finger identity.

Attempt tracking is a parent opt-in that reuses the existing
local provider session, even if no other telemetry panel is
enabled. A completed capture batch is applied to the preceding
observed attempt before processing a changed provider snapshot.
New attempts start at the local observation boundary; delayed
edges before that boundary remain session-only. Continuous
non-playing to playing observations or same-identity rewinds
over 500 ms qualify as observed starts/retries; initial mid-play
attachment, identity changes during play, and provider
discontinuity do not. Capture recovery seeds, queue loss,
readiness/session loss and capture reconfiguration invalidate
record eligibility and split rolling windows. Hiding retires the
attempt; a manual reset or binding-identity change clears both
scopes and records. Only matching results with observed presses
from eligible attempts contribute independent peak1/peak3
maxima; absent results mode/mods may be inherited from the
preceding playing identity, contradictory fields reject the
record. There is no claim of successful completion or ranking.
Map identity is the existing provider map/art identity, mode
and observed mods, bounded to 32 most-recently recorded
combinations per source; no persistent database. Poll and input
delivery timing make these observation boundaries approximate.

Desktop presentation reference: K4zoku/tosu-overlay-qt (MIT)
demonstrates a separate transparent click-through Qt window,
compositor-specific Wayland layer-shell attachment and D-Bus
control. A future Beatprint desktop HUD could consume a
versioned local presentation feed and reuse the native painter
instead of embedding Qt WebEngine in OBS. Neither an external
feed nor desktop window has been implemented in this checkpoint.


### Native split Taiko key surface

The Overlay's taiko-drum style paints one circular drum after the
existing trail loop, not a mascot or imported image. The recognized
four-lane row maps left KAT/DON and right DON/KAT to two half-annuli
and two semicircles. Each sector blends the original observed lane's
press/release strength and flash with its explicit accent (blue/red
fallback). Shape and seam remain fixed so simultaneous hits cannot
move or cover another lane. Original layout slots, counts, trails,
capture and timeline remain independent. Loaded SVG art or
noncanonical positions fall back to individual capsule keys. Linked
Keys only and Input panels reuse the same painter. Captions fit
inside key height when at least 80 pixels; the full Taiko presets
choose 140. No assets, new capture path, or independent animation
timer.


### Selectable Companion circular Taiko instrument

The key overlay and Companion reuse taiko_geometry.hpp for exact
four-lane role/grid recognition and taiko_painter.hpp for the four
independent half-annulus/semicircle paths. The Companion's source-local
Taiko geometry choice applies only to the drums deck with aiming
and fingers disabled. Automatic retains the existing individual
pads. The 360x320 logical scene places the shared drum surface at
(180,252), radius 52, with strike targets at x=135,158,202,225 on
its horizontal centerline. The stick pose maps attack=1 to the
actual sector centerline target and lifts as the cubic attack
envelope decays. There are two paws; each side targets
its newest observed press, with deterministic tie resolution. All four
lanes retain independent held colors and impact envelopes, including
same-side chords. No extra capture or input events. Noncanonical
layouts keep the original pad rig. Circular instruments bypass the
settled keycap tile cache since their geometry is not a set of tiles.
The native key-overlay painter preserves existing dimensions and
colors; the Companion adds a shallow drum body and finish variation.

### December 6 — adaptive circular-drum roll recovery

Each drum lane's feed carries the previous observed press and
whether its latest retained hold corresponds to an observed
press. Both derive from the existing bounded hold history in
constant time (at most two entries inspected). A mismatched
or recovery-seeded hold cannot replay the stale press timestamp.
The circular drum still displays the actual held state.
A same-hand interval is derived from the latest four candidate
timestamps (two per lane), excluding candidates within 20 ms
of the latest press and ignoring unobserved or future samples.
The cubic recovery duration clamps to 55–180 ms, defaulting
to 180 ms without a usable interval. The two hands are
independent. This estimates only recent observed cadence, not
future timing; render sampling can omit intervening strikes.
After recovery the tip moves smoothly toward the neutral inner
face, reaching it by 240 ms. Separate pads and other instruments
retain their prior motion. The Workshop adds synthetic roll
and chord previews for either geometry.


### December 6 — relative encoder motion diagnostics HUD

The 28th linked panel projects both parent RelativeSamples into
small display values containing availability, current recent
direction, net displacement, absolute travel and a fresh optional
packet rate. The same 180 ms recency bound used by Companion
directional gestures gates the displayed direction and rate.
An empty valid channel is ready, a stale or future report is not
presented as current motion, and a balanced recent report is not
idle. Net/travel survive expiry but not loss of the shared segment.
A dedicated encoder-reader subscription count requests a new
immutable parent publication only when the visible display changes
(including recency expiry). No separate device session, input queue,
new timer, or calibration assumption. Encoder-only reports do
not dirty the normal parent texture.

### Native AppBridge ruleset transport

`appbridge_telemetry.cpp` validates complete version-1 Unix datagrams and
publishes immutable `TosuSnapshot` observations through the same worker and
registry as the HTTP/WebSocket providers. The registry canonicalizes the
AppBridge port to zero so sources, HUDs, Companions and the director share a
single endpoint. The native payload retains session, sequence, source clock,
sampled input mask, judgment count, health, beat/phase, audio feature values
and flags while common score, combo, accuracy and misses map to shared fields.
Replay is watching; pause is an explicit flag, not a fabricated break. Session
identity drives reaction continuity, never artwork or practice identity.
No producer-side latency or chart metadata is inferred.

The owned socket is bound only in a private, absolute runtime directory,
never unlinks an existing endpoint, and removes only its own inode on
retirement. Receive polling is cancellable; invalid or duplicate packages
cannot keep an old observation live. The active session expires after 1.5
seconds of no accepted data, allowing another session to take over. Local
tests exercise actual datagrams and the native linked HUD texture.
