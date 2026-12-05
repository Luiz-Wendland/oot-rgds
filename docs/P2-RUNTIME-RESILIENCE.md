# P2.R — Runtime resilience under GPU overload

Status: R.A IN PROGRESS. Critical and high-priority implementation host
gate 47554702519 passed at 3a353186f58388eb41d57defba5764d7e4844684.
P2.11 remains open; P2.12 acceptance and merge remain blocked. This is a
corrective extension, not a reset of P2 or a replacement for P1 fidelity.
Host regressions are not physical performance or panel acceptance.

## Evidence

- Issue #5: https://github.com/Luiz-Wendland/oot-rgds-native/issues/5
- Historical matched profiling: #3 and #4. Per-pass GPU timer attribution
  is not trusted; retain the exact baseline identity caveat.
- Physical session:
  https://raw.githubusercontent.com/Luiz-Wendland/oot-rgds-native/f9457aba79b992e4a51af7a14b8784ddb8c994a5/evidence/oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log
- Game 7db4f8c, preparation 049977d, BananaOS 0.6.0.1, Mali-G52/Panfrost.
  Cache ROM=ok bundle=ok, 1179 external ranges restored, 1024x1536
  stacked drawable, SDL ALSA PCM16 stereo at 32000 Hz, device buffer
  512 frames. Normal exit. Genuine cold first-run UI is not certified
  by this cache-hit session.
- User reports 1024x768 target 30 is playable, audio distortion and
  image flicker when higher target falls. Session has mixed settings;
  do not assign every window to a resolution or certify panel FPS.
- Windows ending at ticks 600/700/800/900: host swaps/s
  58.11/37.09/39.07/35.95; logic Hz 19.70/12.45/13.24/12.11;
  maximum pump gaps ms 37.90/67.36/181.73/240.50; cumulative empty
  queue observations 8/13/89/122. Session total 251 observations,
  zero rejected submissions. Queue observations are not ALSA xrun
  counts. In window ending 800, 180 expired pump opportunities,
  swap time 4.107 s aggregate over 295 calls. Correlation is not proof
  of exact flicker mechanism or of the source of every stall.
- Windows ending 2700/2800/2900 at target 30 have ~29.92 host
  swaps/s and ~19.95 logic Hz; empty observations 234/234/235.
  Resolution is not proven for these exact windows.

## Contract

Preserve P1.10 graphics, original 20 Hz logic, real interpolation,
canonical depth/capture data, both panels, input, original saves, and
ROM-free preparation. ARM64 GLES/Panfrost, stock kernel, public
Actions only. No silent lowering of resolution, fast-math, duplicate
poses counted as new images, unbounded catch-up, extra in-flight
frames or unproven threaded access to donor game state. Never hide
an error by deleting saves/cache, suppressing counters, or pretending
a missed pose met its deadline. Use bounded telemetry and short device
screening; stop on power/thermal anomalies.

## Execution order and gates

### P2.R.0 — Reproducible evidence and baseline
- R.0.1 Pin exact runtime/recipe/prep identifiers; preserve rollback.
- R.0.2 Parse #5 per-window audio, frame, host stage and GPU counters;
  distinguish mixed configuration and missing data.
- R.0.3 Add timestamped mode/scene transitions with resolution, target,
  drawable, frame/logic IDs; reconstruct the strict route harness if
  available, otherwise label tests manual. Collect short bounded event
  traces for queue low/empty, pump, draw, compose and swap.
- Gate: host parser rejects inconsistent identities, windows and units.
  Reproduce scheduling failure with fake time (including ~240 ms
  stall); no claim of reproduced physical flicker without evidence.

### P2.R.1 — Audio-first scheduling (highest priority)
- R.1.1 Audit wait_until, Port3ds_PumpAudio, AudioTaskRun, mapped ranges,
  synchronous tasks, PCM ownership and original timing semantics.
- R.1.2 Service due audio at safe boundaries before optional render
  work, after blocking operations and in wait. Count pump deadlines,
  reasons and late starts; never pump a re-entrant donor path.
- R.1.3 Add bounded queue low/high watermarks. Evaluate prefill/reprime
  A/B (e.g. 32/48/64 ms) and queue latency; distinguish empty detection,
  SDL pause/restart, rejected submissions and actual audio underruns.
  No giant queue to mask sustained overload.
- R.1.4 Avoid skipping useful audio opportunities just to preserve
  an optional frame deadline. Avoid unlimited catch-up or synthetic
  PCM. Validate menu, suspension, resume, shutdown, audio failure.
- Gate: injected draw/swap overruns, queue drained/primed, exact
  production accounting, no busy spin or deadlock. A single
  uninterruptible swap can still exceed queue duration; R.4 handles
  this remaining architecture problem.

### P2.R.2 — Deadline-aware presentation
- R.2.1 Model separate 50 ms logic deadlines and 16.67/33.33/50 ms
  presentation periods. Estimate remaining cost from recent measured
  submission, swap and audio; keep warmup/mode resets separate.
