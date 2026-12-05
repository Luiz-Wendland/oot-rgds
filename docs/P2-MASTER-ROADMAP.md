# P2 master execution roadmap — native Ocarina of Time on RG DS Plus

Status: development, not device-certified.
Baseline: P1.10 test candidate at b5258455c2c81b3a6cf86060f389f44d9ee73a22.
Development branch: perf/p2-gpu; implementation history through
1d5b8cdc08c0f3e6e208fb095ab74decaaa03567; consolidated public host
CI 47539206794 succeeded. The P1.10 branch remains unchanged.
This plan supersedes the earlier informal ordering, not the recorded
technical history in [P2-GPU-ROADMAP.md](P2-GPU-ROADMAP.md).

## 0. Definition of success and constraints

- Target Cortex-A55, Mali-G52, Linux, GLES 3 / EGL / Panfrost, both displays.
  No Vulkan, kernel patches, platform-specific GPU counters invented in
  userspace, or changes to the OS power policy.
- Preserve 20 Hz game logic, original timing and genuine interpolated
  geometry at the selected 20/30/60 Hz presentation cadence.
- 320x240/60 is a non-regression floor. Improve its headroom. Seek
  sustained 480x360/60 and 640x480/60, including Zora's Domain.
  1024x768 is a stretch target, not a promise or release blocker.
- Fidelity takes precedence over a higher FPS number. No automatic
  resolution reduction, lower-quality filter, loss of fog/coverage,
  precision shortcuts, global depth bias, skipped simulation, fake
  duplicated poses, disabled lower screen, or altered gameplay.
- No changes to user saves, ROM format, supported controller behavior,
  touch/menu/persistence, audio semantics, pause/equipment captures.
- Public standard GitHub Actions only, no private inputs, no ROM/assets
  in repository or artifacts, no private Actions minutes, no QEMU
  requirement. Host CI for development, one consolidated ARM64 SDK
  build stage after source gates. Reuse the pinned SDK within that job;
  use a public cache only if contents are redistributable, checksummed
  and keyed by exact SDK/toolchain/platform version.
- No more device test requests during P2 implementation. Keep physical
  acceptance explicitly pending, then run one final organized campaign.
- Neither host llvmpipe timings nor theoretical arithmetic savings are
  evidence of a Mali speedup. No claim of achieved 60 before device data.

### Measured problem

Issues #3 and #4 contain the validated baseline and corrected profiling
pilot. Zora's Domain 640x480/60: 13.294 logic Hz, 39.816 host swaps/s,
94.65% client fragment-engine activity (pilot 94.64%), 3.39% vertex/tiler
activity. Kakariko 53.48 and Hyrule 52.79 host swaps/s at 640x480.
Zoras 320x240/60: 59.46 swaps/s and 49.5% fragment activity. The
median GPU clock was 800 MHz, not a GPU-utilization metric.
GBI record cost stays about 7.2 ms/update in Zoras, while swap blocking
grows with resolution. CPU/fragment percentages use different bases.
The fragment engine is the primary observed bottleneck in higher
resolutions, but ALU vs sampling vs overdraw vs bandwidth is unresolved.
Per-pass timer-query attribution was unreliable even with samples.
Approximate fragment activity/update: 0.9465 / 13.294 s = 71.2 ms.
20 logic Hz gives a 50 ms update period. A 30% reduction of that
activity time is necessary to reach 50 ms under comparable conditions;
target <=45 ms (about 37% reduction) for planning headroom, not a
sufficient condition or achieved performance. Three real poses at
60 Hz require approximately 16.67 ms per presentation on average.
Do not sum overlapping CPU/GPU engine times or assume activity alone
equals end-to-end critical path. At 640x480, eliminating one 320x240
raster pass per update removes 1/13 of the nominal game-target pixel
area if it is never materialized (7.7%, not measured speedup).
1024x768 has 10.24x the base target area before overdraw.
At high resolution some modes miss poses and simulation deadlines,
so raw FPS ratios do not describe identical workloads.

### Status vocabulary

