# Beatprint for OBS — quick start

## 1. Install

This native build is qualified on **Linux x86_64, OBS 32, Qt 6 and an
X11 session**. Native Wayland keyboard/mouse capture has an explicit
Linux event-device backend, but live Wayland gameplay is not yet
qualified. Windows and macOS are not supported.
If using an archive, check COMPATIBILITY.txt for the build host and runtime
dependencies. Close OBS, then extract the jkps-overlay folder into
~/.config/obs-studio/plugins/ (for a standard native installation).
Restart OBS. The package does not install or change game drivers, access
permissions, or telemetry services. A different distribution or OBS build
may require recompilation against its own SDK. See the repository README.

## 2. Choose inputs

Add Beatprint Overlay from Sources → +. Choose a game preset. Select
**Load layout only** first if you want to keep existing visual styling.
For osu!taiko, load either full Taiko preset to use a single circular
drum with four independently reactive sectors: blue left/right rims,
red left/right faces. Existing Taiko layouts can select **Key style →
Taiko drum (4 inputs)** and raise Key height to 140. A linked
**Keys only** HUD displays the drum without trails and stats.
Custom layouts or loaded SVG key art use individual capsules instead.
Specialized full presets supply recommended colors and effects; they do
not change the game's bindings.

Open **Edit visual layout…**. Select an input, click **Press to bind…**,
then press your desired keyboard key, click inside the capture dialog,
scroll, or move a controller button/axis. Escape cancels capture.
Use **Add input…** / **Remove input** to change the number of lanes.
The controller selector lists detected js devices and persistent
by-id/by-path joystick links. Select a persistent link to reconnect
after device renumbering; by-path follows the port rather than a
unique physical device. Missing persistent selections remain visible
and do not fall back to another controller.
The axis threshold is adjustable; hardware mappings differ.
Use Undo/Redo to recover recent edits (including added or removed
inputs), and Mirror left/right or Mirror up/down to reflect the
occupied layout without changing bindings or artwork.
Review the grid, colors and labels, then OK. Cancel discards the draft.
Unknown and duplicate physical bindings are reported in the editor.
The text binding field remains available for advanced manual input.

## 3. Customize

Use grouped Appearance, Animations and trails, Statistics and timing
and other sections. The OBS source preview reflects the actual renderer.
Open **Appearance → Browse appearance and effects…** for native
rendered palette, style, motion and trail cards. Select a card to see
a synthetic animated preview, then Apply selected to apply only that
choice. The advanced dropdowns and sliders remain available.
Choose a font with the native font picker. Appearance presets preserve
per-key accents; layout-only loading preserves styling and matching
physical-name accents. Use Import skin… or Export skin… to transfer a
portable .jkps-skin file with its SVG assets. Choose appearance, effects,
SVG artwork, layout and bindings, or panel settings independently.
The default import keeps your existing input layout and panel
visibility. Per-key colors and art match by binding name; enable
Layout and bindings to replace the input layout. Device and telemetry
settings are never imported.

Add Beatprint Companion for a character. Choose independent inputs or select
a visible Beatprint Overlay to follow its input state. In Seeded character
creator, shuffle a reproducible seed, return to the previous seed or
copy it to the clipboard. An identical seed and overrides reproduce
the character's appearance.

Open **Character Workshop…** to browse real character previews, edit
component colors and proportions, adjust accessories, and save portable
`.jkps-character` recipes. Apply only after reviewing the preview.
Save to library keeps local reusable recipes; the standalone editor
(`jkps-tools/jkps-workshop` from the archive) shares the same library.
The KuroCat palette import is a partial color conversion only.
Use the Workshop preview selector to inspect idle, alternating taps,
chords, individual fingers, aiming, telemetry reactions, drum strikes,
guitar strumming, arcade buttons, rotary controls and turntable scratch without
opening an input device or contacting a provider. Pointer previews
use the preview cursor and simulated contact. They do not alter the
source's real input configuration.