- R.2.2 Skip optional interpolated work BEFORE submitting it if the
  budget cannot fit audio and required work. Preserve canonical data
  lazily only where the game contract permits. No repeated images
  counted as real FPS. Count policy skip vs deadline miss vs reject.
- R.2.3 Bound sustained backlog, hysteresis and recovery to requested
  rate; do not permanently change the user's selected mode. Keep
  nominal 30/60 cadence when headroom exists. If required work alone
  exceeds 50 ms, disclose logical slowdown; do not invent recovery.
- Gate: fake clock at 20/30/60, sudden and sustained overload, mixed
  cost and recovery, no logic catch-up burst, canonical dependencies
  and 320x240/60 unaffected.

### P2.R.3 — Flicker and complete-frame transactions
- R.3.1 Isolate fixed-mode overload from resolution and FPS changes;
  identify which screen and whether scene geometry, black frame,
  stale composition or display handoff. Collect frame IDs and bounded
  transition traces, not synchronous per-frame readbacks.
- R.3.2 Audit recorded pose lifetime, framebuffer/texture generations,
  discard/invalidate, swap_ready, failed/interrupted composition,
  canonical/preview paths, dirty lower panel and resize publication.
- R.3.3 Only present complete coherent stacked frames. If a deadline
  or recoverable presentation failure invalidates a candidate, retain
  the last complete displayed image when supported; no extra queued
  frames or early overwrite of data used by game logic. Atomic
  resolution/FPS transition and validated rollback on allocation failure.
- Gate: RGBA/D24 comparisons, two-panel composition, fault injection,
  transition and recovery, no new flicker/geometry artifacts in device
  testing. Do not remove P1.10 dither/interpolation fixes.

### P2.R.4 — Audio/render decoupling if safe-boundary scheduling is insufficient
- R.4.1 Quantify the largest noninterruptible draw/swap sections and
  whether P2.R.1–2 provide enough headroom. Audit donor mixer/task
  access to shared game state and lifetime; require an ownership proof.
- R.4.2 Prototype a bounded PCM handoff/consumer only if useful.
  SDL already consumes queued audio asynchronously; a new consumer
  alone cannot synthesize missing PCM when the main thread stalls.
- R.4.3 If independent synthesis is necessary, design safe immutable
  task handoff, explicit synchronization and shutdown/suspend protocol;
  no naive concurrent Port3ds_PumpAudio or GL calls. Avoid changing
  original game/audio semantics. No worker if evidence/ownership
  does not justify it.
- Gate: race/lifetime stress tests (TSan/UBSan where feasible), queue
  bounds and PCM sequence, shutdown, pause/resume, latency comparison;
  ship only a proven path.

### P2.R.5 — GPU headroom (second optimization pass)
- R.5.1 Reuse #3/#4 and P2 material census; rank real fragment workload
  at fixed 30/60 modes. Avoid interpreting aggregate swap time as
  per-shader GPU timing.
- R.5.2 Inspect water/transparency, overdraw, canonical materialization,
  texture traffic and framebuffer tile store/load. A/B only exact
  work reductions, default-off experiments unless supported.
- R.5.3 Preserve P2 shader/texture/geometry wins. Investigate CPU
  overhead of audio and logging as secondary costs; no broad rewrite.
- Gate: isolated and combined visual/depth equivalence, bounded resource
  growth, device deltas measured with same scene/settings.

### P2.R.6 — Consolidated public ROM-free candidate
- R.6.1 Regression gates for SDL/GLES, GBI, scheduling, audio, allocation,
  texture lifetime, dual screen and original saves. Verify first-run
  screen/progress and second launch, including interrupted cache.
- R.6.2 One pinned public ARM64 build after host tests; reuse existing
  SDK within job. Archive source/ELF/recipe/ZIP identities, rollback,
  no proprietary data or private builds.
- Gate: CI success and independent archive audit. No physical claim.

### P2.R.7 — Physical acceptance and P2.12 closure
- R.7.1 Smoke: cold preparation, cache hit, save, touch, menu,
  Kokiri particles, Kakariko fog and Zoras water. Both panels.
- R.7.2 Short fixed-settings runs: 320x240/60, 640x480/60,
  1024x768/30 and 1024x768/60 overload; 480x360/60 and 20 Hz
  presentation as useful controls. Use same scene/route where possible,
  mark mode changes separately, repeat if safe. Avoid mixed windows.
- R.7.3 Report logic Hz, distinct presentations, p95/p99/max frame
  intervals, GPU activity per scope, audio pump gaps, empty observations
  and actual underruns if measurable, queue latency, visual/video
  observations, temperature and power. Compare no-flicker/audio
  stability under controlled overload before/after.