DONE-HOST: implemented and covered by a successful public host CI
on the exact candidate or its later integrated descendant.
PARTIAL: some work exists; named gate remains incomplete.
TODO: not implemented, or investigation has not produced a conclusion.
DEFERRED-DEVICE: source work may continue but physical evidence is
required at P2.11. NO-GO: rejected by correctness/risk/cost gate.
DONE-DEVICE only after controlled physical results. Do not mark an
investigation or a deferred device experiment as passed.

## P2.1 — Baseline, instrumentation, performance budget

Owner: performance audit. Status PARTIAL / DEFERRED-DEVICE.
- P2.1.1 DONE-HOST (physical evidence already collected): archive both
  benchmark issues, checksums, build identity, options, scene checkpoints,
  driver/governor and raw logs. Keep original measured values.
- P2.1.2 DONE-HOST (physical evidence already collected): classify GPU
  fragment saturation, separate vertex/tiler, CPU record and swap waits;
  do not interpret swap time as pure SDL overhead.
- P2.1.3 PARTIAL: document unreliable per-pass timing. Keep timer query
  experiments optional and asynchronous, validate disjoint results.
  Never insert glFinish or blocking queries in the gameplay hot path.
- P2.1.4 DONE-HOST (public CI 47542011310): schema-1 exact integer window
  counters, target and material partitions, actual API submissions,
  texture payload bytes, pass clears including eager/preview/lazy,
  existing canonical/compose/cache counters and 1 Hz overlay samples
  without extra reads. Optional bounded first-seen material trace.
- P2.1.5 DONE-HOST (public CI 47542450029): stdlib-only ZIP analyzer and
  matched-pass comparator (tools/p2_report.py). Exact raw window and
  summary cross-checks, route hashes, warmup exclusion, weighted timings
  and per-client activity, explicit coverage/missing/ambiguous data.
  Synthetic negative fixtures and pinned original 18+12 pass archives.
- P2.1.6 DEFERRED-DEVICE: optional isolated A/B diagnostics only in the
  final campaign if aggregate results leave an important question.
Gate: baseline reproducible, parser tested on existing logs and
malformed inputs, every metric has units and scope. No new test request.

## P2.2 — Equivalence and validation infrastructure

Owner: regression audit. Status PARTIAL.
- P2.2.1 DONE-HOST: retain P1.10 stable branch and isolated perf/p2-gpu.
  Public p2-gpu-regression runs host make test, reference toggles-off
  GLES fixture, pinned patched real donor GBI and P1.10 mote/clip probes.
- P2.2.2 DONE-HOST: independent exact byte/CC9, alpha/coverage, filter,
  color/depth and replay fixtures already cover implemented changes.
- P2.2.3 DONE-HOST (public CI 47547379492): P2-FEATURES.json lists 32 compile
  switches and reference paths, dependencies/conditions and pool opt-in;
  automated coverage/ISA check, default/all-off host and isolated donor
  alpha, TMEM and derived lookup A/B. No 2^N build matrix.
- P2.2.4 PARTIAL: host all-off RGBA/D24 and full stacked comparisons,
  isolated actual donor A/B. Exact original P1.10 physical image/binary
  identity is not established by these comparisons. Keep existing
  documented tolerances only; no broad epsilon.
- P2.2.5 DONE-HOST: existing canonical lifetime, abort, preview,
  scene/menu, texture generation rollover, dither epoch and allocation
  failure regression fixtures; repeat integrated gate.
- P2.2.6 DONE-HOST within targeted scope (public CI 47547379492):
  bounded cache collision/capacity and allocation gates, UBSan clock,
  audio and overlay passed. Complete gameplay memory/long-run device
  coverage remains outside this host gate.
Gate: public CI green on candidate, independent oracle and reference,
no regression hidden by counters or tolerance relaxation.

## P2.3 — Fragment shader and combiner cost (highest GPU priority)

Owner: GLES fragment generator in port/gfx_rgds_gles.c. Status PARTIAL.
- P2.3.1 DONE-HOST: exact CC9 operand/range specialization; constant
  products; byte prim/env/lod uniforms. Preserve signed 9-bit semantics.
- P2.3.2 DONE-HOST: byte texture/color/alpha paths, RDP5 fog and alpha
  weights, RGB555 and packed ordered dither, no changed equations.
