# Beatprint clock evidence: falsification checkpoint

**Historical experiment:** the bounded estimator has since moved to `obs/clock_bounds.hpp`, with an opt-in integration in `obs/clock_bridge.hpp`. See `docs/CLOCK-CALIBRATION.md` for the production path and current limitations.

Lineage ROOT.A (adversarial) with a limited ROOT.C materialization.
Baseline public source 90220d2. Isolated research; no changes to running OBS,
provider adapters, capture, linked HUDs, existing settings, or public repo.

## Phase 1: observed constraints and counterexamples

The supplied dual-clock proposal correctly separates physical events from
provider observations. Its absolute phase-lock claim is not identifiable
under the stated observations. For any positive rate alpha:
M = alpha * (arrival - delay) + theta. Increasing every delay by c
and theta by alpha*c produces identical samples. A minimum observed
delay is not an independently known delay.

For alpha=1 and a 500 ms beat with quarter subdivisions, a constant 25 ms
delay and offset theta=0 give the same arrivals/map values as 150 ms
delay and theta=125. Matching counts, zero median absolute deviation and
identical modulo-125 ms residuals cannot distinguish these worlds.
No tap-to-note association is established. Even known rate does not
resolve absolute phase. If delay changes linearly over a short observation
window, apparent slope can also masquerade as a rate change.
Thus quarantine treating a minimum-delay envelope, modulo agreement,
equal aggregate counts, or a trailing error array as a clock certificate.
The original convergence target cannot be guaranteed for arbitrary
nonnegative delay or repeated perfect-grid taps.

Existing source:
- obs/tosu.cpp: immutable publication deduplicates values and increments
  continuity on loss/reconnect or native session change. Neither a
  snapshot acquisition tick nor provider publish time proves when map
  time was sampled. Add separate timing provenance, not timestamps to
  semantic equality (which would defeat deduplication).
- obs/tosu.cpp uses bpm.common; obs/stream_companion.cpp uses currentBpm.
  Treat them as different unqualified fields until units/rate-adjustment
  semantics are verified. Never blindly divide either by estimated rate.
- StreamCompanion provides optional normalized MapTiming and a capped
  hit-error tail; a 64-entry array with repeated values can advance without
  changing length or contents. Judgment deltas may contain misses or
  ruleset-specific events. Do not pair array positions with presses.
- AppBridge exposes source_ns, sequence, beat, phase and session; source_ns
  is explicitly not host/OBS time. Native beat/phase remain provider-only
  unless their timestamp mapping is separately established.
- obs/plugin.cpp consumes pointer changes during video_tick, which can
  introduce additional unknown delay. Compact subscriptions omit map timing.
- obs/rhythm.hpp and obs/overlay_model.hpp have separate parameterized
  analytics and physical state, but a single policy over the full 12 s
  history would retroactively relabel older tempo regimes. If integrated,
  segment by valid chart-time uncertainty and tempo region; do not change
  the physical policy in place.

## Phase 2: structural transfers