- Acceptance goals (not guaranteed physical capability): 320x240/60
  remains nominal (19.8–20.2 logic Hz, >=59 host distinct swaps/s);
  640x480/60 is main performance target; 1024x768/30 stable playable
  target; 1024x768/60 stretch. Under overload prioritize logic and
  audio over optional interpolation, not a fake 60 FPS. Aim for zero
  new empty-queue observations after startup in steady supported modes,
  zero visible flicker/audio glitches in test windows and no repeated
  240 ms pump gaps. Establish latency and p99 budget using R.0 traces;
  do not equate host swap rates with panel scanout.
- R.7.4 Record actual limits and unresolved defects; close P2.11/P2.12
  only after acceptance. Merge/freeze with rollback only then.

## Next action

P2.R.0 followed by P2.R.1 and P2.R.2 as a coordinated implementation,
with R.3 in a separately testable path. No new physical run requested
for every small commit. Host tests per block, one integrated candidate,
then short physical acceptance; any device-only blocker must be
explicitly identified. This roadmap is a documentation proposal;
all R phases are pending implementation and verification.

## Execution order approved on 2026-12-05

Critical first: R.1 and R.2, then R.3; perform only evidence/telemetry
prerequisites required by these changes. High: finish R.0, evaluate
R.4 only if still necessary, then R.5. Add R.A (complete audit) before
R.6 and R.7. R.A reviews every P1/P2/P2.R change, graphics/audio,
memory/ownership, settings, first-run/cache, both panels, original
saves, performance counters and rollback. No ARM64 build or new device
test until the host audit passes and R.6 is explicitly started.

## Critical block 1 — candidate implementation (host CI pending)

R.1.1: audited native single-thread path and pinned donor pump. The
native 0007 patch executes Port3ds_PumpAudio_impl synchronously;
AudioMgr_HandleRetrace touches game/audio state, so no new worker.
R.1.2 / part of R.1.4: one due pump at safe boundaries before logic
and before eligible poses, plus the existing wait. A video deadline
ends that wait, but no longer cancels useful audio opportunities by
itself. Severe lateness or an over-period pump still bounds catch-up.
No audio format, queue size, PCM or mixer changes. No pump inside a
logic update or GL call; cannot interrupt an already blocking swap.
Existing suspend/menu paths remain responsible for queue state.
Reference RGDS_P2R_AUDIO_FIRST=0 retains old wait-only policy.

R.2.1–2 initial candidate: optional admission uses separately learned
host draw, uncapped swap and hidden canonical costs (bounded samples,
fast rise/gradual fall). Reject optional work before draw if its
estimated cost cannot fit the remaining slot or mandatory canonical
budget. Preserve canonical, original 20/30/60 request, capture and
no catch-up. No claim that this guarantees 20 Hz under mandatory
overload. Reference RGDS_P2R_BUDGET=0 retains old admission.
No change to swap lead policy yet. 30 Hz hidden canonical cadence is
preserved; audit visible fallback during starvation in R.2/R.3.
Reset estimates on mode/resolution/resume; log actual mode dimensions
and per-window policy skip, boundary pump and lateness counters.
These are host estimates, not GPU timings.

Tests retain all reference fake-clock cases and add sustainable
20/30/60, 240 ms injected swap stall, first safe audio boundary,
mandatory canonical and optional recovery. R.1.3/5, R.2.3 and R.3
remain pending. Do not label physical audio or flicker resolved.

## Critical block 2 — prep UI and 30 Hz no-presentation gap

Public host run 47550645383 approved critical block 1 (ARM64 job
intentionally skipped). Reopen the cold preparation display gate as
P2.R.UI, CRITICAL, before the high-priority stages. Inspect 049977d
rather than substituting dummy SDL reconstruction for panel testing.
Upper gets an independent heartbeat and elapsed time even with a
stalled measured count. Align physical setup with game startup by
clearing inherited EGL_PLATFORM; perform bounded marker recheck
after first real swap with power readback diagnostics. Both panel
snapshots, host real stacked GLES fixtures and safe local device
probe included. Actual lower panel on/off, cold generation, game
handoff, warm launch and physical photos/logs remain device-only.
No deletion of the main ROM, cache, options or saves.

R.2.3 partial: in budget mode, 30 Hz cycles where the scheduled
intermediate was missed/rejected must not also hide the mandatory
canonical. Promote that canonical to one real visible presentation
and count it separately. Preserve exact sustainable cadence and
reference policy; no extra framebuffer or duplicate counted frame.
Fake clock covers late and rejected intermediate followed by
recovery. This is a no-presentation gap fix, not a confirmed cause
of visible flicker. Remaining R.1.3/5, R.2.3 pacing recovery and R.3
transaction audit are still required. No ARM64 build in this block.

## Critical block 3 — queue observability and presentation ownership

Prior CI 47551120467 (prep-only repack) and 47551120507 (full host)
passed. Device issue #6 remains open; the host results are not panel
scanout evidence. The new prep-only artifact reuses the original P2 ELF,
not any P2.R scheduler code.