- P2.3.3 DONE-HOST: reject alpha before RGB-only fog and, where legal,
  first-cycle threshold before remaining combiner.
- P2.3.4 DONE-HOST (public CI 47542938348; 34 linked, 33 drawn): host-only actual donor shader
  census with linked uniforms/samplers, submitted counts, full-target
  triangle bounds and effective filter pair diversity. Not scene
  prevalence or fragment invocations; device census remains deferred.
- P2.3.5 DONE-HOST (public CI 47543187080; isolated A/B passed): conservative exact mux dependency
  analysis permits later-only texture units to sample after the existing
  legal early first-cycle threshold. No additional program variants,
  explicit LOD and byte CC9 required, COPY/alpha pattern fall back.
  Both signed ranges and alpha/color/depth preserved. Real GBI and
  independent six-mux RGBA/D24 tests. Isolated shader-only A/B reuses
  donor objects, checks exact full-frame RGBA/D24 and all PPMs.
- P2.3.6 NO-GO for new default variants in P2: host inventory has 35
  observed program/filter pairs for 33 drawn programs; fixture diversity
  is not physical material prevalence or evidence of Mali codegen gain.
  Retain exact existing point/3-point/mid/strip paths and no new variants.
  Revisit only if final device census supplies a concrete opportunity.
- P2.3.7 DONE-HOST (public CI 47543187080; isolated A/B passed): retain exact generated GLSL and
  linked active material uniforms/samplers; verify source placement
  after threshold and bounded cache. Actual Mali ISA/register pressure
  unavailable here; no performance estimate from source size.
- P2.3.8 NO-GO unless exact proof: blanket mediump, float->integer
  rewrite, hardware linear filtering in place of N64 triangular filter,
  substituting cheap fog or dithering. Do not add these to P2 defaults.
Gate: exact pixel/alpha oracle for each changed path, valid old shader
fallback, bounded variant count, independent reference comparison.
Stop optimizing expressions that the compiler already removes unless
there is a clear code/measurement reason.

## P2.4 — Overdraw, alpha, depth and transparent water

Owner: ordered material replay and depth. Status PARTIAL.
- P2.4.1 DONE-HOST: early DEC rejection with explicit base-level texture
  LOD and preserved depth derivatives.
- P2.4.2 DONE-HOST: KEEP_COLOR depth-only shader/mask; exact depth
  writes retained, alpha-gated masks retained, blend-off unaffected.
- P2.4.3 DONE-HOST: eliminate provably no-effect KEEP draws with no
  depth writes; preserve first real draw, preview and logo diagnostics.
- P2.4.4 DONE-HOST (public CI 47543713591): existing actual geometry/material
  partitions plus dual-sampler blend, coverage, depth-write and natural
  early-depth candidates. Host census ranks conservative scissor/target
  area per submitted triangle. No actual fragment count. Public Zoras
  actor source confirms independent scrolling; ROM-generated lists and
  physical water material prevalence unavailable, deferred.
- P2.4.5 DONE-HOST (public CI 47543713591): classify no-discard depth-tested
  shaders for natural early depth; all have no explicit depth output.
  NO-GO on forced early tests or depth prepass: discard/DEC/depth-write
  equivalence not guaranteed and no actual hardware evidence.
- P2.4.6 DONE-HOST (public CI 47543713591): replay-only empty/off-target scissor
  proof across all upper scale mappings; preserve first draw, preview,
  logo, validations and pins. No viewport/clip-W guesses, expensive CPU
  clipping or sorting. Separate switch, exact full-frame tests.
- P2.4.7 DONE-HOST (public CI 47543713591): conservative direct-D CC9 static
  threshold rejection including first-cycle/coverage cases, no ordered
  alpha pattern, preserve live depth and blend. Ordinary translucent
  repeats remain ordered; no alpha-zero/coverage/depth-write shortcut.
  Separate switch, exact RGBA/D24 tests and counters.
Gate: water, dust motes, fog, shadows/DEC, Lens, alpha thresholds,
depth-writing and depth-disabled masks, exact ordered blend fixtures.
If no provable useful next change, close source investigation rather
than manufacture more changes.

## P2.5 — Render targets, tile bandwidth and canonical lifetime