Set-membership identification: retain all clock parameters consistent
with certified observation intervals rather than a point estimate.
Clock discipline: separate observation age, rate uncertainty, offset
uncertainty and holdover. NTP uses round-trip timing and dispersion
(https://www.rfc-editor.org/rfc/rfc5905.html); a one-way observation
does not have those guarantees. Timestamp uncertainty requires
explicit provenance (https://www.rfc-editor.org/info/rfc8877/).
Data association: reject unobservable event identity rather than forcing
a best match; keep candidate hypotheses read-only unless there is
independent evidence. These are established methods, not claims of
global novelty.

## Phase 3: feasible-clock bridge

Use host = beta*map + c, beta=1/alpha. Each independently justified host
sample bracket [L_i,U_i] defines L_i <= beta*M_i+c <= U_i.
For each pair i>j in increasing map time, intersect beta with
[(L_i-U_j)/(M_i-M_j), (U_i-L_j)/(M_i-M_j)].
At a query map coordinate q, intersect the conservative projections
[L_i+min((q-M_i)*beta_lo,(q-M_i)*beta_hi),
 U_i+max((q-M_i)*beta_lo,(q-M_i)*beta_hi)].
The resulting interval contains the true host time under the stated
affine-segment and bracket assumptions (modulo floating-point roundoff).
It may overestimate uncertainty; it does not invent precision. No
certified upper bound on sample age means no bracket; use no calibrated
phase. A request/response envelope only qualifies if provider sample
generation is known to occur within that request, not when cached data
can be returned. Local measurement and source protocol must establish it.

The fixed-memory C++20 prototype keeps 32 samples, 400 map-ms minimum
span, rate range .45–2.25, 500 host-ms freshness, bounded query distance.
Reject impossible slope/intersection, invalid, missing or out-of-range
brackets, any rewind or same map-time sample, pause and epoch transitions.
Freshness, epoch and playing flags are adapter contracts; the
prototype does not infer them from provider counters or transport.
No per-observation heap allocations in ClockBounds; quadratic work over
32 observations, not a runtime benchmark. No live state changes.
It is not a production clock synchronizer. Floating-point rounding,
timestamp units, rate changes that remain inside the feasible region,
transport provenance, native ruleset semantics, and tick attachment
still require qualification.

## Phase 4: executed evidence

Run from repository root:
    g++ -std=c++20 -O2 -Wall -Wextra -Werror -Iobs obs/tests/clock_evidence_test.cpp -o /tmp/beatprint-clock-test
    /tmp/beatprint-clock-test

Also passed with -O1 -g -fsanitize=undefined -fno-sanitize-recover=all.
Seed 20261229, 100 trials each at .75, 1, 1.5; 40 observations/trial,
200 ms nominal cadence, uniform synthetic delay 0–250 ms. Reordered
observations dropped in harness. At source sample 7 (1.4 s after start)
296 of 300 trials had an in-order sample; four excluded explicitly.
Rate qualification = width <= .06; host-phase interval qualification =
width <=20 ms at the current map coordinate, not beat alignment.
- Broad certified [arrival-250,arrival] bracket: rate 3/296,
  host interval 1/296.
- Hypothetical independently trusted +/-2 ms sample bracket: 296/296
  for both (clipped at arrival).
- Every returned rate/host interval across all traces contained the
  synthetic true value, within test numerical tolerance.
- Deterministic wrong-phase alias, fixed-delay ambiguity, stale state,
  pause, epoch, 1 ms rewind, contradiction and absent-bound checks pass.
- Actual Model, RhythmHistory, PracticeTracker and map_ticks headers
  compile; physical press count, rolling rate, a hold occupancy value,
  practice count and original rhythm summary unchanged across a derived
  alternate policy query. No fabricated phase from empty timing or
  before first timing point. Not a full plugin integration test.

These are synthetic brackets, not measurements of actual tosu/SC/AppBridge
delay, nor evidence that taps can be assigned to game notes. In
particular the +/-2 ms arm is conditional, not a promised feature.

Discovery record: ROOT.A; parent ROOT; candidate "Feasible-clock bridge";
signature: clock alignment | interval-feasible slope/offset set |
pairwise bracket constraints | reject ambiguity and hold physical
truth separate | stale/contradiction invalidation | unavailable
trusted sample bounds and within-bracket rate transitions |
replace point-lock claims with measurable uncertainty.
Novelty 1 (established set-membership math in new project context),
Integrity 2, Utility 2, Falsifiability 3, Horizon 3.
Status PROVISIONAL as an engineering candidate; original unconditional
phase-lock hypothesis REJECTED. LINEAGE TERMINATED (ROOT.A) at this
experiment rather than claiming originality or dispatching imaginary
children. Harvest: uncertainty-qualified timing annotations and
falsifiable timestamp provenance contract.

## Phase 5 / next materialization gate

1. Instrument receive/sample-generation brackets on each provider, using
   exact transport/session/sequence and known time units. Distinguish
   data age, receive-to-OBS tick delay, pause from break, and phase
   freshness. Use real loopback fixtures; no game memory or input spoofing.
2. Separate optional chart overlay from existing physical metrics.
   First ship only independently qualified duration scaling when active
   beat semantics and rate are known; phase requires anchored MapTiming
   plus narrow host projection, with abstention otherwise. Do not
   infer BPM semantics from field names, or multiply DT twice. Keep
   chart summaries per stable tempo segment; explicitly mark provenance.
3. Reproduce 0–250 ms coalescing, constant latency, pauses, changes in
   rate, missing and repeated tails, and independently timed input
   fixtures. Prove capture, holds, attempts and default rendering
   unchanged; report coverage AND errors. No per-hit labels unless
   independently supported.
4. Orthogonal ROOT.B possibility: worker and render clocks are already
   local; observe actual dispatch/completion/consume times. Schedule
   using upper-quantile service time before a measured presentation
   deadline, not minimum latency or a speculative PLL. Keep urgent bypass,
   latest-wins, watchdog and synchronous default, no graphics thread
   waits. Benchmark cold/idle and contention, callback and whole-process
   CPU, missed transition rate and p95 end-to-end visual age together.
   This separate rendering hypothesis remains untested.

Do not integrate or publish this experiment without qualification.