R.1.3/5 candidate: retain the 32 ms initial/reprime default; accept
only explicit RGDS_P2R_PRIME_MS=32/48/64 for isolated device comparison.
Invalid values fall back to 32. No change to 32 kHz, SDL device period,
mixer feedback margin, synthesis/retrace rate, 6400-frame queue cap or
PCM order. Count prime completions and sample raw queue exactly before
each actual pump, only while started and unpaused. Low means <512
queued frames, not measured output latency; empty sample counts are
not ALSA xruns and differ from existing submit-side empty observations.
Do not auto-adjust buffer or pump frequency from this proxy. The
physical latency/continuity tradeoff and high-water decisions remain
open; do not ship a larger default without data.

R.1.4/5: in audio-first mode pending menu/suspend suppresses mixer
calls in both boundary and wait paths, pauses the sink, and waits
for the next owner deadline rather than spinning on stale audio_due.
Resume/menu owner restores audio via its existing path. Wait-only
reference remains unchanged. No new audio thread.

R.3.2–3 candidate: consume pending swap token before actual request;
invalidate on suspend/resume, direct menu composition and close.
A complete frame rendered before suspension cannot be presented twice
after the resume owner has composed and swapped a new stack. Actual
SDL fixture verifies stale token rejection and a single resume swap.
No extra frames, forced sync or new readbacks. This does not prove
the cause of physical flicker. Still need targeted overload traces,
resolution changes, renderer target lifetime and controlled device A/B.

R.0 prerequisite: strict parser validates runtime drop/pump partitions,
30 Hz fallback scope and queue sample ranges while retaining per-window
gauges/extrema instead of summing them. Historical parser remains
compatible. New tests cover invalid profiles, 32/48/64 ms startup and
reprime, pause, empty sample, blocked audio wake and stale swap token.
Host CI pending; ARM64 and physical validation deferred.

## Critical block 4 — FBO transition guards and isolated invalidate A/B

Previous consolidated public host run 47551687744 passed, including
block 3 audio/queue/parser, stale swap ownership and donor fixtures.
Physical audio continuity and actual flicker remain unverified.

R.3.2/3 candidate: exact supported resolution sizes are validated
even for cached targets; reject out-of-range, unprepared, incomplete
or active-record selection. Preparation/selection remain separate;
the selected future render target must not replace the texture of
the last completed draw before a new complete draw. Failed target
allocation must leave the prior target usable. Also refuse default
framebuffer composition before any invalidate when an earlier
renderer error is already latched. These are defensive lifetime
fixes, not a diagnosis of the physical flicker.

For isolated R.3.1 physical A/B, add two startup-only diagnostic
environment switches, each disabled unless exactly "1":
- RGDS_P2R_COMPOSE_CLEAR=1: replace full-overwrite default FBO
  invalidate hint by original black clear, preserving all other work.
- RGDS_P2R_KEEP_UPPER_DEPTH=1: omit dead upper depth invalidate hint.
  No shader, draw order, dither, canonical capture, output size,
  scheduling or new buffering changes.
Default behavior remains the validated P2 path. Existing compile
switches still bound the enabled paths. Log effective flags once
per context. Never enable experimental switches in the default
launcher or use them to hide failures without physical A/B.

New ROM-free GLES fixture runs actual 1024x1536 pbuffer, six preset
transitions (0,3,1,2,3,0), three real poses per preset, opaque and
translucent depth-tested draws. Check preserved prior composition at
selection, invalid/active selection, complete stacked RGBA and
canonical RGBA/D24 against the original hint configuration. Compare
all four profiles byte-for-byte via temporary host stream and verify
actual hint/clear counters. Existing injected texture-allocation
failure fixture now verifies that selecting the rejected target is
safe and a new canonical draw still works. No new production
readbacks or forced synchronization. CI pending; hardware-specific
invalidate behavior, fixed-mode overload flicker and actual
resolution transitions still require the final device test. No
ARM64 build.

## Critical block 5 — whole-slot expiration after completed rendering

Prior 4c3fd64 host native gate (including the new Plus-shaped FBO
fixture) passed in run 47552074851; donor stage still running when
this block began. Do not infer device scanout behavior.

R.2.3/R.3.1: completed optional poses were always submitted even if
rendering or the following wait had consumed the entire next slot.
Suppress only a clearly expired optional swap (actual monotonic time
at or beyond next eligible slot / mandatory 50 ms boundary), not a
small completion miss. At 60 Hz pose 1 expires at slot 2; pose 2 and
both 30 Hz intermediate phases expire at the current logic boundary.
A skipped 30 Hz intermediate promotes its canonical, as in block 2.
Use the existing discard callback to consume a complete pending
composition, then continue the same record; no readback, cancellation
of queued GLES work, extra framebuffer or duplicate swap. If wait
aborts, consume the pending token before returning. Canonical draw,
capture, preview, depth and logic contracts unchanged. The reference
RGDS_P2R_BUDGET=0 retains the old presentation policy.