Owner: GLES FBO lifecycle. Status PARTIAL.
- P2.5.1 DONE-HOST: discard transient upper depth after full pass and
  DEC consumers; retain canonical and preview depth.
- P2.5.2 DONE-HOST: canonical 320x240 reconstruction on real consumer,
  immutable geometry/texture generations, original dither, restore GL
  state, eager path for special captures and previews.
- P2.5.3 DONE-HOST: hidden 30 Hz canonical without upper redraw or
  composition; not a 60 Hz performance benefit.
- P2.5.4 DONE-HOST (public CI 47540314844): persistent lazy color-only DEC
  aliases for canonical, preview and all three upper targets. Attach
  and check once per target, delete before borrowed images; count
  actual attachment/check/create/exit operations. Reference switch.
- P2.5.5 DONE-HOST (public CI 47540314844): remove redundant canonical binds
  after normal and eager upper replay, preserve explicit logo/preview
  return and all capture/restore boundaries. No feedback, color discard
  or global state cache. Count eliminated calls. Reference switch.
  Both phases share five-target color/depth/preview and lifetime tests.
- P2.5.6: source audit completed; NO-GO on skipping game-target clears,
  discarding color or changing formats. All game passes may be partial,
  with later blends, DEC and readbacks. Existing full clear and terminal
  upper-only depth invalidation remain; full-overwrite compose already
  optimized. Allocation is once per preset/preview; no steady-state churn.
- P2.5.7: source audit completed; NO-GO on depth-only canonical replay
  and partial readback under the existing full-buffer ABI. Preserve
  the deferred canonical for both color and depth; no readbacks in
  baseline measured windows. Device verification remains deferred.
Gate: exact canonical RGBA/D24, preview, pause, DEC, resize/resume,
lazy consumer counts, no unexpected extra passes, no allocation leaks.

## P2.6 — Texture/TMEM/cache and sampling bandwidth

Owner: donor texture path + GLES texture lifetime. Status PARTIAL.
- P2.6.1 DONE-HOST: exact byte-domain filtering and proven clamp
  removal, 1x1 one fetch, 1xN/Nx1 two-tap specialization.
- P2.6.2 DONE-HOST: linked-out sampler skips dead generation pinning;
  live generations remain immutable and validated.
- P2.6.3 DONE-HOST (public CI 47545618316): submitted RGBA8 upload
  bytes/counts for <=32x32, NPOT, same-size renames and pool activity;
  actual donor cache hits/misses, physical-shadow subset, source bytes,
  format/size/unit/wrap-axis partitions and avoided shadow copies by
  window. Material filter pair census already exists; actual scene
  prevalence and GPU sampling/bus costs remain device-deferred.
- P2.6.4 DONE-HOST (public CI 47545618316): split proven TMEM view
  identity from materialization; skip only the copy/reassembly on an
  exact composite cache hit. All validation, revisions, palette,
  masks, cache key and source invalidation unchanged. Independent
  reference switch and actual GBI I8/RGBA32 repeated-view regression.
- P2.6.5 PARTIAL: opt-in retired texture storage experiment, exact-size
  reuse after record retirement only, max 16 names/256 KiB payload.
  Default off; public host gate 47544761741 passed, actual Mali stall/memory tradeoff
  deferred. No live sealed-generation reuse; abort/close drain pool.
- P2.6.6 DONE-HOST (public CI 47546502413): census nested dual-live input
  batches/triangles, shared immutable generation, equal effective
  sampler and raw UV bits. Independent wraps and distinct UVs are
  common valid cases; never alias on texture name alone. No new GLSL
  variants or per-fragment tap branches without measured prevalence.
  Existing 1x1/strip paths and exact 5-bit weights retained.
Gate: existing P1 TMEM tests, color/indexed/palette and wrap tests,
two-unit sampling, texture version stress, bounded memory, no ROM data
in the test artifacts. Reject changes with no meaningful opportunity.

## P2.7 — Dual-screen composition and presentation work

