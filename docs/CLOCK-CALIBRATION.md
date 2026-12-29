# Chart clock and calibrated input estimates

Beatprint can optionally compare physical presses with provider-reported
beatmap timing without matching individual hits to game judgments.
It does not read game memory, inject into the game, play keys, or change
the existing capture process. The feature is off by default.

## Setup

1. In Beatprint Overlay → **Linked input analytics**, enable **Chart
   clock estimate (optional)**. Choose the existing local provider in
   **Game integration and artwork**. Beatprint shares the same provider
   session and requests timing points when available.
2. Set **Assumed maximum sample age**. 250 ms is an initial conditional
   assumption, not a measured bound. Set 0 if unknown. Use a smaller
   value only with independent evidence that map samples are generated
   and delivered within that age, including caching/processing time.
   A low round-trip time alone cannot establish sample freshness.
3. Select subdivisions in **Statistics and timing** (1–8, including
   triplets and quintuplets/septuplets). Enable **Show rhythm timeline**
   to see bounded past chart-grid bands instead of the manual reference
   grid, or select **Chart clock / calibrated input estimate** in the
   linked HUD picker. Disable chart clock to restore the manual grid.

The new HUD shows the conditional rate interval, provider-reported BPM
(separate from the inferred map-clock rate), host beat interval, nearest
grid-tap offset range, and grouping summaries for a covered chart
segment. The grid is an estimate with visible uncertainty, not a
judgment, note match, input delay measurement, live audio clock, or
official game accuracy. Existing physical KPS, holds, input balance,
chords, streams, and practice statistics retain their original behavior.

## What each status means

- **Waiting / paused / stale:** no current advancing sample; break,
  pause, replay, rewind, gap or lost capture retires earlier estimates.
- **No sample age bound:** no clock estimate, even if BPM is available.
- **Acquiring rate:** observed intervals leave too many possible rates.
- **Rate only:** narrow conditional rate range, but no eligible timing
  point or confirmed covered segment. Common BPM alone never creates
  a chart grid.
- **Tempo estimate:** a map timing point and narrow rate range give a
  conditional host beat period. Classification requires a fully
  covered stable segment and a resolvable subdivision; when those
  prerequisites fail, grouping stays blank.
- **Grid estimate:** at least one bounded grid band, or an unambiguous
  closest tick for the latest eligible physical tap. Ambiguous nearest
  ticks and projection widths over 20 ms or half a subdivision are
  omitted. Only the covered recent portion is displayed.

The linked HUD does not resubscribe independently or retain telemetry
when its parent is disabled. A known input loss/reseed retires chart
coverage. The derived view excludes prior tempo segments and never
reinterprets historical physical measurements.

## Why the bounds matter

Let host = beta * map + offset with beta=1/rate. A provider sample
received at host time R and assumed to be at most D ms old constrains
the exact map coordinate's host sampling instant to [R-D,R], expanded
for host clock quantization. By intersecting pairwise interval
constraints on beta and projecting the feasible set, Beatprint can
abstain instead of pretending that low timing variance establishes
absolute clock phase. A constant unknown transport delay and an offset
shift can produce exactly the same observations. Hit-error tails
and judgment counts lack reliable per-note matching and are never
used as timestamp anchors.

Receive timestamps are captured by the transport worker before parsing
and carried separately from semantic immutable snapshots. StreamCompanion
delta messages lacking an explicit new map time, and duplicate times,
never refresh the clock. A known discontinuity increments a separate
clock epoch, including same-session rewinds; native source_ns stays
in its original clock domain. A sample-age setting is an explicit
conditional assumption for **all** current transports. No current
provider is certified to meet it in arbitrary real gameplay.

StreamCompanion source declares time in seconds, timing points in map
coordinates and currentBpm with a mod multiplier. Its currentBpm is
shown as reported, never multiplied a second time; tosu bpm.common is
also only reported. MapTiming beat_ms plus the inferred rate determines
the host beat period.
Source: [StreamCompanion MemoryDataProcessor](https://github.com/Piotrekol/StreamCompanion/blob/master/plugins/OsuMemoryEventSource/MemoryDataProcessor.cs)
and [TimingPoint](https://github.com/Piotrekol/StreamCompanion/blob/master/PpCalculatorTypes/TimingPoint.cs).
AppBridge v1 supplies source timestamps/sequence and sampled beat/phase
but no chart timing-point list, so it cannot generate an aligned grid.
Neither native source time nor an OBS presentation time is equated
with physical host time.

The 32-observation fixed-memory estimator uses a 400 map-ms minimum span,
0.45–2.25 candidate rate bounds, and 500 ms observation freshness. The
chart view is rebuilt only for new evidence, observed input or invalidation.
Classification scales profile windows relative to a 500 ms reference beat,
caps the chord window at a quarter of a subdivision and stream connection
gap at 1.15 subdivisions, and uses short chart-specific thresholds
without changing physical policy clamps. These are chart-relative input
heuristics, not note semantics. The 96-tick render cap and fixed sample
history bound dense displays. A sub-4 ms subdivision is too fine for
the host clock's practical resolution and is not classified.

## Verification

- `jkps-clock-evidence`: original 300 synthetic adversarial traces,
  containment, stale, ambiguity, reset and physical invariants.
- `jkps-clock-bridge`: DT, tempo changes, septuplets, missing timing,
  zero assumed bound, capture gaps and raw physical preservation.
- `jkps-chart-clock-obs`: real SC WebSocket loopback with timed samples;
  native OBS renders chart timeline bands and the linked HUD, then a
  reported break clears the bands. This is a controlled fixture, not
  a measurement of production provider jitter.
- `jkps-telemetry`, `jkps-sc-transport`, `jkps-appbridge` and existing
  OBS linked HUD checks cover receive/deduplication and transport lifecycle.

The unqualified conditions remain real-game source/sample-age provenance,
arbitrary continuous playback-rate changes, off-grid/tap-to-note
association and device/audio latency. The system must abstain rather
than claim exact per-hit timing under those conditions. See the
[original research experiment](../experiments/clock-calibration/README.md).