Telemetry distinguishes completed rendered work from expired swap
requests, before/after wait. Do not subtract GPU work from draw time
or misclassify completed draws as pre-draw omissions. Strict parser
checks cumulative/window expiry partition and
draws = swaps + hidden canonicals + expired rendered poses in new
complete windows; older logs do not gain invented zero counters.
Retain existing host draw-rate definition, add explicit presented-pose
rate (host requests, not physical panel FPS).

Fake-clock regression covers both rates and expiration boundaries,
small misses, recovery, reference and aborted wait. A 240 ms swap
already in progress still cannot be interrupted. Actual driver/panel
flickering, audio and pacing must be measured on hardware at R.7.
No ARM64 build in this block. R.3 completion still requires coherent
trace and review of ownership at input/suspend boundaries.

## Critical block 6 — presentation ownership and mid-record resume

Public host run 47552326429 passed block 5, including all donor
regressions. Still no physical diagnosis.

R.3.2/3/4: SDL event pumping in waits now also samples existing lid/
system-resume state, without committing controller/N64 input,
running the menu, or making GL calls. Pending menu, suspend or
resume suppresses new optional rendering and mixer advancement,
regardless of the audio-first reference flag. Poll again after draw
and immediately before requesting a swap. Consume pending composed
tokens instead of presenting a frame after ownership has changed.
A completed draw remains counted, separately from pre-draw skips
and deadline-expired poses. Canonical capture, preview, depth and
original logic record remain mandatory. Do not enter menu mid-record.

When suspension is observed during an already sealed record, defer
canonical until the existing suspend owner restores context and
panel/audio state. Resume helper can omit its direct swap; the
mandatory canonical then completes the same record, with a fresh
clock anchor and a complete stack, rather than showing the
intermediate. At a pending menu use a complete canonical image
even if normal 30 Hz policy would hide it, but do not request a
gameplay swap; the menu owns its own compose. If an owner arrives
after canonical composition, consume the token and let the next
logic boundary handle it. Existing direct resume/menu callers
retain their dedicated presentation path. No additional buffers,
readbacks, mixer thread or GPU synchronization. A swap already
inside SDL remains noninterruptible.

Add counters for owner-suppressed optional work (subset of
suppressed), interrupted completed optional and canonical draws
and owner restore wall time separate from draw/wait/audio spans.
Strict parser preserves old schemas, rejects inconsistent new
partitions and does not count interrupted draws as swap requests.
Fake-clock cases: menu before/during/after optional draw, capture
canonical, actual-rate recovery and 2 s mid-record suspend/restore.
SDL/GLES case: seal geometry, prepare intermediate, suspend, restore
without direct swap, finish same canonical and one new swap.
No actual device/panel/OS suspend verification in host fixtures.
Host gate pending, no ARM64 build. After integrated host acceptance,
finish the high-priority diagnostic/decoupling/GPU blocks, then
R.A full audit. Any physical uncertainty remains an explicit gate
for R.7 and P2.12, including issue #6.

Follow-up review: service the audio boundary before the final canonical
restore. Preparation checks events and restores last, returning whether
the menu owns presentation; do not run another event pump between
restore and canonical draw. The normal optional path still checks
ownership after audio. Avoid a duplicate SDL/lid/boottime poll in the
audio callback at a pose boundary. Test a suspend detected in that
last audio callback and the single canonical after restoration.
A suspended system can still intervene asynchronously inside a driver
call; this is the last safe synchronous boundary, not a kernel lock.

## High-priority block 1 — evidence separation and audio ownership audit

R.0.1–2: add a separate descriptive ordinary-session reader; do not
weaken the strict matched-route p2_report gate. Pin the issue #5
physical log by immutable commit and Git blob
9f908e0ee7be231ee1bf4d59909adf4634d7955c. Actual session has 34
complete windows (through tick 3400), 245 submit-side empty queue
observations in those windows, 251 at exit, six in the unwindowed
tail. The 700–800 window has 76 new observations, 181.730 ms peak
pump gap, 180 expired opportunities and 4107.101256 ms aggregate
swap time (295 calls). No logged owner/settings transition there.
The 800–900 window has 33 new observations and 240.504 ms peak
gap, but includes a settings menu. Do not attribute its entire
elapsed time to GPU stalls. At ticks 2700–2900, target 30, only
one new observation across the three windows; exact resolution
still unknown. Historic menu apply log omits resolution, so never
infer it from FPS. Preserve source/byte hash, raw integer windows,
event boundaries, optional P2.R gauges and unwindowed tail.
Host swap rate is not physical display FPS. Test pinned physical
log and strict negative cases in public host CI. Further bounded
event-level tracing and strict matched harness remain R.0.3.

R.4.1 source audit of pinned donor 2e5f5864:
- src/code/audio_thread_manager.c AudioMgr_HandleRetrace owns
  previous rspTask, mutable scheduler queues and completion handshake.
- src/audio/internal/thread.c AudioThread_UpdateImpl mutates
  gAudioCtx, advances AI ring index, submits prior AI buffer, invokes
  gAudioCustomUpdateFunction, processes DMA/load/reset and game
  command queues, generates ABI commands referencing mutable buffers.
  AudioThread_ResetAudioHeap and GetChannelIO share reset/sequence
  state; the game reads these synchronously.