Owner: port/gfx_rgds_gles.c, dobra_frame.c, perf_overlay.c,
banana_platform.c. Status PARTIAL (active development block).
- P2.7.1 DONE-HOST (public CI 47539947918): use the GLES3 default-color
  invalidation hint instead of clear when both rectangles completely
  overwrite the drawable and all RGBA write-mask bits are enabled.
  Otherwise preserve the previous opaque black clear. Exact-size
  pbuffer fixtures cover full layouts, odd dimensions, letterbox,
  pillarbox, partial masks, filters and menu dim; no performance claim
  until P2.11. Reference toggle RGDS_P2_COMPOSE_DISCARD=0.
- P2.7.2 DONE-HOST (public CI 47540952028): one plain compositor program sharing
  the original vertex shader and exact nearest RGBA sampling. Filtered
  or dim upper retains original effects shader; overlay/lower are plain.
- P2.7.3 DONE-HOST (public CI 47540952028): keep existing panel dirtiness and
  compare successful RGBA publications by row. Upload only changed
  contiguous row span, skip identical pixels, force full on resume.
  No changed cadence, no texture readback. Track actual bytes/calls.
- P2.7.4 DONE-HOST (public CI 47540952028): no redundant full viewport or effect
  reset for plain layers; reuse overlay flip=1 in the same compose scope.
  No cross-owner GL cache. Exact overlay RGBA regression, actual call
  counters, 36 full composed image comparisons against reference.
- P2.7.5 source audit: NO-GO on default-FBO blit in this round.
  Plain nearest triangle already costs one draw per layer; CPU lower
  texture has opposite orientation and would need another read FBO.
  Filters/dim/overlay, partial masks, odd-size tie handling and
  default drawable formats remain part of the exact contract. No
  proven Panfrost tile/bandwidth win to justify a split path.
Gate: full stacked RGBA comparison, both screens, odd sizes, filters
off/CRT/scanline, menu dim, overlay on/off, resize/resume, real swaps.

## P2.8 — GLES CPU overhead, shader cache, GBI and interpolation

Owner: renderer + donor GBI. Status PARTIAL.
- P2.8.1 DONE-HOST: effective adjacent batching using linked live
  uniform state; no reorder. Skip dead uniform calls, no dead texture
  pinning. Preserve all live factors.
- P2.8.2 DONE-HOST (public CI 47541394216): fixed 2048-bucket exact index,
  maximum 1024 stable programs, full key+flags comparison, bounded
  collision probes and no eviction; reference linear lookup. Test 64
  forced collisions, full capacity, reset and actual linked pointers.
- P2.8.3 DONE-HOST (public CI 47541394216): reuse uniforms by linked program
  and track each actual texture/sampler binding independently within
  one immutable target pass. Reset at every pose, preview/upper
  transition and lazy canonical materialization. No global GL cache.
  Exact A/B/A RGBA, live alpha changes, counters and existing fixtures.
- P2.8.4 DONE-HOST (public CI 47546502413): exact positive-only per-program
  derived DEC/KEEP variant cache; no repeated indexed lookup on a hit.
  Preserve optional capacity threshold, no negative cache, no new
  program variants, state or uniform cache. Three pointer slots per
  program (24 KiB at LP64 capacity). One traversal and upload retained.
- P2.8.5 source audit: replay already drops the unused 13th donor float,
  copies 12+8 exact floats into one 80-byte vertex and submits one
  BufferData per sealed record; VAO layout created once. No additional
  copies per pose. NO-GO on packing/quantizing attributes, orphan plus
  subdata, persistent mapping or extra frame queue without device data.
- P2.8.6 DONE-HOST (public CI 47546502413): count host elapsed time from
  new fragment source generation through compile/link/uniform setup,
  only on creation, with invalid-clock count. Keep original Mesa disk
  cache behavior, no program binary cache or speculative prewarm.
Gate: host deterministic workloads, cache collision and capacity tests,
three distinct poses, exact visual comparison, no increased memory
beyond documented bounds; CPU gains not represented as GPU gains.

## P2.9 — Frame pacing, latency, audio and thermal robustness

Owner: port/frame_clock.c, banana_game_loop.c, banana_platform.c.
Status PARTIAL (hidden 30 Hz path exists).
- P2.9.1 DONE-HOST (public CI 47546778559): host geometry submission,
  finish (including drawable query), compose spans nested within
  outer draw callback; separate composed/hidden counts, invalid
  clock samples. No GPU timer attribution or addition to outer draw.