Choose Drum pads, Guitar deck or Arcade deck under the independent
controller style, or use a linked parent with the corresponding game
preset. Drums show stick strikes, guitar uses named fret/strum roles,
and arcade shows fingertip button contact. These gestures use actual
captured edges; the Workshop simulates them for preview only. To see
the specialized gestures, leave individual fingers and aiming off.
The standard Clone Hero layout shows a guitar prop; editing
its labels or grid geometry returns to the layout-preserving compact
deck. Drum pads include detailed rims and mounting accents.
To play the circular Taiko drum, load a Taiko preset or link to
a Taiko Overlay, then choose **Performance animation → Controller
geometry → Taiko drum (4 inputs)**. Automatic keeps the individual
pads. Each of the two sticks reaches the correct left/right face
or rim, and simultaneous inputs independently light their sectors.
Preview both in the Workshop's Drum strikes, Drum roll and Drum chords modes. Leave aiming
and individual fingers off for the stick rig.
Sound Voltex / USC and IIDX presets use Arcade deck. Adjacent
VOL L−/+ and VOL R−/+ pairs become knobs; SCR−/+ becomes a
scratch platter. These visualize the mapped digital directions,
not a physical encoder angle. Keep aiming and individual fingers
off for the specialized rotary gestures.
In **Performance animation**, select Expanded instrument to
enlarge the knobs/platter on the original USC/IIDX layout,
or Grid to use separate buttons instead. Choose Classic, Pearl
or Neon for the controller finish. These options work on linked
Companions without changing the parent bindings. Automatic and
Classic preserve the existing appearance. The Workshop's geometry
and finish selectors are preview-only; set the actual source
properties to use the chosen look live.
For a configured joydev controller, optionally enable **Show
measured controller axis deflection** under Performance animation.
Bind the desired directions using PadAxisN+ / PadAxisN− (ASCII
minus in actual binding names). The small lane bars reflect
directional travel even below the press threshold. A recognized
rotary pair must use opposite directions of the same axis to
show measured deflection. Keyboard pairs retain digital feedback;
this is not relative encoder or turntable angle tracking.