- port/src/ultra_shims.c and native patch 0007 implement a synchronous
  retrace/reset acknowledgement; native banana_game_loop.c
  Port3ds_AudioTaskRun refreshes shared mapped-range state and
  calls PortAudio_RunTask synchronously. No ownership proof for
  concurrent synthesis or ABI task execution.
- port/banana_audio.c already hands PCM to SDL_QueueAudio, whose
  device consumes independently; another PCM consumer does not
  create samples during a stalled producer. A worker that copies or
  queues the same PCM adds latency/ownership without solving the
  missing production. A mutex around the entire producer/game
  update would not solve the GL stall without broader refactor.

Decision R.4.2–3: no concurrent mixer or duplicate consumer in this
candidate. Conditional no-go, not a claim the 240 ms stall is cured.
Reassess only if integrated device traces after R.1–3 show continued
starvation dominated by noninterruptible render/swap, and require
explicit task/ABI/AI-buffer ownership, reset/DMA ordering and race
stress proof. No changes to audio engine, rate, queue cap or game
semantics in this diagnostic block. Continue high-priority R.0.3 and
R.5 only on measured evidence; R.A before ARM64 integration.

## High-priority block 2 — fragment opportunity census and reopened UI

Host gate 47553079044 passed block 1. Issue #5 window 700–800:
33116 geometry submissions, 12981 blending, 1604 cutout, 1618 DEC,
11221 with shader discard, 38 texture uploads (125056 bytes),
0 RGBA reads. 4107 ms aggregate swap across 295 calls; no per-engine
profiling in this session. These counts are not fragment timings.
R.5: record per-window count of exact CC9 constant alpha threshold
passes on depth-tested input batches, excluding DEC/edge/COPY/
pattern/other discard and preview/logo. No shader variants, flags,
coverage, render targets or blend changes; first measure prevalence
before risking shader proliferation or extra compile stalls. No
claim of measured performance gain yet.

User reopened critical UI: match simplified Mario 9eed9f3, reuse
exact menu font, keep upper live progress always; lower only action,
bar, count/heartbeat. Preserve error Retry/Back. Add actual stock
Mario launcher helper before prep/after teardown and explicit safe
isolated Ports entry/probe. Host GLES snapshots and shell fixtures
plus repack of original P2 ELF; actual cold lower-off/transition/
warm-cache photos pending in issue #6. Return to R.5 after host gate.

Follow-up tests: candidate alpha threshold equality (case 8)
counts exactly one eligible input triangle; all other existing
safe-elision scenes remain noncandidates. This is a census and
does not change shader output or prove a hardware speedup.

## High-priority block 3 — exact effective replay registers

Both final UI host/repack gates 47553934999 and 47553935007
passed. For #5 window 700–800 there were 19906 fog draws, 596 DEC
alias exits, 1782 FBO binds, 127996 replay state calls, 0 canonical
materializations and 38 donor uploads. No proof that fog draws
are dominated by quantized primitive fog, nor that alias transitions
dominate GPU time. Do not sample attached depth or change DEC order.
Alpha-pass shader variants remain conditional on physical census.

R.5: under the existing EFFECTIVE_STATE gate compare the actual
uploaded fog register (identical RGB and identical five-bit primitive
fog weight) and alpha threshold (coverage clamp 32, never cycle0).
Identical uniforms need no redundant writes and adjacent equivalent
batches may merge. Geometry, order, texture ownership, scissor,
depth, raw independent blend weight and raw cycle0 tests unchanged.
Skip reasons still calculated before merging. No new shader,
synchronization, render target or precision reduction.
RGDS_P2R_RAW_REGISTERS=1 at context creation restores raw comparisons,
independently of other P2 improvements. Counters distinguish newly
possible merges and fog/alpha uniform skips, not measured GPU time.
Extend 256-byte fog oracle with expected 224 additional merges in
primitive-fog mode; new coverage/forced-split/cycle0/fog/blend cases
cover all three poses and D24. Host gate pending, physical benefit
not measured. R.0.3 bounded stall trace remains next before R.A.
No ARM64 build.

## High-priority block 4 — bounded host stall attribution

7aeaa5e host CI 47554390947 failed compilation: the new replay fog
call passed one argument too many. Correct to the actual two-argument
uniform_fog_color signature. Keep previous exact-state algorithm.
Run the same optimized executable with the raw-register runtime
fallback in a separate renderer lifecycle, in addition to the
all-off compile reference. No graphical acceptance from failed CI.