- P2.9.2 DONE-HOST (public CI 47546778559): audit canonical retention,
  suppressed/late/rejected pose counters and 30 Hz hidden cadence.
  Retain no-catch-up policy; correct explicit resume anchor so it
  cannot rewind a newer base or count suspended time as missed logic.
- P2.9.3 DONE-HOST (public CI 47546778559): reset learned swap lead and
  interval windows on actual resume/FPS mode change; preserve
  normal 20/30/60 cadence and bounded lead. Fake-clock regressions
  include stale externally posted resume and mode switches.
- P2.9.4 DONE-HOST (public CI 47546778559): bounded audio pump scheduling
  when a pump overruns its interval or the caller deadline; skip only
  expired call opportunities, not queued PCM. Maintain normal 60 Hz
  phase and modest catch-up within budget; exit the wait after the
  first post-deadline pump. Preserve queue/mixer/input APIs, add
  exact skipped-opportunity counters and synthetic overload cases.
  Actual physical audio continuity and latency remain deferred.
- P2.9.5 DONE-HOST (public CI 47547379492): explicit presentation epoch invalidates
  mixed FPS/resume windows and CPU/GPU deltas, no extra sensor poll.
  Actual 1 Hz fixture, disabled mode, gap and recovery tests. Existing
  sampler overhead is reported separately from logging I/O. Stop on
  abnormal thermal/power behavior; no kernel change.
Gate: fake-clock exact logic/cadence, no fake draws, stable menu and
suspend/audio regression. Physical cadence/thermals deferred.

## P2.10 — ARM64, integration and ROM-free public package

Owner: integration/release audit. Status DONE-HOST / DEFERRED-DEVICE.
Exact tested code: 7db4f8cb006d0eb7915e0d18dbb7ed8a2f6389b1.
Public run 47547379492: host + ARM64 + archive jobs passed.
- P2.10.1 DONE-HOST: consolidated source on perf/p2-gpu,
  manifest, default-off retired pool and combined host/donor gates.
- P2.10.2 source audit: retain known -march=armv8-a -O2, no LTO,
  fast-math, private autosave, or newer ISA. No measured evidence
  to justify compiler tuning for this GPU-bound workload. SDK is a
  pinned link reference, not a claim of physical compatibility with
  every BananaOS version.
- P2.10.3 DONE-HOST (run 47547379492): explicit [p2-candidate] commit or manual
  build_arm64 request only; needs successful same-commit public host
  gate, then one pinned SDK preparation, exact patch stack, full ELF
  link, recipe and archive gate. No private ROM or repository.
- P2.10.4 DONE-HOST for exact candidate source/ELF/ZIP SHA; see
  P2-FINAL-ACCEPTANCE.md. Historical baseline identity remains limited.
  Historical #3 physical ELF hash ef4e6e53... differs from archived
  b525845 CI ELF 230e9323... (artifact 15935741838, unexpired at audit).
  Do NOT claim that archive is the identical original physical binary.
  Preserve original device copy if its hash matches, otherwise compare
  historical logs transparently and use matched runs if needed. No
  rebuild of baseline or reference package merely to manufacture parity.
- P2.10.5 DONE-HOST for source-only link, packaged prep closure, archive
  audit and synthetic first-run UI/cache-flow gate. DEFERRED-DEVICE for
  genuine retail-ROM reconstruction, repeat launch, controls and saves.
  Archive contains no ROM, extracted assets, cache or saves. Public
  test artifact, not stable release.
Gate: green full-link and archive audit, installable ZIP, test protocol,
manifest and rollback path; runtime reconstruction/device checks pending.

## P2.11 — Single final physical acceptance campaign

Owner: hardware validation. Status READY-FOR-DEVICE (P2.10 host gate
passed). See P2-FINAL-ACCEPTANCE.md for exact artifact and protocol.
The old deterministic [p21] route collector is not present in the public
candidate sources; a manual session is a screening run, not an exact
matched replay. Recover the original harness before claiming a strict
route-matched A/B; never fabricate its markers.
No mid-development requests. Use identical BananaOS version, governor,
options, scene route/checkpoints, audio/overlay, resolution and FPS
cap, same build identification and warm-up. Match logical routes, not
only wall time, because slower builds simulate fewer ticks.
1. Quick first-run validation: ROM reconstruction/loading and cache,
   controls, two displays, audio, menu, save and resume. Check fidelity.
