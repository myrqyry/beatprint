# Beatprint

Native rhythm-game input overlays, modular linked HUDs, animated companions, character creation,
and optional OBS scene automation. Derived from [Tonetfal/JKPS](https://github.com/Tonetfal/JKPS)
(originally MIT-licensed). Beatprint is licensed under GPL-3.0-only.
The original SFML application is preserved in
the [public JKPS fork](https://github.com/myrqyry/JKPS) and its history;
this repository builds only the native tools.

[**Explore the visual user guide →**](https://myrqyry.github.io/beatprint/) · [Quick start](docs/QUICKSTART.md) · [Build and install](#linux-installation)

[![Beatprint session overview in OBS](site/screenshots/studio.png)](https://myrqyry.github.io/beatprint/)

Actual OBS 32.2.0 with Colorway Osaka Jade: original demo backdrop, synthetic X11 presses, local simulated telemetry, native overlay, linked panels and animated Companion. No personal OBS profile is used.

| Chart context | Character creation | Visual layout |
| --- | --- | --- |
| [![Chart lab](site/screenshots/chart-clock.png)](site/screenshots/chart-clock.png) | [![Character Workshop](site/screenshots/character-workshop.png)](site/screenshots/character-workshop.png) | [![Visual layout editor](site/screenshots/layout-editor.png)](site/screenshots/layout-editor.png) |

The [showcase capture procedure](docs/SHOWCASE.md) explains how to refresh the screenshots; [the user guide](https://myrqyry.github.io/beatprint/#guide) walks through seven practical lessons.

## Native tools

- **Overlay and Linked HUD:** twenty-nine independently placeable panel types,
  including score/judgments, beatmap metadata, recent timing, connection
  health, input balance, chord activity, bursts, lane hold/cadence statistics
  stream activity, rhythm consistency and a spatial input activity map. A visible data-only parent shares capture, model, telemetry and
  artwork with its subscribers.
- **Companion and Character Workshop:** seven procedural species, optional
  mouse/tablet aiming, articulated fingers with visual assignment, activity
  expressions, provider-driven reactions and nineteen synthetic preview modes.
- **Telemetry:** shared tosu v2 WebSocket with HTTP fallback, StreamCompanion
  token deltas and AppBridge native custom-ruleset snapshots, immutable deduplicated observations, bounded retry backoff
  and continuity-aware artwork refresh.
- **Rendering:** synchronous by default; bounded opt-in asynchronous
  raster workers with prewarming and tick-first dispatch, experimental
  shared lanes, indexed text layouts, settled keycap caching and adaptive
  Companion idle cadence.
- **Qualification:** see the revision-specific [CI and local evidence](docs/PERFORMANCE.md#current-verification-reference). Synthetic input and loopback provider tests are not live osu! or hardware latency qualification.

See the [engineering roadmap](docs/ENGINE-ROADMAP.md) for implemented
and remaining audit items and [performance evidence](docs/PERFORMANCE.md)
for measured results, trade-offs and reproduction commands.

## Native OBS source: Beatprint Overlay

Transparent, resizable input visualization with per-key labels, colors
and counts, current/peak/average KPS, a live graph, presets and animated
trails. No desktop capture, SFML window or chroma key is required.
Beatprint is the display name. Existing `jkps.*` source IDs, settings,
file formats, hotkey IDs and installation paths remain unchanged for
compatibility with existing scenes and integrations.

[Native architecture](docs/ARCHITECTURE.md) · [Performance qualification and benchmark runner](docs/PERFORMANCE.md) · [Quick-start guide](docs/QUICKSTART.md) · [Engineering roadmap](docs/ENGINE-ROADMAP.md)

### Continuous integration

[Native OBS qualification](https://github.com/myrqyry/beatprint/actions/workflows/ci.yml) uses the pinned shared [obs-plugin-ci](https://github.com/myrqyry/obs-plugin-ci) engine at `52104c0f51e8c20f41475a10368cd5f61aed5fcc`. The Linux OBS 32.2.0 job requires all 48 named CTests, verifies the staged module and notices, and tests the archived module in isolated OBS. The job produces module-only test artifacts with corresponding source; the standalone Character Workshop is built but is not included in those CI artifacts. These are test packages, not published releases. The [historical native Linux workflow at fd1d6e3](https://github.com/myrqyry/beatprint/actions/runs/49472128373) passed; consult the current workflow for newer hosted results.

### Linux installation

[Quick-start guide](docs/QUICKSTART.md) — setup, binding capture, character controls and automation troubleshooting. A staged, host-compatible Linux archive can be created with `scripts/package-obs-linux.sh build/obs build/packages` after building and testing. It includes a checksum, dependencies and compatibility notes; it is not a universal binary or a published release.

The qualified build targets **OBS Studio 32 / Linux x86_64**, with
XInput 2.1 or newer for automatic X11 input. An explicit Linux event
device backend is available for Wayland and X11; native Wayland
gameplay has not yet been hardware-qualified. Windows and macOS input
backends are not implemented. XWayland alone cannot capture native
Wayland applications.

Build against the libobs and obs-frontend-api SDKs for the installed OBS version. On Debian/Ubuntu
based systems the other dependencies include CMake, a C++20 compiler,
pkg-config, libx11-dev, libxi-dev, libcairo2-dev, libpango1.0-dev, librsvg2-dev (2.46+), libcurl4-openssl-dev, libevdev-dev, libboost-dev (1.70+) and qt6-base-dev (matching OBS Qt major version).
For the isolated integration tests also install libxtst-dev, xvfb and xauth.

```sh
cmake -S . -B build/obs -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/obs
ctest --test-dir build/obs --output-on-failure
cmake --install build/obs --prefix "$PWD/build/obs/stage"
# With OBS closed, copy the staged plugin folder into the native OBS plugin directory.
mkdir -p "$HOME/.config/obs-studio/plugins"
cp -a build/obs/stage/jkps-overlay "$HOME/.config/obs-studio/plugins/"
# Optional: install the standalone Character Workshop executable.
install -Dm755 build/obs/stage/jkps-tools/jkps-workshop "$HOME/.local/bin/jkps-workshop"
```

Restart OBS and add **Beatprint Overlay** from Sources → +. No dock or separate
application is required. A source-specific **Reset Beatprint statistics** hotkey
and a reset button in Properties clear counts and history.

Use **Load key layout** to populate osu! standard, mania 4K/6K/7K/9K,
StepMania/DDR, numpad, a spatial WASD+mouse preset, or controller presets. Edit the comma-separated list to
customize the keys, using an optional colon for a display label:

```
z:K1,x:K2,Mouse1:M1,Mouse2:M2
d:D,f:F,j:J,k:K
Left:←,Down:↓,Up:↑,Right:→
```

### Quick start

1. Add **Beatprint Overlay** in OBS and select a game under **Load key layout**.
2. Match the game's actual bindings in **Inputs and layout** or open
   **Edit visual layout…**. Press a configured input to check its response.
3. Customize **Appearance** and **Animations and trails**; appearance
   presets keep explicit per-input accent colors. Specialized game presets
   load a complete starting layout and visual treatment.
4. Enable only the panels you need in **Statistics and timing**, **Tablet**
   and **Game integration and artwork**. The settings hide controls for
   disabled features and show only the selected telemetry provider's port.
5. Optionally add **Beatprint Companion**, select a character, and choose
   **Follow Beatprint Overlay** to share the overlay's input state. Linked
   companions hide their independent binding and artwork-provider controls.
6. Save and share a layout using **Skin files → Export skin…**.

The input section warns about omitted duplicate bindings, an empty
binding list or invalid grid coordinates before you need to inspect
the OBS log. It does not validate every possible X11 keysym or physical
controller mapping. Hiding irrelevant settings never clears their values.

### Rhythm Scene Director

Open **Tools → Rhythm Setup** for a guided configuration session across
Beatprint, Aftermarket and Timeline. The hub displays the
director's current provider, localhost port, monitoring/automation
mode and last status. Open the telemetry/scene director, Aftermarket
cue triggers or Timeline playback triggers, and return to the hub
after closing each native editor. The original Tools actions remain
available independently.

The hub discovers the optional consumer configuration actions by
their existing exact menu titles. Missing, disabled or ambiguous
actions are unavailable; no additional plugin is required. It does
not enable monitoring, create actions, edit any plugin configuration
itself, or suspend running automation. Each owner editor has its
existing save/cancel and safety behavior. Configure monitor-only
mode in the director when you want to publish game-state events
without automatic scene switching. This is a unified entry point,
not a shared settings file or cross-plugin atomic transaction.


Use **Test connection** to inspect the selected localhost provider and port
or **Detect providers** to probe both standard ports. These probes do not
execute rules or emit automation events. **Quick setup…** fills missing
Any-mode menu/gameplay/results rules from existing scenes; it never
replaces an existing rule. **Dry run…** preflights a selected rule using
the same target validation as execution, without switching or changing
visibility. All draft changes require Save.

Open **Tools → Rhythm Scene Director** in OBS to configure optional
global scene automation, independent of whether any Beatprint source exists
or is visible. It is disabled by default, with no preconfigured actions.
Choose tosu (localhost port 24050), StreamCompanion (20727), or AppBridge (private Unix socket), set a
stable-state delay (0–5000 ms), and add rules using the scene picker.

| State | tosu | StreamCompanion |
| --- | --- | --- |
| Menu | Yes | Listening |
| Song selection | Yes | Combined with Listening |
| Gameplay | Yes | Yes |
| Results | Yes | Yes |
| Watching / spectating | Not separately exposed by the supported state enum | Watching |
| Editor | Yes | Editing |
| Multiplayer lobby | Yes | Not separately exposed |

Standard, Taiko, Catch, Mania, Groove Coaster and Music Diver may have individual rules. AppBridge supplies gameplay and replay/watching observations only; silence is unknown/disconnected, not menu or results. An exact state/mode match takes priority over Any mode. Missing
mode information uses only Any mode. Unknown states, stopped games and
disconnections never trigger scene changes. The default manual override
protection respects manual scene changes until the next known state/mode.
Reconnecting to the same state does not reapply a consumed rule.

Each rule can switch the program scene, use the normal OBS transition
or choose an explicit transition and duration, and show/hide multiple
top-level scene items (including groups). Visibility-only rules act
only if their target is already on program. Scene UUIDs, scene-item
IDs and source UUIDs prevent accidental name-based retargeting. All
targets are checked before applying actions; missing targets skip the
rule. Transitions are identified by type and name because OBS recreates
built-in transition UUIDs at startup. Re-select a renamed transition.
A temporary scene transition override leaves the previous global and
scene-specific transition settings intact.

Rules persist with their OBS scene collection. Automation pauses in
Studio Mode and while editing rules, and stops on collection changes
or shutdown. No game modification, status text file, or Python runtime
is needed. The director subscribes to the shared local telemetry session for its
provider and port (or the single AppBridge endpoint), independently of source visibility. It does not
request artwork or map graphs.

To drive other plugins without scene switching, enable **Monitor
game-state events for other plugins (without scene switching)**.
Monitoring and scene automation are independently opt-in. The same
stable-state delay debounces the observation stream; lost telemetry
publishes an unavailable event immediately.

For other native plugins, the global libobs signal
`jkps_game_state_changed(int state, int mode, bool connected)` reports
observed state/mode changes and disconnections while automation or monitoring is
active. State values are 0 unknown, 1 menu, 2 selection, 3 gameplay,
4 results, 5 watching, 6 editor, 7 multiplayer. Modes are -1 unknown,
0 Standard, 1 Taiko, 2 Catch, 3 Mania. This is an observation signal,
not a notification that a scene action succeeded. The optional consumers are available in
[Aftermarket](https://github.com/myrqyry/aftermarket) (Tools → Aftermarket
Rhythm Cue Triggers, run saved Cue Deck sequences) and
[Timeline](https://github.com/myrqyry/timeline) (Tools → Timeline Rhythm
Triggers, start/stop playback). Both are independently disabled by
default, use state/mode matching, and do not retrigger on repeated
states or reconnects to the same state. The event is emitted on OBS's
GUI thread; consumers queue their actions to avoid reentrancy.

The opt-in frontend test uses a temporary OBS configuration, synthetic
localhost tosu data and the OBS WebSocket API to exercise actual scene
switching, mode precedence, item visibility, saved rules across restart,
transition isolation, manual override, disconnect and Studio Mode:

```sh
cmake --install build/obs --prefix "$PWD/build/obs/stage"
python3 obs/tests/director_frontend.py \
  "$PWD/build/obs/stage/jkps-overlay/bin/64bit/jkps-overlay.so" \
  "$PWD/build/obs/stage/jkps-overlay/data"
```

To additionally verify the real Aftermarket and Timeline consumers,
append the paths to their built .so files and Timeline's data directory,
in that order, to the same command. The fixture creates temporary rules,
a saved cue, and a scheduled Timeline scene action.

Requires OBS 32, xvfb-run and Python websocket-client for this optional
test only. The standard CTest suite also verifies the policy, provider
parsers and actual libobs scene-item actions.

### Beatprint Linked HUD

For a quicker initial layout, open the parent Overlay properties and
choose **Inputs and layout → Set up linked HUD panels…**. Select a scene
where that parent is already present as a visible top-level item, then
select the panels to create. The wizard skips existing direct linked
panels and marks unconfigured optional data features unavailable.
New sources are stacked at the upper-left of the canvas, scaled down
together if necessary to fit. This is an initial placement, not a
collision-free arrangement around other scene items.

The parent remains unchanged unless you explicitly check **Make the
parent data-only (all scenes)**. That setting affects every scene using
the parent, not just the selected scene. Existing scene items and
their transforms are preserved. The wizard never switches scenes or
enables telemetry/device features automatically. Nested group/scene
items are not discovered by this initial wizard.


Add **Beatprint Linked HUD** from Sources → +, select an existing
**Beatprint Overlay** as Data source, and choose a panel. Add as many linked
sources as needed, and move/scale them independently in the OBS canvas.

The Data source status explains whether a parent needs to be created,
selected, shown, or restored. **Refresh data sources** discovers added,
renamed and removed Overlays without replacing the chosen UUID, including
an unavailable saved parent. Visibility is checked when opening,
selecting or refreshing the properties, not continuously. The existing
setup wizard and parent-owned capture and history remain unchanged.

| Panel | What it displays |
| --- | --- |
| KPS / statistics | Current, peak, average and total inputs |
| KPS history | Parent's rolling activity graph |
| Tap timing | Input timeline and optional reference grid |
| Hold duration | Per-input held intervals |
| Keys only | Parent's keycaps, labels, SVG assets and counters without trails |
| Trails only | Parent's trails without keycaps |
| Keys and trails | Complete input grid |
| Game telemetry | Provider-reported game metrics and hit errors |
| Beatmap timing / difficulty | Provider strain, timing and playback cursor |
| Tablet | Position, pressure and proximity from the selected parent device |
| Now playing card | Beatmap information and cover art |
| Artwork only | Beatmap cover art |
| Judgment counters / score | Reported score, best achieved combo, 300/100/50, miss, Geki, Katu, slider breaks and current combo |
| Beatmap metadata | Song, artist, difficulty, mapper, reported stars, BPM and map combo |
| Recent timing summary | Mean signed error, population standard deviation and early/zero/late counts from the latest reported samples |
| Provider connection health | Shared transport/data state, observation and repeat counts, acquisition attempts, failures and retry interval |
| Input balance | Per-lane observed press count and share during the last 12 seconds |
| Chord activity | Distinct-lane 20 ms groups, chord share, widest chord and consecutive same-lane presses |
| Input bursts | Recent and peak rolling 250 ms press counts within the last 12 seconds |
| Lane hold statistics | Complete-hold mean, population SD, maximum, sample count, current tracked hold and down-time proportion |
| Lane cadence | Same-lane press-to-press mean, population SD and interval count (gaps up to 1 second) |
| Stream activity | Current and longest runs of at least three input groups, with positive group gaps up to 250 ms, and current groups/second |
| Rhythm consistency | Mean and population SD of qualifying input-group intervals, with a nine-bin histogram |
| Input activity map | Parent layout, relative lane activity, press counts, held outlines and latest observed chord connections |
| Rolling / sensitive KPS | Exact existing aggregate rolling count, responsive rate estimate and per-lane comparison |
| Five-minute peak KPS history | Rolling KPS maxima in 300 one-second slots, including the current partial second |
| Practice statistics | Session and observed attempt counts, rolling 1s and 3s peaks, lane-switch rate, per-map in-memory records |
| Relative encoder motion | Independent left/right channel status, signed net counts, absolute travel and recent packet-rate estimates |
| Chart clock / calibrated input estimate | Optional conditional rate, beat-grid and covered chart-relative input grouping; physical metrics remain separate |

The four telemetry-detail panels require the parent to enable a telemetry
feature. Counts retain provider terminology (judgment meaning varies by
game mode); missing values are shown as dashes, not inferred as zero.
Recent timing uses up to 64 reported hit errors, not physical key timing
or a whole-map unstable rate. Connection health is sampled twice per
second only while a connection panel is linked. It reports acquisition
attempts (HTTP requests or WebSocket sessions), valid observations,
identical full observations, and failed requests/ended sessions; it
does not diagnose provider internals or log payloads.

The nine recent physical-input analytics panels require configured parent
bindings but no telemetry or timing-panel opt-in. They reuse at most
2,048 recorded press edges within the last twelve seconds. A cap
warning identifies incomplete retained history. Chords use an anchored
20 ms inclusive window: a repeated lane or a press outside that window
starts a new group. Groups crossing the history boundary are clipped.
The peak burst is the largest retained press count in an open-left,
closed-right 250 ms window; it is not sustained KPS. Counts are observed
inputs, not chart judgments or a claim of perfect capture under loss.
The parent reset clears these metrics.

Under **Linked input analytics** on the parent, select Standard
(the defaults described in the table), Rapid tapping (8 s history,
12 ms chord window, 150 ms burst, 750 ms same-lane gap, 180 ms
stream gap), Chord-heavy (12 s, 35/250/1000/300 ms), Long holds
(12 s, 20/500/1500/400 ms), or Custom thresholds. These are
heuristic starting points, not calibrated game timing standards.
Custom controls apply only to the Custom profile: history 2–12 s,
chord 1–80 ms, burst 50–1000 ms, same-lane gap 100–2000 ms,
stream gap 50–1000 ms and minimum run 3–16 groups.
Named profiles use three minimum groups. Changing a profile
recalculates retained history without resetting the input model.
All nine panels share one immutable summary per parent publication.
The manual tap timeline and hold timeline settings are independent.
Enable the optional [chart clock estimate](docs/CLOCK-CALIBRATION.md) for a separately labeled chart-relative view.
Rhythm consistency plots positive group-anchor intervals up to the
configured stream gap: eight 50 ms bins from 0 through 399 ms and
an overflow bin at 400 ms or more. Bars are relative to the largest
bin count, and the sample count and interval statistics are shown.
This describes retained observations, not a timing grade.

The Input activity map uses the parent's actual configured slots,
including multirow layouts, empty spaces and wide keys. Activity
shading is relative to the most-pressed lane in the selected
history window, not a calibrated pressure reading. Outlines
identify held lanes or lanes in the latest distinct-lane chord.
The connections disappear when a newer single-lane group arrives
or the latest group ages beyond the configured burst window.
Connections represent grouped observations, not chart judgments.

Rolling / sensitive KPS compares the existing one-second count
with an intensity estimate: the maximum of N / max(2/3, elapsed
seconds) across every retained press suffix younger than 2.5 s.
Each lane has its own estimate; the aggregate is computed directly
rather than summing the independent lane estimates. The fixed
rate window is independent of the selected analytics profile.
The recent 2,048-edge cap can truncate estimates and per-lane
counts, which is explicitly indicated. Existing KPS and session
peak calculations remain unchanged.

Five-minute peak KPS history retains one-second maxima from the
observed rolling count, plus carryover at the next second boundary.
It preserves peaks between rendered frames, without retaining five
minutes of individual presses. The latest partial second is at the
right; empty intervals are zero. The graph uses maximum pooling
on narrow widths rather than dropping short peaks. Parent reset
clears both new panels. Input loss and substantially delayed
delivery can affect these observed values.
Inspired by [osu!kps](https://github.com/UnnamedOrange/osu-kps)
(UnnamedOrange, MIT); the bounded implementation independently
evaluates every candidate instead of relying on upstream's early
termination heuristic.

Practice statistics keeps a separate session summary and the
current or last observed attempt. Peaks are the maximum observed
count in rolling one-second and three-second windows (the latter
divided by three for a rate, not a guarantee of sustained speed).
Lane switches compare consecutive observed presses separated by
more than 20 ms and at most 250 ms; near-simultaneous transitions
and longer gaps are excluded. This does not infer hand or finger
identity, fatigue, or gameplay accuracy.

Enable **Track beatmap attempts in practice statistics** under
Linked input analytics on the parent to use its existing local
telemetry provider. An observed gameplay entry or rewind resets
only the attempt counters, not the session or earlier map records.
Connecting mid-play creates a partial attempt. Records require
an observed start/retry and matching results, with at least one
observed press and no known capture gap. The result may be a
failed play, not a completed or ranked score. Records retain
independent peak values per provider-reported map identity,
mode and mods for the last 32 recorded combinations in memory.
They are neither persisted to disk nor official personal bests.
The parent manual reset clears them all. Hiding the parent,
device recovery, or provider discontinuity invalidates an
interrupted attempt's eligibility. Observation and delivery
latency can shift boundaries relative to actual game time.




With the default profile, lane hold statistics reuse up to 256 hold intervals per lane.
A completed sample requires both observed edges, not a recovery
seed, reset-held interval, synthetic release or device disconnect.
Completed samples are selected by release time within 12 seconds
and retain their full observed duration. The down-time bar clips
tracked held intervals to the last 12 seconds; incomplete intervals
can contribute to this bar, so it is not guaranteed physical
occupancy during a capture gap. A cap warning marks missing
retained hold history. Same-lane cadence includes consecutive
retained press intervals up to 1 second (including zero at clock
resolution); longer gaps separate runs. Stream activity uses the
same distinct-lane groups as chord activity, with at least three
groups and positive anchor gaps up to 250 ms. Current stream
activity expires after 250 ms from its last group anchor. Groups
per second describes observed input grouping, not song BPM,
chart objects or judgments. Population SD is shown only with
at least two samples. None of these summaries reconstruct missing
input during a capture interruption.

Non-grid panels have their own width control (240–1600 pixels); height
and visual settings follow the parent. Grid panels inherit its layout,
dimensions, accents, animation and SVG artwork, and can be scaled using
OBS's scene-item transform. Each source has its own raster and texture.
The source IDs for the original overlay and companion are unchanged.

For a fully modular layout, enable **Inputs and layout → Data-only
parent (transparent)** on the parent Overlay. It becomes a transparent
1×1 source with no raster/texture output while continuing to capture
and publish data. **Keep its visibility eye enabled** in an active
scene. Alternatively, keep the regular parent drawing selected panels
and use Linked HUD for additional pieces. The parent's reset button
and hotkey clear shared input history for every linked panel.
Changing the parent's name does not break the link (it is UUID-based).
Only regular Overlays may be parents; chained/cyclic HUD links are not
supported.

For game telemetry, map timing, tablet or artwork, enable the
corresponding feature and select its provider/device on the parent.
Use the data-only parent mode if you want these features without their
combined overlay pixels. A linked HUD does not create an independent
capture subscription, telemetry poller or artwork request. Missing,
hidden or deleted parents show an unavailable message rather than
capturing independently. After a link has resolved, hiding the parent
retains the panel's last dimensions but clears its old data. Hidden
inputs are not replayed when capture resumes.

The parent publishes one detached snapshot when linked HUDs need it;
input/settings/provider changes trigger a fresh snapshot, moving
visualizations update at approximately 30 Hz when needed, and idle
static state reuses its last snapshot. The linked panels use the native
synchronous renderer even when the experimental async overlay mode is
enabled. Each panel retains the same immutable parent publication,
including input history and SVG data; only its own presentation
settings are projected. Graph and rhythm-statistic scratch storage
is bounded and normally requires no heap allocation. Each panel
still costs its own raster and texture upload, so splitting every
panel is not a proven CPU optimization. No additional physical
input or network capture is needed.

### Beatprint Companion

Add **Beatprint Companion** as another native OBS source. It is a transparent
procedurally drawn mascot, with animated paws, input-directed gaze, a
moving tail, blinking, chord feedback and optional sleep after twelve
seconds of inactivity. The miniature controller follows the configured
grid and spans, with all key states and accents visible even during
larger chords. Paws follow the most recent active input on each side.
It does not claim to reproduce actual physical fingering or in-game judgments.

Choose **Follow Beatprint Overlay** to reuse a visible regular Beatprint source's
input timestamps, layout, per-key colors and resolved artwork accent.
Links use OBS source UUIDs, so renaming the source is safe. A hidden or
deleted linked source leaves an unavailable indicator and clears its
controller; it never silently falls back to independent input capture.
The link shares a bounded state snapshot and does not open a second
keyboard/controller connection or telemetry poller.

Alternatively choose **Independent inputs** and configure its own
bindings, game preset, controller identity or index, layout and optional local artwork
accent provider. The keyboard, drum-pad, arcade and guitar-deck styles
use the same logical layout. Taiko and guitar/arcade presets select
matching deck treatments automatically. Drum pads animate held sticks
with a short press-triggered strike and recovery; arcade buttons use
a fingertip contact gesture. Guitar decks recognize the preset's
GREEN, RED, YELLOW, BLUE and ORANGE fret labels as left-hand targets
and STR ↑ / STR ↓ as right-hand directional strums (STR UP/DOWN and
Strum up/down are also recognized). Other labels use spatial
assignment. These are visual roles, not a controller protocol or
chart integration. Individual-finger animation or pointer aiming
takes precedence over these deck-specific gestures. A held input
does not continuously retrigger a strike or strum.
The canonical nine-control Clone Hero layout has a horizontal
guitar silhouette with a neck, five fret buttons, strings, bridge,
two directional strum buttons and STAR/WHAMMY controls. It is
selected only for the exact preset label order and grid, with
aiming and individual fingers off; custom layouts keep their
compact deck geometry. Drum pads have layered rims, highlights
and small mounting details. The strike/strum recovery follows
a bounded 180 ms cubic envelope, with zero endpoint slopes.

The Arcade deck also recognizes adjacent directional pairs from
the Sound Voltex / USC preset (VOL L−/+, VOL R−/+) and IIDX
preset (SCR−/+). Each pair becomes a shared rotary knob or
scratch platter with signed animation and matching paw contact.
Held directions rotate at a fixed presentation rate (one revolution
per 900 ms); opposing held directions cancel. Recent taps briefly
deflect the indicator before returning to neutral. These are digital
key-driven gestures, not measured encoder angle or angular velocity.
Nonadjacent or ambiguous pairs retain separate buttons; aiming and
individual-finger modes retain their normal geometry.

Under **Performance animation**, Controller geometry offers
Automatic (existing geometry), Grid (separate controls),
Expanded instrument, and Taiko drum (4 inputs). Grid keeps each lane as a separate control;
Expanded enlarges the paired volume knobs or scratch platter on
the exact USC or IIDX layout respectively, without changing
capture bindings. All noncanonical layouts retain their normal
geometry. Controller finish offers Classic, Pearl and Neon
chassis treatments. These are source-local choices, including
for linked Companions; they do not edit the parent or the
portable character recipe. Automatic / Classic is the default.
The Workshop includes independent preview-only geometry and finish
selectors to try combinations before setting the live source.

For the drum deck, choose **Taiko drum (4 inputs)** to give the
Companion one circular drum instead of four separate pads.
It shares the native Taiko key overlay's sector painter: left
and right KAT rims and DON faces light independently. The two
stick tips aim at their respective actual sectors and lift
after each observed press. Each sector has its own finite impact
mark, so chords on the same side still show both hits; one paw
targets the most recent press on that side (lane order breaks
equal-time ties). Held inputs stay highlighted without repeated
stick impacts. During rapid rolls, circular-drum recovery adapts
to the last observed same-hand interval (55–180 ms), ignoring
near-simultaneous hits within 20 ms when estimating cadence.
The stick relaxes toward the inner face over the remainder of
the 240 ms pose window. Recovery-seeded held states may light
a sector, but do not replay an old stick impact. Automatic
retains the existing four-pad deck.
The matching four-lane Taiko row is required; aiming, individual
fingers and custom layouts retain their original geometry.
Linked Companions select their geometry locally, independently
of the parent's key-overlay appearance. In Character Workshop,
choose Drum strikes, Drum roll or Drum chords and switch Controller geometry between
Automatic and Taiko drum to preview both.


**Show measured controller axis deflection** in Performance
animation optionally displays the latest calibrated joydev
position for configured PadAxis bindings, independently of their
digital press/release thresholds. Ordinary lanes display a
directional magnitude bar; a recognized rotary pair mapped to
opposite directions of the same physical joystick axis displays
a bounded signed deflection rather than synthetic continuous
rotation. Other pairs retain digital feedback. Values are clamped
to [-1,1] using the documented joydev range and no additional
software dead zone is applied. Disconnects clear measurements.
Linked Companions inherit only the parent's configured axis
samples. No new devices are opened, no raw sample history is
retained, and the setting defaults off. Measured axis deflection
is not encoder angle, angular speed or relative scratch travel.

For genuine relative movement, use **Relative encoders (optional)**
on an Overlay, or the independent Companion's encoder device
settings. Select an explicit /dev/input/eventN or persistent
by-id/by-path event-device link and the reported EV_REL channel
for each side: REL_DIAL, REL_WHEEL, REL_HWHEEL, their high-resolution
wheel variants, or REL_X / REL_Y. A blank device or disabled
channels opens no encoder session. Only select channels from the
intended controller; do not select both legacy and high-resolution
reports for the same wheel. Duplicate channel selections use the
left side only. No permissions are changed.

Enable **Show relative encoder motion** under Performance animation
on the Companion and set counts per visual turn for each side
(1–65,536; initial value 120 is a starting point, not hardware
calibration). The recognized VOL L−/+ and VOL R−/+ or SCR−/+ arcade
pairs display actual accumulated movement from the selected channel,
with a recent directional gesture. The displayed angle is relative
to the beginning of the shared channel's continuity segment; it is
not absolute shaft orientation. Opposite movement cancels net
displacement but contributes to total travel. A stationary dial
retains its orientation. Relative motion takes precedence over
absolute-axis deflection and digital animation when available.
On loss/disconnection the position is invalidated and the existing
presentation fallback applies. Linked sources never open their own
encoder device. All three presentation paths remain opt-in where
appropriate; no relative motion is converted to additional key
presses, and no raw movement history is stored.

The **Relative encoder motion** Linked HUD exposes both selected
channels without opening another device. It shows the configured
channel, disabled/unavailable/ready/idle state, recent positive,
negative or balanced movement, signed net counts and total travel
within the current continuity segment. The signed packet-rate
estimate is shown only while the latest report is less than 180 ms
old and its interval is valid. After that the rate becomes unavailable
rather than inventing zero speed. Net displacement and total travel
remain visible until a device or continuity reset. No calibration,
physical shaft angle or separate key presses are inferred by the HUD.





 Existing regular overlays can
reload a preset or preserve their current layout. Coat and eye colors,
label visibility, idle sleep and render size (50–200%) are editable
on the companion.

#### Pointer aiming

Open **Pointer aiming** and select the left or right paw. The miniature
deck reserves one half for the pen and the other for configured tapping
lanes; the tapping paw follows the newest active lane. In independent
mode select an explicit readable pressure-capable evdev pen device.
In linked mode enable the tablet on the parent Overlay; the Companion
inherits its latest raw position, pressure, contact and proximity, and
does not start another input session.

Crop boundaries are percentages of the raw normalized device axes,
applied before clockwise rotation (0, 90, 180 or 270 degrees). Out-of-area
positions clamp to the edges; inverted/zero-width crops are constrained
to a minimum one-percent interval. Pressure affects contact rendering;
hover keeps the character awake. Leaving proximity returns the aiming
paw to rest. Tablet mode reads only its selected pen device; neither
mode moves the cursor, configures a driver or maps game coordinates. Existing recipes
and deck styles remain intact; aiming is off by default.

Select **X11 mouse cursor** instead of **Tablet pen** for mouse play.
In independent mode the selection explicitly enables cursor sampling;
in linked mode enable **Share X11 cursor position with linked
Companions** under the parent Overlay's Tablet and linked aiming
group. Mouse coordinates refer to the default X11 screen, not a
game window; crop/rotate the normalized screen area as needed.
The mouse returns to rest after 1.5 seconds without motion or a
primary button held. Button feedback is binary, not pen pressure.
Sampling is shared across opted-in visible sources at a nominal
16 ms interval, without screen capture, raw key subscriptions for
pointer-only clients, or motion history. Native Wayland mouse aiming
is not supported; there is no silent XWayland fallback.

#### Performance animation

Enable **Animate individual fingers** to use four independently
animated digits per tapping paw. Each digit follows its own current
target, with held and recent-tap feedback. Leave **Finger assignments**
empty for automatic allocation by lane order and deck side, or enter
comma-separated assignments such as `L1,L2,R1,R2` in the configured
lane order (parent order when linked). Tokens `auto`, empty entries
and invalid entries use automatic allocation. With pointer aiming,
the aiming hand is reserved and its assigned lanes use the tapping
hand instead. More than four lanes on one hand can reuse digits;
when two lanes share a digit, a held lane wins, then the newest tap.
All keycaps still show their actual state independently.

For visual assignment, independent Companions can use **Edit visual
layout…**: select a key on the grid and choose Auto or a finger
from the Finger picker. Linked Companions can enable individual
fingers and choose **Assign linked fingers visually…** under
Performance animation. That dialog shows the parent's grid but
only edits the Companion's assignments. Both paths support undo,
redo and cancel; independent removal/addition keeps the mapping
aligned with the remaining lanes. A concurrent change to the
parent's layout or the Companion's mapping rejects a stale apply.
Assignments remain lane-order based if the parent is changed
after the dialog is closed.

**Playing expression strength (%)** adds activity-driven focus:
stronger eye narrowing, eyebrows, cheek color and body movement.
It uses current input/pose energy, not guessed game judgments or
detected emotions. Both options default off, preserving existing
source settings and character recipes.

All seven species have small idle and sleeping motions: breathing
and ear/tail movement for mammals, belly breathing for the frog,
gill/fin motion for the axolotl and antenna/status-light motion for
the robot. Idle motion fades with playing activity. Awake idle motion targets
a 100 ms redraw interval, sleeping motion 250 ms, and active input
or transient reactions 33 ms. Input edges, visual feed changes and
state transitions bypass this cadence; the OBS texture is still drawn
on every video frame. Expression strength
also changes mouth posture, and the telemetry reactions use distinct
smiling, startled and resting mouth shapes. These are procedural
presentation effects, not inferred player emotions.

**React to osu! telemetry** is a separate opt-in performance option.
Independent Companions select their local provider under Independent
telemetry and artwork; linked Companions consume the parent's latest
telemetry observation. Enable the parent's **Share game reactions with
linked Companions** if it is not already collecting game telemetry
through another panel or artwork feature.

By default, the character reacts to the highest newly observed 100-combo milestone
per attempt, increases in the provider's miss and slider-break counters,
and an observed playing-to-results transition. Both providers support
resting during explicitly reported breaks: StreamCompanion's
`isBreakTime` and newer tosu's `beatmap.isBreak`. tosu uses the
documented `play.hits.0` and `play.hits.sliderBreaks` counters.
Missing fields remain unavailable, not zero. A results reaction does not
assert a successful clear, and a slider break is not a miss.

With reactions enabled, choose which reaction types to display:
combo milestones, misses, slider breaks, explicit breaks and
results. The combo interval is configurable from 25–1000 (default
100), and transient duration from 50–200% (default 100%).
Explicit rest still follows the provider flag rather than the
duration slider. Changes rebaseline observations without replay.

The first observation after activation, map change, retry or connection
loss seeds counters without replaying previous events. Reaction
animations expire; break-period rest follows the explicit provider flag.
These are sampled observations, not individual judgment events, and
intermediate events between samples can be missed. No new capture
connection is opened for a linked Companion.

#### Character Workshop

Open **Beatprint Companion → Character → Open Character Workshop…** to edit
the character using a live, synthetic-input preview. The built-in gallery
renders the same seven species and controller geometry as the native
OBS source. Try idle, individual paws, alternating taps, chords, sleep,
individual fingers, mouse/tablet aiming, combo milestones, misses,
slider breaks, break periods, results, drum strikes, guitar strumming,
arcade buttons, rotary controls and turntable scratch without opening an input
device or contacting a telemetry provider. In aiming previews, move
over the preview to direct the paw; left-click simulates contact
(tablet pressure is a fixed synthetic value). When the cursor leaves,
automatic motion resumes. These preview choices do not change the
source's input settings or recipe. Edit species,
markings, accessory, independent component colors, head/ear/body/paw/tail
proportions and the built-in accessory's position, scale and rotation.
The draft has bounded undo/redo. Apply changes only when ready; Cancel
leaves the source unchanged.

**Export recipe…** writes a portable `.jkps-character` JSON v1 file
containing the exact resolved appearance. It contains no device bindings,
provider settings, file paths, image assets or executable code. Save to
library stores a content-addressed copy under
`$XDG_DATA_HOME/jkps/characters` (normally
`~/.local/share/jkps/characters`); Library searches up to 128 recent
recipes with renderer-generated thumbnails. OBS stores the applied recipe
directly with the source, so exporting or moving the file does not affect
the existing scene. Selecting a different Character preset returns to
the original preset controls; the Workshop recipe remains available.

The same editor is available without OBS running:
```sh
./build/obs/obs/jkps-workshop
```
The staged Linux package contains `jkps-tools/jkps-workshop`. It uses Qt6,
Cairo and Pango, not an OBS source, browser, or telemetry connection.
Export a recipe there and open it in the companion's Workshop.

Inspired by [KuroCat Workshop](https://github.com/chanke17/KuroCat-Workshop).
**KuroCat colors…** imports a bounded v1 `.kurocat` palette into our
native cat geometry, mapping supported head/body/iris/ear/paw/tail/belly
and accent colors. Alpha is discarded for these opaque components.
It is explicitly a **partial palette conversion**, not a KuroCat renderer
or full skin importer. Textures, vector regions, arbitrary decorations,
shape rigs and painting layers are not converted. No upstream code or
community artwork is bundled.

**Photo colors…** uses bounded local PNG/JPEG/WebP decoding, alpha
filtering and deterministic weighted OKLab clustering to suggest a coat
and secondary belly color from a cropped photo or transparent drawing.
It does not identify the animal, remove an opaque background, infer
iris color, recover markings or reconstruct a rig. The original photo
is not stored in the recipe.

In regular Beatprint Overlay properties, **Appearance → Import KuroCat
keyboard colors…** accepts the v1 `.kurokb` / keyboard JSON palette
subset (key, accent and dark-text preference), preserving alpha,
explicit per-input accents, binding and geometry. Other keyboard
materials and geometry are not imported.

#### Characters and seeded creator

The seeded creator offers **Shuffle character**, **Previous / next
character** (swap the current and previous seed) and **Copy seed**.
These preserve your explicit marking, accessory and color overrides.

The **Character** menu includes Classic cat, Marshmallow rabbit, Ember
fox, Honey bear, Moss frog, Bubble axolotl and Pixel robot. These
are distinct procedural silhouettes (ears, gills, tails, face shapes
and robot visor), not recolored copies. Each uses the same input
controller and paw animation. Select **Seeded character creator**
and enter a name or number to reproducibly generate a species,
coat and eye palette, markings, accessory and proportions.
The v1 generator uses a fixed FNV-1a hash of the first 128 UTF-8 bytes
of the seed and stable integer mixing, without network access or a
random-number dependency. The same seed reproduces the same recipe;
animation still depends on live inputs and elapsed time.

Use **Markings** to select none, blaze, spots or stripes, and
**Accessory** to select none, bow, headphones or antenna.
Automatic selections use the preset or seed's own values.
Enable **Override preset coat and eye colors** to use custom colors;
Classic cat always retains its original user-configured colors.
Settings are saved with the OBS source; this is a parameterized creator,
not a general-purpose mesh editor or KuroCat skin importer.

The companion redraws at roughly 30 fps during activity and
10 fps while idle, only while visible; actual gameplay cost is not
benchmarked.

Inspired by the native procedural mascot approach of
[KuroCat](https://github.com/chanke17/KuroCat). Beatprint Companion uses
original Cairo geometry and its existing configured-input model,
not KuroCat code, bundled assets, desktop capture or a browser.
Full KuroCat skin compatibility, native Wayland mouse tracking, analog controller
poses, rigged character assets and optional audio are not implemented.
The companion controller is a miniature input deck, not a full
game-specific character rig. All characters use bounded procedural
Cairo geometry without loading image assets.

### osu!taiko and osu!catch presets

Select one of these from **Load key layout**. These presets fill editable
input and presentation settings, not the game's own bindings.

| Preset | Inputs, in binding order |
| --- | --- |
| osu!taiko · Z X C V | Z (left kat), X (left don), C (right don), V (right kat) |
| osu!taiko · D F J K | D (left kat), F (left don), J (right don), K (right kat) |
| osu!catch · arrows + Shift | Left, Right, left Shift (dash) |
| osu!catch · Z X + Shift | Z (left), X (right), left Shift (dash) |

Taiko uses **one split drum face** rather than four separate keycaps:
left/right center halves light red for DON and left/right half-rims
light blue for KAT. All four inputs react independently, including
chords. The circular silhouette has transparent surroundings.
The presets select **Taiko drum (4 inputs)** and a 140-pixel key
height, with sparks, individual press counts, a KPS graph and a
color-matched tap timeline. Existing sources can select that Key
style without changing bindings. Use a linked **Keys only** HUD
for the drum without trails or statistics; disable Counts to
omit the count row. The style expects KAT L, DON L, DON R, KAT R
in a single four-lane row (KA aliases accepted); custom layouts
and loaded SVG artwork retain individual capsule keycaps.
The press/release fade and flash apply independently within each
sector; geometric key motion remains for individual capsules. Catch uses a compact left / wide dash / right layout,
bounce animations, ribbon trails, distinct movement/dash colors and a
six-second hold-duration timeline.
Its tap-rate graph and individual counters start disabled because
movement is sustained rather than a series of discrete note hits.
The **Timeline shows held durations instead of tap marks** setting
is also available independently for other layouts. Completed and
ongoing holds are shown as duration bars, even when decorative key
trails are disabled. Hold history is limited to 12 seconds and 256
intervals per key; seeding an already-held key begins its displayed
interval at observation time without adding a press to the statistics.
The hold setting is preserved in portable skins. Other layout presets
switch back to tap markers. All layout and appearance settings remain
editable after loading; telemetry and artwork settings are not changed.

These presets visualize physical inputs, not in-game drum judgments,
fruit catches, hyperdash state or catcher position. Default bindings
follow the official [Taiko controls](https://osu.ppy.sh/wiki/en/Game_mode/osu%21taiko)
and [Catch controls](https://osu.ppy.sh/wiki/en/Game_mode/osu%21catch).
For alternative controls (including mouse dash), edit Inputs to match
your own game settings.

### Additional rhythm game presets

The key-layout picker also includes the following editable starting
configurations. The preset catalogue lives in `obs/game_presets.hpp`
and is checked for unique input bindings, valid geometry and colors.
Presets marked **map keys** are suggested keyboard arrangements:
configure the game to match, or edit Beatprint's Inputs field to match your
existing settings.

| Game / family | Keyboard arrangement | Overlay treatment |
| --- | --- | --- |
| [Unnamed SDVX Clone / Sound Voltex](https://github.com/Drewol/unnamed-sdvx-clone#controls) | W/E and O/P lasers, D/F/J/K BT, C/M FX (USC defaults) | Three rows of cyan/magenta directional controls, BT buttons and wide FX buttons; hold timeline |
| [Clone Hero](https://wiki.clonehero.net/books/clone-hero-manual/page/controls) | A/S/J/K/L frets, Up/Down strum, H star power, semicolon whammy (keyboard defaults) | Colored frets, separate strum and utility row, hold timeline |
| [Muse Dash](https://musedash.fandom.com/wiki/How_to_play_guide_for_Muse_Dash) | D/F air, J/K ground | Two colored attack rows, pulse and hold timeline |
| Pump / OutFox single | Numpad 7/9/5/1/3 | Spatial five-panel pad |
| Pump / OutFox double | Q/E/S/Z/C and U/O/K/M/period | Two spatial five-panel pads |
| DDR / ITG single | Arrow keys | Spatial four-panel pad |
| DDR / ITG double | A/S/W/D and J/K/I/L | Two spatial four-panel pads |
| Quaver / Etterna 4K | D/F/J/K | Four hold-aware lanes with trails |
| [Quaver 7K](https://quavergame.com/docs/gameplay) | S/D/F/Space/J/K/L | Seven hold-aware lanes with trails |
| [Friday Night Funkin'](https://fridaynightfunkin.wiki.gg/wiki/Options) | A/S/W/D | Colored directional lanes, bounce animations and ghost trails |
| [Rhythm Doctor](https://fizzd.itch.io/rhythm-doctor) | Space | Wide single pulse key and tap timeline |
| [A Dance of Fire and Ice](https://store.steampowered.com/app/977950/A_Dance_of_Fire_and_Ice) | F/J | Two alternating tap pads with fire/ice colors; both keys represent the same game action |
| DJMAX 6B-style | S/D/F/J/K/L, both Shift keys for side tracks | Six main lanes and separate side-track keys |
| beatmania IIDX-style | Q/A scratch directions, S/D/F/Space/J/K/L | Scratch controls and staggered seven-key deck |
| pop'n music-style | Z/S/X/D/C/F/V/G/B | Staggered nine-button deck |

These are physical keyboard-input overlays, not game-state or song
integrations. For controller-based play, change Inputs to the appropriate
`PadN` or `PadAxisN+/-` bindings; actual button numbering varies.
USC laser directions, IIDX scratch directions and Clone Hero whammy
are digital keyboard states, not analog knob or axis positions.
KPS/counts measure physical presses, not scored notes. Sustained
inputs use hold-duration lanes, while one-button games use tap markers.
No game installation or network access is required to use these
presets, and existing source configurations are unchanged until you
choose one.

### Layout and appearance

Use **Load layout only (preserve styling)** before choosing a game
preset to keep visual/effect settings and retain explicit colors for
matching binding names. New lanes inherit the primary accent.
The regular full preset mode remains compatible with previous behavior.
**Choose font…** opens the native Qt font picker; the label size setting
still controls rendered text size.

The visual layout editor supports **Press to bind…**, **Add input…**
and **Remove input**. Capture is limited to the focused modal dialog
(keyboard, mouse and wheel) and the selected read-only joystick while
the capture dialog is open. Names resolve through the selected runtime mapping (X11 or physical
Linux event codes); duplicates and invalid names are reported.
An assigned lane retains its label, color, geometry and artwork when
rebound. In event-device mode, focused Qt XKB scan codes can produce
explicit KEY_* bindings. Controller names are listed from detected js devices; axis
threshold is editable. Cancel discards the draft. Escape cancels
capture; the manual text field can still bind Escape. Physical gamepad
calibration is not automated or hardware-qualified.

Click **Edit visual layout…** in source Properties to open the native Qt editor.
Drag any configured input to an empty grid cell; select a key to adjust its
width, display label or accent (including alpha). Arrow keys nudge a selected
key while the grid has focus. Invalid overlaps and out-of-bounds drops are
rejected. **Automatic layout** restores the generated grid. OK saves changes
to this source; Cancel discards them. Use the Inputs field or a preset to
choose the actual keyboard, mouse or controller bindings first. The text
position and color fields remain available for importing precise layouts.

**Undo** and **Redo** retain up to 40 recent draft edits, including
binding changes, additions/removals, labels, per-key colors, SVG
assignments, device settings and geometry. A label-editing session
is one history step; rejected moves do not create a history entry.
A new edit after Undo discards the redo branch. Standard undo/redo
shortcuts work outside text-editing controls; the buttons always
operate on the whole layout draft. **Mirror left/right** and
**Mirror up/down** reflect the occupied grid, preserving each lane's
width, physical binding, label, color and artwork. Empty or unchanged
reflections are no-ops. The history is local to the open editor;
OK applies the resulting draft and Cancel still discards everything.



Leave **Custom positions** blank for an automatic grid. For a physical layout,
enter one zero-based `x:y[:width]` entry per key, in the same order as Keys.
For example, `w:W,a:A,s:S,d:D,space:SPACE` with positions
`1:0,0:1,1:1,2:1,0:2:3` makes a WASD cluster with a three-cell spacebar.
The grid supports 16 columns and eight rows. Invalid, overlapping or incomplete
positions fall back to the automatic grid, without dropping bindings.

**Load appearance** fills editable colors and animation settings (Classic,
Rose Quartz, Arcade, Monochrome, Mint Capsule). Choose Solid, Outline, Soft
gradient, Capsule or Taiko drum independently. Set a font family, optional label size,
and optional per-key accent colors, such as `#ff6688,#66aaff,,#80e0b0`.
Blank or invalid entries inherit the main pressed color; `#RRGGBBAA` adds alpha.
The accents affect both pressed keys and trails. Trails can travel upward
or downward and fade with age. Release fade blends the key color back to idle
over 0–500 ms. Existing sources retain the original appearance by default.

**Show live KPS graph** draws a rolling 2–30 second activity history with
an adaptive vertical scale and a separate accent color. History uses 100 ms
bins for earlier samples and the exact current one-second count at the right
edge. It is bounded in memory and cleared by Reset. Turn off **Show keys
and trails** for a graph/statistics-only source. Styling, graph settings and
position edits do not reset input statistics; changing the key bindings does.

The source supports up to 32 configured inputs. Use X11 keysym names, or
common aliases such as Space, Enter, Esc, Ctrl, Shift and Alt (modifier
aliases resolve to the left key; use Shift_R etc. for the right key).
Mouse1/2/3 represent left/right/middle, Mouse4/5 represent back/forward,
WheelUp/Down/Left/Right represent scrolling, and XButtonN is an explicit
X11 button number (event-device mode supports the common equivalents).
Invalid or duplicate physical bindings do not count.

### Wayland / explicit Linux event devices

Ordinary native Wayland clients do not receive global background key
events. To use a dedicated gameplay keyboard or mouse, open **Inputs and
layout → Keyboard / mouse capture** and choose **Linux event devices
(explicit opt-in)**. Independent companions have the same option.
Enter the selected keyboard and/or mouse event device path, for example
a local `/dev/input/by-id/…-event-kbd` or
`/dev/input/by-id/…-event-mouse` link. Use your actual local paths (inspect
`/dev/input/by-id` or `/dev/input/by-path`). A blank path disables that
device class. Numeric `/dev/input/eventN` paths also work but may change
after reconnecting. The properties do not automatically enumerate or
open every keyboard or mouse.

This mode is explicitly device-wide, **not limited to the game window**.
Configured inputs may count while another application is focused, as
long as the source is showing. Hide the source or choose Disabled to
stop capture. It opens only explicitly selected input nodes, read-only
and nonblocking, without grabs, input injection, permission changes,
network delivery or raw input logs. It needs existing read access;
unavailable paths remain unavailable instead of falling back to X11
or another device. Do not run OBS as root or make input nodes globally
readable to enable this option.

Event-device bindings use physical US key names or explicit Linux
`KEY_*` codes rather than compositor-remapped logical symbols. The
focused layout capture can use the Qt XKB scan code for a physical
binding; check custom mappings and non-US layouts. Explicit KEY_*
names are specific to event-device mode. Common Mouse1–Mouse8,
XButton1–XButton12 equivalents and conventional wheel directions are
supported. High-resolution-only wheel devices are not supported;
legacy wheel detents are used to avoid double counting.

Automatic remains X11-only; on native Wayland it does not open a
keyboard/mouse backend. Controller, tablet and telemetry configuration
are independent. Device identities and backend selections are not
exported in portable skins. Native Wayland live gameplay, physical
keyboard/mouse events and hotplug still need qualification; the
isolated tests cover decoding, repeat/overflow recovery, X11 isolation
and real event descriptor open/clock/close on a joystick interface.

### SVG key artwork

Select an input in **Edit visual layout…** and click **SVG artwork…**.
Choose a local idle SVG, an optional separate pressed SVG, and the artwork
mode: Icon inside keycap retains the normal background and Replace entire
keycap uses the vector silhouette with transparent surroundings. The
optional tint setting uses the configured text color when idle and the
pressed accent while held; icon tint automatically adjusts contrast
against the keycap fill. Disable tint to preserve original artwork colors.
The text label is optional; individual counters and press animations remain
independently configurable. The dialog previews both states.

If pressed artwork is empty or cannot be loaded, the idle artwork is reused;
missing idle artwork falls back to the standard keycap. Select **Reload SVG
artwork** in Properties after modifying an artwork file externally.
SVG assignments are stored by input name rather than grid position.
Files are referenced by path, not embedded in scene collections; keep the
files available when migrating settings. Only local regular SVG files up
to 512 KiB are read; no external file base URI is provided to librsvg.
Raster caches are bounded and rebuilt on artwork or geometry changes, not
during each animation frame. Arbitrary animated SVG playback is not supported.

### Visual appearance and effect gallery

Open **Appearance → Browse appearance and effects…** in a regular
Overlay's properties. Four tabs contain visual cards for the five
built-in palettes, four key styles, twelve press animations and
sixteen trail effect choices. Select a card to watch a looping demonstration
rendered by the same native Cairo/Pango painter used in OBS. Cards
have static thumbnails on a neutral checkerboard; only the selected
preview animates at 20 Hz. The checkerboard is a preview backdrop,
not a change to overlay transparency.
The gallery uses a synthetic two-key layout, not live input, statistics,
custom artwork or adaptive beatmap colors. Motion and trail demos
normalize effect strength/timing to make comparison easier.

**Apply selected** changes only the selected style/effect, or applies
the existing built-in palette preset (including its key style, radius,
release fade and trail fade). Your actual bindings, geometry, per-key
colors, SVG assignments, devices, provider and panel configuration
remain intact. The regular dropdowns and sliders remain available.
Cancel leaves all source settings unchanged. If the source changes
during the modal dialog, reopen it before applying. Effects that
are disabled by existing strength/height settings remain disabled
after applying a choice; previews do not silently enable them.

This gallery covers built-in appearance presets and effects. Saved
or imported .jkps-skin files still use the portable skin file picker.

### Local skin library

Open **Skin files → Browse local skin library…** to keep named portable
skins on your computer. **Save current…** exports the current overlay
as a new named library pack. **Add skin file…** copies and validates an
existing portable file without applying it. Select a saved entry for a
native rendered preview of its own layout, palette, key accents,
embedded SVGs, effects and enabled portable panels with synthetic input.
Use Search, Favorite/Unfavorite and Favorites only to find saved skins.

**Import selected…** opens the same selective component picker as a
regular skin import. Defaults preserve your current bindings and panels.
Cancel never changes the source. Saving, adding and changing favorites
are explicit persistent library operations, even if the browser is
subsequently canceled. Existing names are not overwritten.

The library is local to the OS user, normally
`~/.local/share/jkps/skins` on Linux (respects XDG data location).
It stores up to 128 named `.jkps-skin` files, each within the existing
24 MiB pack limit, with small favorite markers alongside them.
The preview is static and loaded on selection, not an animated card for
every file; no capture, live history or telemetry is used. Preview SVGs
are extracted into a temporary directory that is removed on completion.
Permanent assets are extracted only by the selective import. There is
no network catalog or cloud sync. Rename, removal and export of saved
library copies can be done with the local file manager; favorite
markers follow the exact saved filename.

### Portable skin packs

Inspired by the customization and preset workflow of
[Input Overlay](https://github.com/univrsal/input-overlay), Beatprint supports
its own portable, versioned `.jkps-skin` files. In source Properties,
click **Skin files → Export skin…** and choose a destination in the file
dialog (the .jkps-skin suffix is added if omitted). Click **Import skin…**
to choose a pack, then select which components to import. Cancel leaves
the source untouched; replacing
an existing export requires confirmation. Export includes key bindings, grid geometry, colors, typography,
animation, trail, graph and rhythm appearance, plus embedded idle and
pressed SVG artwork. Duplicate SVG bytes are stored only once. Import
validates the schema, setting types, layout and asset hashes before
changing source settings. Artwork is extracted into the module's
content-addressed `skin-assets` configuration directory, so moving or
deleting the original SVGs does not break a transferred skin.

The import component selector offers five independently selectable groups:

| Component | Imported settings |
| --- | --- |
| Appearance (default) | Colors, matching per-input accents, font, radius and keycap style |
| Effects (default) | Trails, animation, density, strength and release timing |
| SVG artwork (default) | Embedded artwork assigned to matching input names |
| Layout and bindings | Input names, labels, grid positions and dimensions, gap, trail height and companion deck |
| Panels | Visibility, statistics, graph and rhythm timing settings |

By default the current bindings, geometry and panel visibility are
retained. Per-input accents and SVG artwork match by case-insensitive
binding name, not lane order; aliases are not resolved across skins.
Unmatched lanes retain their existing appearance. Explicit blank
accent entries restore inheritance. SVG-only imports merge supplied
matching assignments without deleting other artwork. Selecting
layout and artwork together replaces the artwork assignments; layout
without artwork remaps retained assets by name. Removed inputs no
longer have assignments. Select all five groups to import a full skin.
Only selected, referenced artwork is written to the asset cache.
All pack contents are validated even when a component is unchecked.

Device paths (including persistent controller identities), controller
selection and thresholds, telemetry
provider/connection settings, data-only mode and local skin file
destinations are not included. Import affects only the selected source;
it does not change your drivers or other sources. Each embedded
SVG is limited to 512 KiB, with a 16 MiB aggregate raw-artwork limit and a
24 MiB maximum pack size. Missing or invalid artwork is reported when
exporting. The native pack format is not a direct importer for Input
Overlay's JSON/texture atlas presets.

### Optional osu! telemetry and tablet visualization

Enable **Show osu! telemetry** and choose **Telemetry provider**:

- **tosu (v2 WebSocket with HTTP fallback)**: prefers the documented
  [tosu v2 API](https://github.com/tosuapp/tosu/wiki/v2-websocket-api-response)
  at `ws://127.0.0.1:24050/websocket/v2`. Each message is a complete
  observation, not a token delta. Unsupported, disconnected, invalid,
  oversized or silent streams fall back to `http://127.0.0.1:24050/json/v2`.
  HTTP polling uses short timeouts, no proxies or redirects, and reuses
  connections when permitted. Healthy HTTP fallback is retained until
  it fails or a new subscription starts; there is no periodic socket
  reprobe while HTTP works.
- **StreamCompanion (WebSocket tokens)**: uses the documented
  [token subscription API](https://github.com/Piotrekol/StreamCompanion/blob/master/docs/docs/development/SC/api.md)
  at `ws://127.0.0.1:20727/tokens` by default, subscribing only to the
  needed tokens with bulk updates and a requested rate of 15 updates/sec.
  Partial messages are merged, play data is cleared on state changes,
  backward seeks/retries and map ID changes, and unchanged metadata
  is retained. Mods and current BPM are displayed when provided.

- **AppBridge (Groove Coaster / Music Diver)**: select this provider in the
  overlay, standalone Companion, or Rhythm Scene Director. Beatprint hosts
  the native v1 receiver itself; the AppBridge Python receiver is not needed.
  Launch osu!lazer with the cooperative custom ruleset DLL and
  `APPBRIDGE_RHYTHM_TELEMETRY=1` in its environment. Both processes use the
  same private, user-owned `XDG_RUNTIME_DIR`. The socket is
  `appbridge-rhythm-v1.sock` (0600); it has no TCP port. An existing
  receiver is never replaced. If another receiver is running, stop that
  receiver or use its observations instead.
  The panel shows native combo, accuracy (percent), score, health, sampled
  input state, judged/miss counts, pause, replay, fever and Kiai. The timing panel shows sampled beat/phase and energy, bass, mids, highs and onset when the producer supplies audio features. Groove
  Coaster inputs are Primary/Secondary; Music Diver inputs are Screen
  Top/Bottom/Left/Right, then Edge Top/Bottom/Left/Right. The provider
  rejects malformed, oversized or out-of-order packets, shares one receiver
  across local subscribers, retains a bounded sequence history, and clears
  stale snapshots after 1.5 seconds. A currently active session is not
  displaced by a competing session. A new session has a new continuity
  epoch. The receiver observes arrival freshness rather than treating the
  producer clock as an audio/video sync clock.
  No beatmap identity, PP, rank, hit error series, chart progress, or artwork
  is inferred. Companion reactions may use native combo/miss observations
  during gameplay. Practice history requires a real map identity and is
  unavailable from this provider.

tosu and StreamCompanion require the selected service separately and each has
a configurable localhost port.
Beatprint never reads game memory, modifies the game, installs hooks or sends
game inputs. The HTTP/WebSocket providers feed the native panel for map title,
artist, combo, accuracy, pp, unstable rate, recent signed hit errors
(up to 64), and approximate map progress. Missing fields display as
unavailable. A process-wide session is shared by all active sources and
the director using the same provider and port. Beatmap details are
requested when needed and omitted from compact consumer snapshots.
Overlay renderers retain immutable full or compact publications
without copying the telemetry arrays on every video tick. Identical
observations retain their published identity. On tosu, additional
map-detail demand takes effect on the next complete message without
reconnecting. Reported mods and explicit break state are supported.
For StreamCompanion, adding the first map-detail consumer can reconnect
the WebSocket with the expanded token subscription; it remains expanded
until all consumers leave. Network I/O is performed on worker threads,
not the video or graphics thread. Hiding or reconfiguring a source
clears that consumer's telemetry without interrupting other consumers.
The final unsubscribe cancels the session and clears its snapshot;
in-flight operations can finish but cannot publish retired data.
Consecutive unsuccessful acquisition cycles retry after 1, 2,
4, then at most 8 seconds; valid observations reset the backoff.
Cancellation interrupts the retry wait. A valid observation does not
imply that osu! is currently playing. Current-route artwork requests
include the telemetry continuity epoch, so a provider gap/recovery
requires a fresh fetch even when the reported map is unchanged.
The artwork route still refers to the current map, not an immutable
map-addressed image; no cross-visit image cache is used.

StreamCompanion's Linux availability depends on its own platform support.
The manual rhythm reference grid remains separate; hit errors and
reported BPM are not an audio synchronization mechanism.

**Show beatmap difficulty and timing** adds an independent native panel
with the provider's relative difficulty/strain curve and a playback cursor.
StreamCompanion expands its shared subscription to include `mapStrains` and `mapTimingPoints`
when this panel is enabled. Its timing strip displays the last four
seconds of map time, with beat/subdivision marks restarting at actual
tempo changes. It uses the existing grid subdivision setting.
tosu v2 supplies the difficulty graph; the panel combines the maximum
available nonnegative skill strain per time sample, ignoring negative
padding. The v2 API does not expose explicit beat timing points here,
so its timing strip reports unavailable instead of guessing a phase
from common BPM. Both curves use a relative scale, not star rating or
a cross-provider absolute difficulty measure. Long curves are reduced
to at most 1024 samples while retaining peaks and endpoints. Beat
positions follow reported chart time, without extrapolation between
samples; they are not synchronized to the audio or physical input edges.
The map panel can be used without showing the keycaps or telemetry
metrics. Chart data clears on disconnect and provider changes.

### Beatmap artwork and adaptive colors

Choose **Beatmap artwork panel** in Beatprint Properties:

- **Off** (default): no image panel.
- **Now playing card**: current background thumbnail, soft backdrop,
  song title, artist, difficulty, reported BPM and playback progress.
- **Artwork only**: a cropped, full-width image. Turn off keys,
  statistics, and the other panels to use Beatprint as an artwork-only source.

Adjust the artwork height from 80 to 360 pixels. Enable **Use artwork
accent colors** independently to derive a representative accent from
the image and blend it with configured pressed-key, trail and graph
colors. Explicit per-key colors take precedence. Accent strength
controls the blend without rewriting any saved color settings. Enable
**Blurred artwork behind statistics and map panels** for an optional
low-resolution backdrop. All artwork features are opt-in.

Artwork is retrieved exclusively from the selected localhost provider:
tosu's `/files/beatmap/background` or StreamCompanion's
`/backgroundImage`. No local osu! paths are opened by Beatprint. Artwork
identity is derived from reported map metadata. The image worker
debounces rapid song selection, fetches on identity changes, limits
responses to 8 MiB, accepts PNG/JPEG/WebP supported by Qt, checks
dimensions before decoding, and scales images to at most 640 pixels
on the longest side. The backdrop and palette are derived from a tiny
downsampled image. Fetching and decoding run separately from input,
telemetry, and graphics processing. The current image is cached in
memory and shared across active consumers with matching provider, port
and reported map identity. Simultaneous requests coalesce, including
decoding; no image is written to disk. A dedicated shared worker
serializes requests, with up to two retries per active request. Hiding
the source, changing providers or disconnecting releases its image;
the last consumer retires the shared entry. An already-started request
may finish, but a retired result is discarded. Because these endpoints
serve the current image rather than an immutable map-addressed asset,
there is intentionally no cross-visit LRU cache. Returning to a map
after all consumers leave fetches a fresh image.

**Adaptive artwork theme** is a separate opt-in mode. It uses a
weighted hue histogram of the same tiny artwork sample to select a
primary hue and a materially distinct secondary hue when one exists.
Five coordinated roles (surface, secondary, accent, highlight, text)
are derived in OKLab with chroma reduction at fixed lightness and hue
for out-of-gamut colors. The theme colors key surfaces, inherited
accents, graph traces, panel backgrounds, text, and the now-playing
card. It takes precedence over accent-only mode, while explicit
per-key colors and untinted custom SVG artwork remain intact.
The existing strength slider blends runtime colors without changing
saved settings; zero strength restores the original styling. Key
labels use the preferred text color if it meets 4.5:1 contrast on
an opaque solid fill, otherwise the better of black and white.
For translucent, gradient, outlined, or custom replacement keycaps,
small opaque label backings protect readability over unknown scene
content. The black/white contrast bound applies to the opaque label
reference surface, not every antialiased pixel or arbitrary scene
background. Palette calculations happen once per artwork decode;
effective theme colors are resolved once per painted frame.

New artwork and inferred colors ease in over 400 ms using smoothstep
and perceptual OKLab color interpolation. Previous map
artwork is cleared immediately to avoid labeling a stale image as the
new map. This is a fade-in, not an old-to-new image crossfade. Current-
image routes are not content-addressed, so rapid provider-side map
changes can briefly race with metadata updates. Live-game verification
with either external provider remains necessary.

Enable **Show tablet position and pressure**, then select a readable
pen event device under `/dev/input`. The panel displays normalized
absolute pen position, tip contact, proximity and pressure. It opens
the Linux evdev device read-only, never grabs it, and does not install or
configure drivers. OpenTabletDriver must expose a compatible pressure-
capable pen event device, e.g. via Linux Artist Mode; its usual mouse-only
output cannot supply pressure. Device capabilities are checked, updates
are consumed in bounded batches, and disconnects clear the panel.
A full batch, pending libevdev events or unfinished synchronization
requests an immediate capture pass rather than waiting for the idle
poll timeout. Interrupted reads are retried; a dropped event sequence
is reseeded from device state before further reports are published.
No permissions or driver settings are changed automatically.

The additional panels are opt-in and can be combined with existing keys or used
alone. They are inspired by [tosu](https://github.com/tosuapp/tosu) and
[OpenTabletDriver](https://github.com/OpenTabletDriver/OpenTabletDriver),
using their public interfaces rather than copying their implementations.
The tests cover documented API fixtures over real loopback HTTP and
WebSockets, incremental token updates, disconnect handling and native
hit-error rendering, local artwork fetch/decode, native now-playing and
artwork-only rendering, dynamic accent precedence, backdrop rendering,
cache invalidation, dual-hue palettes, OKLab round trips and gamut
mapping, contrast checks, native adaptive-theme color precedence,
and synthetic pen reports. The WebSocket integration
fixtures use Python 3 standard-library networking when Python is available.
Physical tablet behavior and live game compatibility with either provider
still need verification with those services available.

### Press animations

The **Press animation** control offers None (classic), Compression,
Spring, Ripple and Inner glow, plus the following press-triggered motions:

| Motion | Effect |
| --- | --- |
| Pop | Brief scale overshoot |
| Punch | Horizontal stretch and vertical squash |
| Bounce | Vertical rebound |
| Wobble | Damped rotation |
| Flash fill | Soft accent fill pulse |
| Edge pulse | Expanding inner-edge highlight |
| Lane pulse | Accent pulse extending into the trail area |

Compression and Spring respond to release as before; the new effects
use the press timestamp and work for subframe taps. Set the duration
from 80 to 650 ms and motion intensity from 0 to 100%. Effects are
clipped to their key cells to avoid overlapping neighbors.

### Trail effects

Choose a **Trail effect** independently of the press animation. Set
trail height, duration, upward/downward direction, opacity and detail
to suit your layout. Zero height removes the trail area; Off preserves
its geometry without painting a trail.

| Trail | Effect |
| --- | --- |
| Solid | Original duration bar |
| Ghost echoes | Separate fading silhouettes |
| Smear | Tapered streak |
| Ribbon | Layered sustained strip |
| Segmented sustain | Separated duration blocks |
| Sparks | Thin streak particles on each press |
| Particle burst | Deterministic radial spread |
| Wave | Undulating tapered strip |
| Glow wake | Layered translucent bands |
| Inertia / reverb | Fast launch with a decelerating, fading wake |
| Timed echoes | Delayed, progressively quieter press pulses |
| Fuzz / glitch | Continuous deterministic noisy trail shape |
| Tremolo bands | Periodic brightness bands along held or released trails |
| Note heads / sustains | Distinct press head, narrow hold body and complete-release cap; clipped heads disappear at the boundary |
| Release rings | Expanding, fading rings launched by a completed observed release |

Ghost/echo count, segmented detail, wave resolution, fuzz frequency, tremolo cycles and particles per press
use the **Trail detail / particle count** setting (1–8). All effects
use the existing input timestamps and configured accents. Expensive
trails are limited to the newest 32 visible intervals per lane, or
16 for particle effects. Particle, inertia and timed-echo lifetimes begin on press rather
than release. Inertia and echoes depend only on elapsed time and never modify input events, key counts, rhythm history or gameplay. Fuzz and tremolo are bounded spatial transforms of the existing hold trail. All four effects are inspired by the [Hidden Agenda HID effects pedal](https://github.com/dupontgu/hidden_agenda_pedal); the visual algorithms are independently implemented for the existing Beatprint renderer. Note trails use retained input intervals; release rings start on the release edge, not the press edge. Recovery, disconnection and suspension releases do not trigger a ring or a complete-release cap. Both respect trail direction, duration and strength. Saturated held trails and expired particles cease
requesting redraws; final expiry clears the previous frame. No extra
simulation threads, external assets or blur buffers are needed.
Actual gameplay rendering cost has not been benchmarked.

The specialized game presets choose curated combinations: Taiko
punch/sparks, Catch bounce/ribbon, USC lane pulse/ribbon, Clone Hero
pop/ribbon, Muse Dash bounce/particles, Quaver punch/segmented,
FNF bounce/ghost, Rhythm Doctor edge pulse/wave, DJMAX lane
pulse/segmented, IIDX punch/smear and pop'n wobble. Spatial dance-pad
layouts retain zero trail height and use in-key pulses. Existing
sources default to classic solid trails and their existing animation.
The new effect settings round-trip through portable skins.

### Rhythm and timing visualization

Enable **Show rhythm timeline** for a scrolling, color-coded lane per
configured input. Set a 2–12 second window and lane height. The timeline
keeps individual press timestamps even when several keys are pressed
together. It can run on its own with keys, KPS graph and stats disabled.

The header shows the median of the last 16 inter-tap intervals and median
absolute deviation (MAD), in milliseconds. Presses within 20 ms of the
start of a tap group are treated as a chord for interval analysis, but all
presses remain visible on their individual lanes. A gap of more than two
seconds starts a new interval run; idle metrics expire. MAD is a measure of
interval variability, not a game accuracy score.

An optional **Reference BPM** and subdivisions setting draws a beat grid
anchored to the first recorded press after reset. The signed offset is
relative to the nearest grid subdivision, not the game's actual timing
judgment, song tempo or audio phase. Reset clears the phase and history.
Reference BPM 0 disables the beat grid and shows second markers instead.
The history is limited to 12 seconds or 2048 events, whichever is reached
first. Timeline animation is refreshed up to approximately 30 FPS while
history is visible or the reference grid is enabled.

For provider-aware rhythm-grid estimates (opt-in), see [Chart clock and calibrated input estimates](docs/CLOCK-CALIBRATION.md). The physical input timeline and manual reference remain available.

### Gamepad and joystick inputs

Choose **Controller buttons 0–7** or **Controller axes + buttons**, or
combine keyboard, mouse and gamepad bindings in one source:

```
z:Z,x:X,Pad0:A,Pad1:B,PadAxis0-:←,PadAxis0+:→
```

`PadN` selects a zero-based button; `PadAxisN+` and `PadAxisN-` select
positive/negative directions of an axis. Axis directions count once when
crossing the press threshold (20–95%), with a 15 percentage-point hysteresis
band to avoid flickering and inflated counts near the threshold. Button and
axis numbers are device-specific, so use the labels and positions to match
your controller. Analog positions are represented as digital indicators,
not a continuous stick visualization.

Choose **Controller identity** in the source properties, or select a
persistent device in the visual layout editor. Linux-provided
`/dev/input/by-id/` and `/dev/input/by-path/` joystick links are
available when detected. By-id follows the identifier assigned by
Linux (not necessarily a unique serial); by-path follows the physical
connection location. A selected persistent path stays selected when
disconnected and never falls back to another numbered device.
Existing numbered-device configurations (js0–js15) still work; choose
a persistent identity explicitly to migrate.

The joydev backend opens only the resolved selected joystick node,
read-only and nonblocking, and only when controller bindings exist.
It requires normal user read permissions; it does not change permissions,
grab the controller, or inject inputs. Initial state is seeded without
counting presses. Disconnects release held controller indicators and retry
while visible; keyboard/mouse capture continues independently. One joystick
device is supported per source, and multiple sources can use different
devices. Controller capture does not require XInput2.

Only configured keyboard, mouse and controller inputs are retained as short-lived
input state, timestamps, and numeric statistics. No text is reconstructed,
saved, transmitted, or logged. XInput2, explicitly selected keyboard/mouse event devices and configured
controller events are consumed while the source
is showing (including preview); input devices close when not showing. Auto-repeat
is ignored. Keys already held on connection are seeded without a phantom
press. KPS counts rising edges in the preceding second; average is measured
from the first press after reset, including elapsed idle time. Trails are
bounded per input. Colors include alpha; use zero trail height for a compact
key display.

The native plugin uses Cairo/Pango for its overlay raster and uploads a
texture to OBS only when the overlay changes. This avoids desktop capture
and requires no changes to the game. Event capture and rendering are
validated on an isolated X11 server; actual gameplay latency and CPU/GPU
cost have not yet been benchmarked.

### Render profiling

Each serialized Cairo painter reuses up to 128 shaped Pango text layouts.
Small working sets use a linear search; larger sets use a hash index
with non-owning views into stable LRU nodes. At capacity, both
container nodes are recycled on eviction.
Font map, scale and font-option changes invalidate cached layouts;
animated transforms and unusually long strings bypass the cache.
Enable aggregate raster, CPU upload-call and callback timings with
`JKPS_RENDER_PROFILE=1 obs` when OBS is closed. Statistics are logged
at source destruction, retain up to 2048 samples per stage and do
not include input text. Profiling is off by default.

Run the isolated comparisons:

```sh
ctest --test-dir build/obs -R '^jkps-render-perf$' -V
xvfb-run -a build/obs/obs/jkps-obs-test "$PWD/build/obs/obs/jkps-overlay.so" "$PWD/obs" --profile
```

Settled Companion keycaps in opaque keyboard, drum and arcade decks
also reuse a painter-owned raster cache. Active or fading keys,
guitar decks, aiming layouts and tiles outside the safe opaque
interior use direct rendering. Layout, label, font, size and font
environment changes rebuild the cache. The diagnostic switch
`JKPS_DISABLE_DECK_CACHE=1` disables it at source creation.

`JKPS_DISABLE_TEXT_CACHE=1` is a diagnostic bypass. Timing depends on
the workload and driver; upload call duration is not GPU completion.

### Experimental asynchronous rendering

The opt-in environment variables `JKPS_ASYNC_COMPANION=1` and
`JKPS_ASYNC_OVERLAY=1` enable bounded CPU raster workers for Companion
and Overlay sources respectively. For both, launch OBS normally with:

```sh
JKPS_ASYNC_COMPANION=1 JKPS_ASYNC_OVERLAY=1 obs
```

An additional experimental option, `JKPS_SHARED_RASTER_WORKERS=1`,
uses at most two shared raster threads across both async source types
instead of one dedicated worker per source. Each painter is pinned
to its assigned lane, with private caches and latest-wins mailbox.
The FIFO rotates between ready sources after each paint. Threads
start lazily and remain available for the module lifetime. This
option does not enable async by itself. Dedicated workers are still
the default when async is enabled: shared lanes can reduce thread
pressure but increase input delivery latency. Shutdown waits for
the source's in-flight work and affine painter cleanup, which can
be delayed by other work on the same lane.

The default remains synchronous. Do not restart a live OBS session
just to test this mode. The companion worker receives a value snapshot of its character,
pose, layout, font and background. The overlay worker receives a
detached snapshot of configuration, model/history, telemetry, tablet
state, and immutable shared artwork pixels. Both own their text caches
and create a temporary Cairo surface over each leased output vector.
SVG assets are decoded once per asset/geometry change into immutable
premultiplied bytes, with private Cairo source
wrappers per draw. OBS still uploads the completed pixel buffer
on the graphics thread. One pending job is replaceable, and one
completed frame is retained. A first frame, reset, settings/size
change, visibility retirement or link/telemetry/artwork identity change
retires old jobs and synchronously redraws current state. Overlay
worker output is limited to 4,194,304 pixels (16 MiB per output);
larger surfaces and worker failures use synchronous rendering.
After the first synchronous upload, the next eligible video tick
submits a detached snapshot to warm the actual worker painter.
Synchronous rendering remains active during preparation, and the
preparation pixels are never published. A successful current-generation
warmup enables normal async delivery; failed preparation stays sync.
Retirement cancels incomplete warmup and a later visible tick can
retry. A successfully warmed painter survives generation retirement
but its spare allocation is released. The normal 80 ms freshness
limit is unchanged.
Both workers share a latest-wins mailbox and reuse CPU output storage
after libobs has copied the uploaded pixels. One spare allocation per
mailbox is retained (at most 16 MiB); retired generations cannot
repopulate it. Invalidation or shutdown releases the spare. The
temporary surface is destroyed before publication. This avoids
steady-state output allocation churn and removes the intermediate
Cairo-to-output pixel copy, but vector initialization and the GPU
texture upload remain.

This path can show a previous pose until a newer frame completes;
it is not a zero-latency mode. With render profiling enabled,
`worker_paint` reports raster durations of uploaded worker frames.
The existing cache counters describe the synchronous surfaces only.
With profiling enabled, the mailbox additionally reports startup,
first queue delay, first paint, bounded all-paint/queue quantiles and
submission/completion disposition counts, including retired paints.
Startup is part of first queue delay, not an extra additive stage.
The first queue sample refers to the first job actually executed;
superseded pending jobs are counted but never painted.
The worker may do more total CPU work even while reducing time
inside the OBS callback. No live gameplay latency benefit is claimed.

Once warm, both async modes dispatch eligible snapshots at the end
of the video tick when the graphics callback has run within 50 ms.
The render callback still owns texture upload, acceptance and
fallback, and may submit work when tick dispatch was not possible.
This gives the worker a head start without waiting for it. Set
`JKPS_ASYNC_RENDER_DISPATCH=1` at launch to compare the older
render-only submission schedule; it does not enable async by itself.

Both async modes adapt animation-only submission spacing between
16 and 50 ms using a smoothed estimate of raster cost. Input edges,
capture status, linked activity and telemetry/art updates bypass this
throttle. Each request carries a monotonic submission timestamp and
sequence number. A completed result aged 80 ms or more is discarded;
80 ms without completion progress also triggers a synchronous redraw.
The fallback retires queued generations and uses synchronous rendering
for a one-second cooldown, then permits async submissions again.
Settings/reset/visibility invalidation clears the pacing history.
These are conservative initial policy thresholds, not a guarantee
of physical latency or deadline completion under OS stalls.

Optional experimental `JKPS_DEADLINE_RASTER=1` additionally estimates
render cadence and worker completion lead time from local timestamps.
It avoids animation-only replacements while a frame is already pending
and repeated submission for a predicted consumer slot. Urgent input
bypasses it; unstable/idle observations return to ordinary pacing. It
does not enable async by itself or change synchronous defaults.

With `JKPS_RENDER_PROFILE=1`, `frame_age` measures request submission
to the start of the consuming render callback (milliseconds resolved,
reported in microseconds); `model_age` measures time since the
captured model tick. Neither includes display scanout. The pacing
summary counts stale results, watchdog fallbacks, deferred render
callbacks and urgent submissions. The dispatch summary separates
tick and render submissions. Idle textures with no pending
request are not treated as stalled. No per-input timestamps or
labels are included in the log.
 To qualify the path without
opening the normal OBS instance:

```sh
ctest --test-dir build/obs -R '^jkps-(render-pacer|companion-raster|raster-mailbox|async-companion|async-overlay)$' -V
xvfb-run -a build/obs/obs/jkps-obs-test "$PWD/build/obs/obs/jkps-overlay.so" "$PWD/obs" --profile-async-overlay
```

### Native tests

Capture uses one process-wide descriptor-driven device worker, shared
by independently capturing visible sources. There is one XInput2
connection, one joydev descriptor per resolved joystick node, one
tablet descriptor per resolved event node and one explicit keyboard/mouse
event descriptor per resolved event node. Each source keeps its own
binding map, alias validation, axis thresholds, reset boundary and
bounded 8192-edge queue. A new subscriber seeds currently held inputs
without replaying historical presses. Joining, reconfiguring or hiding
one source does not reset other sources' statistics or close devices
they still need. Linked companions continue to use their overlay feed.

Only configured lane edges enter each source queue. The worker keeps
transient current physical held/button/axis state to seed late
subscribers; no unconfigured event history or raw input log is kept.
The worker closes joystick/tablet descriptors when the final
subscriber leaves. The X11 transport remains dormant with its
server-side raw-event mask cleared, queued event cookies released,
and held state erased until another subscriber arrives. It closes at
module teardown, avoiding concurrent libXext display-close cleanup.
The worker sleeps when no subscriptions remain. Device retry and internally
buffered-event fallback still wake it periodically while active.
Overflow is source-local: it reconciles held state and reports lost
edges rather than inventing taps. A single shared worker can couple
device delays. Numbered nodes and persistent aliases resolving to the
same device node share a session within a backend. Native Wayland
gameplay and physical end-to-end latency measurement remain unqualified.

Input clock regression tests cover actual XInput2 events with different
polling delays, 32-bit joystick timestamp wrap across separate reads,
late delivery relative to presentation ticks and initial held side
buttons. The input path preserves source-clock millisecond intervals
rather than rebasing each batch to an OBS tick. It is not a validated
sub-millisecond or cross-device timing instrument.

The character test checks stable seeds, palette overrides, species variety
and bounded proportions. Native rendering tests exercise every built-in
character and seeded variants, including input feedback and transparency.
The model test checks repeat suppression, rolling KPS, sub-frame edges,
held durations, rolling rate history, reset and parsing. Rhythm tests cover chord grouping,
median/MAD, reference grid offsets, gap handling, bounded storage and
reset. Native rendering tests verify the lane colors, order, spacing
and reset of actual XInput2 taps. Layout tests check
wide keys, collision rejection, coordinate limits and RGBA parsing.
The joystick test uses real binary Linux joystick event records through
a nonblocking pipe to verify initial state, axis hysteresis, duplicates,
disconnects and resynchronization. An optional local device connection
probe is `build/obs/obs/jkps-gamepad-test --probe-device` (requires js0).
When XTest/Xvfb are available the
integration tests exercise actual XInput2 keyboard/mouse events and load
the native module into an isolated libobs OpenGL runtime, checking alpha,
pressed/released colors, every new press and trail effect, expiry and zero
intensity, both trail directions, preset callbacks, custom geometry,
per-key colors, release fades, graph rendering, retained history, reset
and continued keyboard operation with an unavailable controller.
SVG tests verify aspect ratio, alpha, tint, invalid/missing file handling,
and contrast. Native OBS rendering tests verify idle/pressed state changes,
transparent replacement, icon mode, tint and fallback. The Qt/Xvfb editor
test saves artwork through the actual nested dialog. The editor test exercises
the actual source Properties button,
drag/drop, width changes, label editing, collision rejection, source
geometry updates, cancel and no-op acceptance. The tests do not modify your
live OBS configuration or inject keys into your real desktop.


## License and attribution

Beatprint is licensed under the [GNU General Public License v3.0](LICENSE)
(GPL-3.0-only). The original Tonetfal/JKPS copyright and MIT permission
notice are retained in [LICENSE-JKPS-MIT](LICENSE-JKPS-MIT). The legacy application is
available in the [public JKPS fork](https://github.com/myrqyry/JKPS).

### Shared beatmap palette (Synapse)

The native key overlay publishes the same cached six-color artwork
palette to optional companion plugins via the source UUID scoped
`jkps_artwork_palette_v1` reader. Enable an existing artwork mode or
adaptive colors on the visible overlay. There is no separate sharing
toggle, new network connection, duplicate artwork decode, or user
data beyond six opaque colors and a monotonic timestamp. A consumer
must validate the caller-owned 40-byte ABI and 500 ms age, and respect
source visibility/enabled/removal. The reader and normal publication
use nonblocking try-locks. Missing, cleared or contended observations
are unavailable. The canonical header lives in Renderloom/Synapse;
keep the local copy byte-identical. The shared header is available under a
[file-specific GPLv2/GPLv3 license grant](LICENSE-SYNAPSE-ARTWORK);
Beatprint uses the GPLv3 option. The linked HUD test and actual
HyperShader consumer test verify reuse of the real cached fixture
artwork and unavailable fallback.