R.0.3: use existing monotonic before/after timestamps to aggregate
six fixed-size report-window spans: record (excluding intentional
resume/menu time as in existing timing), pose draw including rejected
attempts, accepted swap, actual PCM pump, pump start-to-start gap,
and successful shader construction. Each has calls, invalid clock
samples, total/peak duration, counts at >=16.666667/50/100 ms, first
peak tick and pose (hidden canonical flag where relevant). Shader
has no tick; its elapsed time is nested, never summed with record.
Audio gap overlaps other spans and is not a device xrun. No new
clock reads, allocations, GL queries, per-event fprintf or changes
to scheduling. Exactly six lines per 100 completed logic ticks.
Existing monotonic owner and resume behavior retained. Re-emit mode
after a presentation epoch change, even if size/rate unchanged, so
the descriptive analyzer recovers the actual resolution following
menu/resume. Strict reader validates complete span schema, counts,
duration/threshold consistency, draw/swap totals, tick/pose/hidden,
shader totals and old-log compatibility. Retain alpha and register
census in ordinary-session reports. The peak is a host call wall
time, not a physical flip or proof of GPU attribution; no event-level
causal matching beyond peak location. Existing matched replay gate
unchanged. CI pending; no ARM64 build. Next R.A only after host gate.

## R.A.1 — Input configuration audit and 0% default

Host gate 47554702519 passed the exact replay-register changes, new
stall analyzer, native GLES, prep/cache and pinned donor GBI tests.
ARM64 intentionally skipped. Start R.A; do not mark the integral
audit complete until all subsystems are reviewed. As requested, align
new OoT profiles and Defaults with Mario: RGDS_DEADZONE=0 instead of
12, sensitivity still 100. One shared initializer covers initial
live settings, missing files and Defaults (Vanilla inherits the same
base). Explicit saved values, including 12 and 0, are authoritative;
no migration or automatic rewrite on load. An old profile omitting
the key receives the new default. No change to range 0..40, menu
step 4, slider, sensitivity limits/step, SDL axis mapping, deadzone
conditioning, game-side input, or camera filtering. Add active
deadzone/sensitivity to the existing single startup settings log.

Host gate: fresh temp profile, explicit 12 and unrelated values
preserved byte-for-byte on load, real menu controller/slider bounds,
cancelled Defaults, applied Defaults, explicit 0 retained across
exec of a fresh process, all legal stored values 0..40, unchanged
80/127 linear quantization across every signed 16-bit input.
No physical stick evidence from host tests.

Device gate R.7 (combine with issue #6 isolated Ports entry; only
the final integrated ELF contains this change): use prep_ports_probe.py
setup with a separately extracted candidate. Main ROM/cache/saves/
config untouched; the probe makes an independent copy of ROM and
an empty test data root. Test new profile 0 and sensitivity 100;
walk slowly with Link, move aim by small increments with slingshot
or bow, release stick and observe drift at rest (both axes; test
after movement too). Record visible behavior, not just UI or SDL
axis integers. The existing RGDS_INPUT_TRACE=1 may be enabled only
for a short isolated diagnostic launch if needed. Close test game,
edit ONLY test config/options.txt to explicit deadzone=12 and
sensitivity=100 (or select 12 using Controls); restart and verify
12 in menu and startup log. Choose X Defaults then Start Apply,
verify 0, close and reopen same isolated entry: verify 0 loaded,
sensitivity 100, cache reused. Do not copy main save files; create
a local save in the isolated profile if the aim test needs one.
Use prep_ports_probe.py report to confirm unchanged main input
hashes after the cold/warm sequence. Attach only logs and
observations, never ROM/cache/saves/ELF. Physical idle drift, slow
walk and fine aim remain unverified without device access; 0 is not
a guarantee of zero hardware drift. No ARM64/private build in R.A.1.

## R.A.2 — Presentation ownership and physical-test isolation review

R.A.1 public host gate 47555198537 passed all native, preparation,
parser and donor regressions at ef17cad. Deadzone physical test
remains pending. ARM64 intentionally skipped.

Audit found that the existing event-only presentation poll handled
touch menu open and lid/resume, but did not sample the separate F2
evdev descriptor until the next logic/menu update. Reuse the existing
F2 detector at safe owner boundaries, consume only its pending
settings request once, retain quit precedence at its original
logic boundary. No new hotkey mapping, N64 input commit, menu
execution, setting changes, GL calls or direct swap in the poll.
Do not process the early request during suspend/resume, lost input
focus, scripted input or panel probe. Canonical side effects and
owner-discard behavior remain in frame_clock. Tests: hotkey helper
preserves simultaneous quit, actual SDL/GLES pending frame and
injected completed F2 request before next logic; no old pose swap,
canonical still completes, menu makes its own swap, no repeat.
The injected request proves host ownership routing, not physical
ADC/SDL chord recognition.

Audit also found the isolated Ports preflight checked only named
directories, allowing a nested symlink or hardlinked save/cache
file to alias main data. Refuse unsafe entire test trees before
any mkdir/log rotation, no changes to ordinary launcher. Main
input snapshot now fails closed instead of skipping links or
unreadable directories. Fixtures exercise the actual launcher with
symlink, hardlink, dangling link and FIFO; a plain isolated root
reaches the normal missing-runtime check. No ROM or game saves used.
Physical acceptance and hardware drift/flicker remain pending.
Next R.A review: integrated audio/scheduling/presentation accounting,
graphics and archive identity/rollback; no ARM64 build yet.