2. Run candidate against existing #3 baseline on Kakariko, Zoras and
   Hyrule: 320x240, 480x360, 640x480, 1024x768 at 60; additionally
   640x480/30 and 1024x768/20 for comparable presets. Start with a
   short safety check; use matched measured windows, cool-down breaks,
   stop abnormal shutdown/temperature/power behavior.
3. Repeat critical 320/640 60 Hz windows as needed (prefer three
   matched repetitions for a strong claim); don't repeat the entire
   suite blindly. If conditions changed, collect matched P1.10 runs.
4. Fidelity checklist: Kokiri mote flicker, forest shadows, Kakariko
   fog, water/transparency, DEC occlusion, Lens, pause, equipment
   preview, both screens and touch. Keep visuals exact where promised.
5. Collect logs, per-engine DRM activity, CPU process/thread usage,
   GPU/CPU clocks and temperature, logic/pose/swaps, p95/p99, audio,
   render/material/pass/canonical counters, memory/texture traffic.
   Deduplicate DRM client accounting; global GPU busy only if valid.
6. Acceptance for a nominal 60 target: 20 Hz logic sustained (planning
   tolerance 19.8–20.2 Hz), real distinct 60-Hz draws/presentation,
   host swaps near 60 (screening >=59/s on matched stable windows),
   no sustained missed cadence or accumulated pose loss, p95/p99
   no regression versus matched P1.10 320x240 reference and report
   absolute intervals. These host thresholds are screening, not
   proof of panel scanout or a guarantee of zero frame drops.
   For 640x480 Zoras seek <=45 ms fragment activity/update if
   comparable, but FPS, logic, correctness and cadence decide.
7. If a specific target fails, report actual results, bottleneck and
   limits. Use grouped diagnostic A/B only for a concrete unresolved
   cause. Never claim that 640/60 passed because the code compiled,
   or that 1024/60 is achieved when the simulation slows down.

## P2.12 — Acceptance, freeze and transition

Owner: maintainer/release audit. Status PRE-AUDITED / DEFERRED-DEVICE.
Host classifications and candidate identity are recorded. Final before/
after, acceptance, freeze and integration require P2.11 physical data.
- Classify each subtask as DONE-HOST, DONE-DEVICE, NO-GO or explicitly
  deferred, with evidence/links. No dangling mandatory source gate.
- Publish before/after for all measured scenes/presets, logic, cadence,
  per-engine activity per update, memory, audio, thermals and fidelity.
  Distinguish measured effect from hypothesis; don't add individual
  estimated speedups. Show which target passed and which did not.
- Keep only changes with sound correctness and meaningful value;
  disable/revert any candidate regression, run consolidated CI again.
- Integrate accepted commit into intended release branch only after
  hardware and package gate; preserve stable P1.10 rollback.
- If 640/60 target remains unmet after reasonable evidence-led work,
  classify P2 engineering scope completed but performance target
  NOT MET. Propose a separate measured follow-up, not endless blind
  micro-optimizations. Do not label release stable until all mandatory
  functional/fidelity criteria and desired device gate are satisfied.

## Execution discipline and next work

Next: P2.11 physical acceptance of the archived candidate, not more
blind shader changes. P2.10 host gate passed; P2.12 depends on actual
performance and fidelity evidence. Keep P1.10 rollback intact. Do not spend
unlimited turns creating ever narrower speculative shader variants.
Prefer one coherent commit per independently testable change and
one CI run per meaningful batch; no repeated full SDK downloads.
For every future change record hypothesis, scope, invariant, A/B
switch or rollback, expected metric, tests, actual CI SHA/result,
risk, and physical validation status. Stop a line of investigation
when no provable benefit remains. A new optimization is not a
requirement merely because it appears in this roadmap: reasoned NO-GO
with evidence satisfies investigation tasks.