For a relative encoder, select the actual event device under
**Relative encoders (optional)** on the Overlay (or independent
Companion's input settings). Choose the corresponding left/right
EV_REL channels, then enable **Show relative encoder motion** on
the Companion. Use an Arcade deck with the matching VOL L−/+,
VOL R−/+ or SCR−/+ pair, with aiming and individual fingers off.
Set counts per visual turn to the device's measured counts for
one revolution; 120 is only a starting value. Do not use both
legacy and high-resolution wheel reports for one wheel. Linked
Companions inherit the parent's capture. A disconnected or
unavailable channel falls back to existing axis/digital visuals.
Device loss resets the relative origin; absolute shaft position
is not measured. No permissions or device drivers are changed.
Add a linked **Relative encoder motion** HUD to inspect both selected
channels before setting visual counts per revolution on a Companion.
Rotate one controller at a time and use the observed change in net
counts for calibration. Net counts can return to zero while total
travel increases; the packet-rate estimate disappears when stale.
A disconnected channel is distinct from an idle or disabled one.






In **Pointer aiming**, select an Aiming hand and mouse or tablet.
For a tablet, select the explicit tablet device and adjust normalized
crop and rotation. For a linked Companion, enable tablet capture or
**Share X11 cursor position with linked Companions** on the parent;
linked sources never silently open independent devices. Mouse aiming
uses the default X11 screen, not native Wayland or per-game coordinates.

In **Performance animation**, enable **Animate individual fingers**
and optionally set **Playing expression strength (%)**. Use the
visual layout editor for independent finger assignments, or **Assign
linked fingers visually…** to map fingers against the parent's grid.
Aiming reserves the selected hand for the pointer. Enable **React to
osu! telemetry** separately, and configure independent telemetry or
enable **Share game reactions with linked Companions** on the parent.
These reactions reflect observed combo milestones, miss/slider-break
increments, explicit breaks and results transitions, not a verified
successful clear. Enable only the reaction types you want, adjust the
combo interval (25–1000) and transient duration (50–200%). Editing
those settings seeds current provider counters instead of replaying
past events.

Photo colors extracts a local palette from a cropped PNG/JPEG/WebP;
it does not automatically reconstruct the pet. Regular Overlay
Appearance also accepts a KuroCat keyboard color palette.


Use **Skin files → Browse local skin library…** to save named skins
from the current source or add existing portable files. Select a skin
to preview its saved layout, search or mark favorites, then choose
Import selected to open the component picker. Saving and favorites
persist locally; browsing alone does not apply a skin.

### On native Wayland

Select **Keyboard / mouse capture → Linux event devices (explicit opt-in)**
in Inputs and layout. Enter a local keyboard and/or mouse
`/dev/input/by-id` or `/dev/input/by-path` event link. Leave unused
paths blank. Only use devices you intend to monitor, with existing
read access. This is device-wide capture of configured keys while
the source shows, not game-window filtering. Hide the source or
disable capture when done. No permission changes or automatic
fallback are performed. Physical US names or KEY_* codes are used.
See the README for the complete compatibility limits.

## 4. Arrange separate HUD panels

For the automated setup, open the parent Overlay properties and choose
**Inputs and layout → Set up linked HUD panels…**. Pick a scene where
the parent is already visible and select the missing panels. New
panels start in an upper-left stack; reposition them on the canvas.
Existing items remain untouched. The optional data-only parent toggle
affects all scenes using that source. Optional data features must
already be configured on the parent.


Add **Beatprint Linked HUD** for each piece you want to place independently.
Choose the regular Beatprint Overlay as Data source, and select KPS, KPS
history, tap/hold timing, keys, trails, game telemetry, beatmap timing,
tablet, now playing or artwork. Four more panels provide judgment
counters / score, beatmap metadata, recent timing summary and
provider connection health. The timing summary describes recent
provider hit errors, not physical input or full-run accuracy.
Enable telemetry on the parent before using these detail panels.
For physical-input analytics, select Input balance, Chord activity,
Input bursts, Lane hold statistics, Lane cadence, Stream activity, Rhythm consistency, Input activity map or Rolling / sensitive KPS instead. They share the existing twelve-second press
history and require only configured inputs. The 20 ms chord grouping
and 250 ms burst windows measure input activity, not game judgments.
Lane hold statistics distinguish complete observed durations from
seeded or interrupted holds. Lane cadence summarizes recent same-lane
press intervals up to one second. Stream activity counts sequences of
at least three groups with positive gaps up to 250 ms, rather than
estimating song BPM. A capped-history label warns of omitted samples.
On the parent Overlay, open **Linked input analytics** and choose
Standard, Rapid tapping, Chord-heavy, Long holds or Custom thresholds.
Standard preserves the defaults above. Custom enables the separate
history, chord, burst, cadence, stream-gap and minimum-group values.
The linked panels inherit that policy immediately and reuse the
parent's retained history. Rhythm consistency adds a histogram of
positive qualifying group intervals in 50 ms bins (400 ms and above
share an overflow bin). These profiles are starting points, not
game-calibrated scoring rules.
Rolling / sensitive KPS shows the exact existing aggregate count
and a responsive estimate with per-lane comparison. A separate
Five-minute peak KPS history panel preserves each second's maximum
observed rolling KPS, including brief bursts between frames. These
use physical input, not game judgments; the parent reset clears
both. The sensitive estimator uses a fixed 2.5-second lookback,
independent of the selected profile.

For chart-relative input grouping and uncertainty-bounded grid bands, enable
**Chart clock estimate (optional)** on the parent, then select **Chart clock / calibrated input estimate** in a linked HUD. See [setup and limitations](CLOCK-CALIBRATION.md); the sample-age bound is an assumption, not a measurement.

Choose **Practice statistics** for separate session and attempt
counts, rolling speed peaks, and observed lane-switch percentage.
Enable **Track beatmap attempts in practice statistics** on the
parent and configure tosu or StreamCompanion to observe game
boundaries. Retry resets only the attempt; the session and
in-memory map records remain. A partial or interrupted attempt
does not qualify for a record. Manual parent reset clears all
practice records. These are physical-input observations, not
official scores or a fatigue measurement.


The Input activity map preserves the parent's grid geometry and
shades cells according to recent press counts, relative to the
busiest lane. Chord links follow the selected chord and burst
windows. It requires no telemetry.

Under Animations and trails, try Note heads / sustains for
distinct tap and hold geometry, or Release rings for a release-only
effect. Both can be previewed in the appearance gallery. Incomplete
or synthetic releases are excluded from release-ring emission.
Width is adjustable for non-grid
panels; key grids inherit the parent geometry. Position and scale
each source normally in OBS.

To hide the original combined drawing while keeping its data active,
enable **Data-only parent (transparent)** in the parent's Inputs and
layout group. Leave the visibility eye enabled in the active scene.
Reset statistics on the parent to reset all linked views. Configure
game telemetry, beatmap details, tablet and artwork on the parent;
linked sources do not open independent devices or connections.
If the parent is hidden or deleted, the linked panel shows unavailable. In Linked HUD Properties, use **Refresh data sources** to update the available Overlay list after adding, renaming or removing a parent. Select the intended Data source and apply the properties. The status text distinguishes missing, unselected, hidden and visible parents; refresh alone does not create sources, change scenes or prove that telemetry is ready.

## 5. Optional osu! integration

Run tosu or StreamCompanion separately (see provider documentation).
For overlay metrics, enable the telemetry panel, map or artwork options
and choose the provider. Default ports are 24050 and 20727 respectively.
Beatprint never reads game memory directly or modifies the game.
Tosu prefers its persistent v2 WebSocket, with HTTP fallback for
unsupported or failed streams. StreamCompanion uses its token
WebSocket. Failed acquisition cycles retry after 1, 2, 4 and then
8 seconds; a valid observation resets the backoff. The connection
health panel helps distinguish waiting, streaming and HTTP polling.
A healthy HTTP fallback does not periodically reprobe WebSocket.

Open **Tools → Rhythm Setup** to configure the director and any
available Aftermarket and Timeline rhythm-trigger editors in one
session. Closing an owner editor returns to the hub. Its provider
summary refreshes when the hub reopens. You can also open
Tools → Rhythm Scene Director directly for automatic scenes.
**Detect providers** checks the two standard localhost endpoints.
**Test connection** checks the currently selected provider and port;
neither action enables automation or publishes events.
Use **Quick setup…** to choose existing menu, gameplay and results scenes.
It adds missing Any-mode draft rules only. Use **Dry run…** on a selected
rule to check target existence and preview the actions without changing
scenes. Review the rules, enable actions if desired, and Save.
Unknown/disconnected telemetry is never treated as idle.
Studio Mode and rule editing suspend dispatch.

For Aftermarket Cue Deck or Timeline playback triggers, enable the
director's monitoring-only option instead of automatic scene switching.
Then open the respective Tools → Aftermarket Rhythm Cue Triggers or
Tools → Timeline Rhythm Triggers. The tables are disabled by default.
A specific mode can inherit Any mode, select a different action, or
explicitly do nothing. Review the dry-run selection and enable the table.
These are state triggers, not synchronization to song audio.

## 6. Rendering performance

Keep the default synchronous renderer for normal play. The optional
`JKPS_ASYNC_OVERLAY=1` and `JKPS_ASYNC_COMPANION=1` environment
variables enable separate CPU raster workers at launch. They are
experimental; `JKPS_SHARED_RASTER_WORKERS=1` additionally selects
two shared lanes instead of dedicated workers. The latter reduced
thread pressure in isolated tests but increased input readback
latency. Neither option is required for the new panels or characters.
Do not restart a live session just to test a diagnostic. See
[performance qualification](PERFORMANCE.md) for reproduction,
profiling and cache comparison switches, measured results and limits.

## Troubleshooting

- No input: verify the selected backend, visible source, configured input names and
  controller read access. Use the editor to rebind. Do not chmod
  input devices globally or run OBS as root.
- No telemetry: test the selected provider and port. Start the provider
  and ensure the game is reporting a supported state. Add a linked
  connection health panel to inspect shared acquisition status;
  recovery after repeated failures can take up to the retry interval
  plus connection/request timeouts.
- Aiming or reactions are missing: check the selected hand/device
  and the parent feed opt-ins. A tablet's physical pressure and
  native Wayland input timing still require hardware qualification.
- No scene action: inspect the director's status and Dry run. A deleted
  scene/item, missing transition, manual override, Studio Mode or an
  unavailable provider can safely suppress actions.
- A linked HUD is unavailable: open its Properties and check the Data
  source guidance. If there are no regular Overlays, add one through
  Sources → +, then use Refresh data sources. Choose an Overlay and keep
  it visible (Data-only mode is fine). A removed parent remains selected
  as unavailable until you deliberately select a replacement. Enable the
  required telemetry, map, tablet or artwork feature on the parent.
- A linked companion is blank: show its linked overlay, or choose
  Independent inputs. It never silently changes capture mode.
- Archive fails to load: inspect the OBS log for ABI/dependency errors;
  rebuild against the installed OBS version if needed.

For full capabilities, source and build instructions, see the repository
README.