## R.A.3 — Integrated audio, frame scheduling and evidence

R.A.2 gates 47555630692 and 47555630768 passed on cda0e03
(native/donor and loader/repack). The loader repack uses the earlier
ELF; physical acceptance waits for the new integrated candidate.

Review found logic_input could perform HUD drawing/upload when a
system resume was already pending, before pause_for_suspend restored
the GL context. Neutralize game/touch input and skip that panel and
settings path when quit/lid/suspend/resume is pending. The existing
native owner restores before the next donor update; no change to
normal mapping or menu behavior. SDL host regression injects pending
resume and checks no input, upload, panel update or swap before
restore and a normal update afterward.

Share the exact existing audio wait decision between native loop and
integrated fake-clock regression. No new audio policy, mixer thread,
queue size, synchronization or clocks. Model real frame_clock,
audio_pump_after_video, wait action and wake helpers together with
3 ms synthetic pumps, 1 ms nominal draw, 0.4 ms swap. Check all
20/30/60 modes, a 240 ms uninterruptible swap, sustained expensive
draw/swap, recovery, menu pause and mid-record resume. Assert
mandatory canonical, draw/swap/hidden/expired/owner partition,
bounded skipped opportunities, no reentrant pumps and no accelerated
logic. Fake owner timing is not physical audio or suspend evidence.
Host UBSan uses the same clock fixture.

Extend ordinary session reader with exact modern runtime drop and
unswapped draw partitions, pump reasons and active queue bounds,
prime counters, plus explicit nullable runtime metrics for old logs.
Mixed settings windows must not be interpreted as a fixed rate:
fallback check is rate-specific only for stable windows. Keep the
matched-route gate unchanged and the pinned original issue #5
readable. New strict negative fixtures. CI pending.
R.A.4 graphics/resource ownership and R.A.5 persistence/archive/
rollback still open; no ARM64 build or physical acceptance here.

## R.A.4 and R.A.5 — Combined final host audit batch

R.A.3 host run 47556065965 passed at 6b8e3df, including integrated
audio/clock UBSan and pinned donor regressions. ARM64 skipped.

R.A.4: reviewed record/texture pins, lazy canonical/preview ownership,
upper target selection, DEC attachment ordering, raw blend weight,
reference switches, and the existing 1200-record/3600-pose texture
lifetime regression. Do not change shader equations or depth formats.
Harden the rare resolution allocation transaction: create a local
target, check each name/storage stage before the next bind, check
completeness, restore both framebuffer bindings and texture state,
free all failed temporary names, publish only after full success.
Bound residual error drain and reject failed rollback rather than
claim recoverable state. Reject nested record_begin without replacing
its active record. Extend host GLES fault injection across color and
depth name/storage, FBO name and completeness, prior composition and
successful retry. No changes to per-pose rendering or new GL calls
in the normal hot path. Existing exact pixel/D24 and donor gates
remain required; actual Panfrost resource behavior remains R.7.

R.A.5: reviewed atomic settings publication, SRAM backup/fault
handling, private save-state/autosave exposure, verified reconstruction
and cache identity, archive closure, sealed recipe/ELF audit and
rollback. Settings now attempt parent fsync after successful rename,
like save publication. If parent sync is unsupported/fails, explicitly
warn durability unconfirmed but apply the already visible settings;
never claim pre-publication failure and leave live state out of sync.
New injection fixture covers create, partial write, file fsync and
rename failure, old bytes/consumer retained, no temp leaks, fresh
process; post-publication directory sync warning commits exactly once.
No change to SRAM format, save-state exposure or user data.

Archive audit bounds ELF/recipe declared sizes and requires exact
reviewed source lengths before extraction. Candidate manifest schema
2 independently binds actual ELF, recipe, reviewed launcher/prep/
notices, reference recipe, package/link receipts and runtime policy
inventory (audio-first, budget, prime, framebuffer hints, raw
registers, default deadzone). Recheck actual archive audit, source,
acceptance flags exactly false, sealed/unsealed identity, asset/overlay
counts and executable permissions. Host negative fixture uses
synthetic payload only; production retains complete sealed ELF
validation. Old repack receipts remain separate and unchanged.
All previous reference switches and conservative ARM64 build profile
remain enforced. Added workflow trigger coverage for packaging tools.
Document final isolated physical plan and rollback in
docs/P2R-DEVICE-ACCEPTANCE.md. Host gates pending for this combined
batch; R.A is not closed until they pass. No ARM64 build in this
commit. R.6 may start after full host approval; R.7 still device-only.

Final source review: define the GLES incomplete-attachment enum in the
local dispatch contract used by the fault-injection fixture, and keep
the rollback label strictly C11-compatible. The receipt/parser stage
of 47556560239 passed; full host approval is required at the latest
revision, not inherited from that superseded build.
