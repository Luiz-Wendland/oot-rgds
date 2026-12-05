# P2 — GPU-first development

**Master execution plan:** [P2 master roadmap](P2-MASTER-ROADMAP.md) defines numbered phases, gates and status. This file retains implementation notes and previous evidence; do not use its early ordering as the active schedule.

Physical baseline: P1.10, BananaOS 0.6.0.1, issue #3 (18 passes) and
issue #4 (12 passes), verified ZIPs and matching route checkpoints.
Zoras at 640x480/60: 13.294 logic Hz, 39.816 host swaps/s, 94.65%
fragment engine activity, 3.39% vertex/tiler. Corrected pilot: 94.64%
fragment activity. About 71.2 ms of fragment engine time/update, versus
50 ms budget, implies about 30% reduction needed, not sufficient.
Per-pass timer-query attribution is not valid. Do not infer ALU versus
bandwidth or individual pass cost from those timings.
User requests no physical tests until P2 consolidation. P2.1.3 partial;
P2.1.4 physical isolation deferred, not marked passed.

## First exact shader optimization
Specialize CC9 by conservatively bounding both cycle channels; only
wrap COMBINED when its possible range exceeds the signed/ABD domain.
Use exact identities for A=B, C=0, C=ONE=-256. Ordinary byte operands
need no wrap. Upload prim/env/lod/plod as exact byte-domain uniforms
for specialized CC9 only. No intermediate clamping, reduced precision,
quality change, new shader-key flags, or extra draw. Preserve first
alpha, final ABD, fog, dither, depth, texture filtering and all poses.
Compile-time RGDS_P2_CC9_SPECIALIZE=0 keeps the reference GLSL/encoding.
Run the same independent integer oracle on both variants: 64 keys,
32 RGBA inputs, immediate and three replay poses; run all previous
host regressions, patched real donor and P1.10 probes in public CI.
No physical performance claim; compiler may already eliminate some work.

## Next
- Exact texture/filter arithmetic and shader state specialization.
- Material/overdraw inventory and early depth only when equivalent.
- Tile stores and target lifetime, preserve actual canonical 320x240
  color and depth, all consumers and preview semantics.
- GLES state/batching, pacing, CPU and memory only with evidence.
- One consolidated audited ROM-free ARM64 build and physical A/B
  across all six presets, three maps; fidelity checks and both screens.
  Use fragment engine ms/update, logic Hz, cadence, no physical scanout
  claim. Stop abnormal device/thermal/power behavior.
No private Actions, ROM, Vulkan, kernel changes or QEMU. Host CI only
during development; keep P1.10 branch unchanged until integration.

## P2 transient upper depth lifetime

Invalidate only GL_DEPTH_ATTACHMENT of the currently bound upper FBO
at the end of each complete high-resolution geometry pass, after closing
any DEC alias and before leaving the FBO. No upper depth reader survives
a pass; the next pass clears depth. Canonical and preview targets and all
color attachments are unchanged. Test exact 0/3 invalidations at base/higher
resolution with existing fixed canonical color/depth, scissor, lower panel
and dither regression. Source toggle RGDS_P2_DISCARD_UPPER_DEPTH=0 for A/B.
Potentially avoids tile store bandwidth; the exact driver benefit is unmeasured.

## P2 exact texture byte-domain sampling

Share the 5-bit triangular / optional exact center 4-tap filter and
return its clamped rounded byte values directly to specialized CC9.
The normalized legacy/CC8 path still receives the same byte*1/255
result, with unchanged point sampling, coordinates, wraps and texels.
For point CC9 retain its exact normalized RGBA8 -> byte rounding;
COPY alpha threshold 0.5 is exactly byte <128. No dropped texture
fetches, reduced filtering quality, sampler state or texture-format
changes. Add independent 66 RGBA cases for both units, point and
3/4-tap, repeat/mirror/clamp, negative coordinates, all replay poses.
The reference host build disables all three P2 optimizations.

## P2 exact byte RGB through RDP5 fog and RGB555

Keep specialized CC9 RGB in integer-byte values when the next stage is
RGB555 and/or exact RDP5 fog. Pass fog RGB registers as bytes only on
this path; fog alpha and combiner alpha remain normalized. RDP5 retains
5-bit weights and integer truncation; RGB555 uses the same threshold,
quantization and expanded RGB output. Continuous fog, CC8, legacy and
all alpha/blender equations retain their original normalized path.
New exact RGBA fixture combines RDP5 fog, all 16 ordered thresholds,
disabled RGB dither and each pose. Source toggle RGDS_P2_BYTE_COLOR=0.
No claims about physical performance until consolidated validation.

## P2 on-demand canonical 320x240 reconstruction

Normal high-resolution pose 3 renders only the selected upper target.
The canonical 320x240 target remains a logical pending image backed by
its sealed replay record and pinned texture generations. A genuine
Port3ds_GetDepth request, canonical color capture or test pixel read
materializes the exact record once with the original dither epoch and
setting, in original batch order including DEC. Do not resample the
upper target or change the CPU depth coordinate/quantization contract.
Capture, preview and logo updates keep eager canonical rendering; the
game-loop bridge explicitly requests eager mode before composition for
pause/transition/desktop capture. Resolve before the immutable record
is retired; unconsumed images are dropped at the next record/draw, and
stale depth is rejected. Restore split READ/DRAW FBOs, viewport/scissor,
program, VAO, texture/sampler bindings, active unit, depth/blend/offset
and clear state after late replay. Uniforms are renderer-owned and reset
on the next draw. No additional top-frame, pose, compose or swap count.
Counters [p2-canonical] show deferred/materialized/unneeded and upper
depth discards per 100 logic ticks. At 320x240 the path is unchanged.
Reference source toggle RGDS_P2_LAZY_CANONICAL=0. Full-image color/D24
comparison, late texture update/dither change, capture isolation and
retirement fixture, previous tests in both source variants. Physical
benefit depends on consumer frequency; a depth-query-heavy scene can
move work into the next update rather than save it. Do not claim that
this alone closes the Zoras budget. No physical test until P2 final.

## P2 explicit base-level fetch and early DEC rejection

Every native tile sampler has NEAREST min/mag filtering and only a
base RGBA8 level. Use textureLod(...,0.0) for the same point/3/4-tap
samples. No implicit gradients are needed for those fetches. A DEC
shader can evaluate its existing depth derivative/test and discard
before fetching either material texture. The derivative stays before
control-flow divergence; no forced early fragment tests or changed
coverage/depth/blend rules. Reference toggle RGDS_P2_EXPLICIT_LOD=0
keeps implicit sampling and the previous discard location. Add full
RGBA comparison of surviving/rejected decal fragments with high-gradient
UVs, three wraps, point/3-point filtering and all poses. The GLSL compiler
may already schedule some work equivalently; driver cost is not known.

## P2 effective material state and ordered batching

Use linked uniform locations to ignore only dead prim/env/fog/lod/plod
registers when comparing adjacent batches. Preserve independent live
blend weight and alpha threshold, fixed depth/blend/scissor/viewport,
shader identity, target, dither, texture slot/generation/sampler and
triangle order. Skip replay Uniform calls with location -1. No sort,
no reordering transparency, no extra material variants. The old fixture
should reduce counted calls from 60 to 39 without changing its 6 draws,
9 triangles or pixels. New fixture: four adjacent batches with dead
register changes and one live prim change; two merges instead of zero,
6 instead of 12 draws over three poses, same 12 triangles and RGBA.
Reference toggle RGDS_P2_EFFECTIVE_STATE=0. Device savings unmeasured.

## P2 30 Hz hidden canonical work

A 30 Hz cadence hides one canonical pose every two 20 Hz updates.
The frame-clock optional callback now draws that actual 320x240 pose
for game depth without high-resolution replay or dual composition.
No fabricated draws, no swap for hidden frames and no changes to the
30/60/20 cadence. Capture/preview and explicit desktop diagnostic
stack captures keep the original complete path. Retain the previous
available presentation texture for menu repaint (320x240 shares the
canonical target, as before). Recording itself no longer changes the
presentation texture. Count hidden_canonical_only separately. Test
exact scheduler deadlines, 20 logic updates, 30 swaps, 10 hidden draws,
visible capture and full renderer depth/presentation separation.
Compile-time RGDS_P2_HIDDEN_CANONICAL=0 keeps the old bridge path.
This targets 30 Hz only and cannot be counted toward the 60 Hz gain.

## P2 transparent materials: exact byte alpha and rejection before fog

Specialized CC9 + RDP5 complementary source-alpha materials retain
integer alpha through the final/first-cycle comparison, coverage and
ordered pattern. The alpha reference is uploaded as its exact byte;
RDP5 consumes the already-rounded result directly (including 255 bypass).
No change to independent fog/shade blend weights or legacy texture edge
comparisons. All other materials keep their normalized path. Execute
RGB-only fog after the last alpha discard, without moving derivative
work or changing depth/coverage or the primitive order. Two independent
source toggles RGDS_P2_BYTE_ALPHA and RGDS_P2_FOG_AFTER_ALPHA enable the
reference shader build to verify the original behavior. New independent
oracle exercises 256 input values x 8 modes, RGB and depth, all poses,
including distinct cycle0 and final alpha, 4x4 pattern, dither, coverage,
forced opaque alpha and RDP5 fog. Existing RDP5 blender approximation
(+/- one output byte from RDP truncation) is not altered. Potentially
reduces per-fragment work in transparent water/materials; no device
performance claim. The actual donor material mix still needs final logs.

## P2 invariant fog weights and packed dither tables

Upload primitive fog's existing 5-bit weight (fog alpha >> 3) per
batch, instead of decoding the normalized register in every fragment.
Reuse already rounded shade bytes in CC9/CC8 and ordered shade pattern.
The final independent blend uniform is still derived from the original
register, not the fog weight; continuous fog is unchanged. Consolidate
the two fog-generation sites into one helper. Pack the exact 16-entry
magic and Bayer matrices into two 24-bit words each; extraction uses
an unsigned shift/mask, no dynamically indexed 16-element array. All
16 values checked at generation time; RGB555, alpha and shade patterns
share the same tables as before. Noise epoch and hash unchanged. A/B
switches RGDS_P2_FOG_WEIGHTS and RGDS_P2_PACKED_DITHER. Independent
oracle covers all 256 alpha values, both combiner paths, register/shade
fog and ordered shade dither, exact RGBA for direct/replay. Existing
P1.9.5 matrices and tests cover RGB555 and alpha patterns. The Mali
compiler may already hoist uniform arithmetic; measure only at the
end of P2, no promised speedup from these changes alone.

## P2 exact texture-filter bounds and 1x1 specialization

The triangular filter's integer weights are nonnegative and sum to
at most 32; the third weight is the remainder. For every byte input,
adding the rounded signed delta to the reference tap gives a byte,
so the final clamp is redundant. Preserve the same 5-bit truncation,
triangle selection, tap coordinates and center four-tap average.
Independent 1024-position fractional grid across both units, all wrap
modes and mid-texel modes uses the integer oracle and RGBA extremes.
When the effective texture is exactly 1x1 and the exact CC9 byte path
is active, all 3/4 nearest taps fetch the same byte under every wrap.
The CPU sends point mode only for these batches, retaining the recorded
texture generation, sampler and all material state. No global quality
change and no extra shader variants. Count single_texel_filter_bypasses
per report window; it is a batch/tile count, not pixel throughput.
Reference toggles RGDS_P2_FILTER_BOUNDS and RGDS_P2_SINGLE_TEXEL. Verify
full RGBA and point/filter coalescing for 1x1 in both tile units and all
poses. Actual number of qualifying materials in Zoras is not yet known.

## P2 KEEP_COLOR depth-only material specialization

A genuinely enabled KEEP_COLOR blend is GL_ZERO, GL_ONE on normalized
RGBA targets. Mask all four color channels only for that individual
geometry draw, preserving depth and the shader's discard exactly. Do
not optimize the same flag when blending is disabled. For optional
internal shader variants, emit only a constant fragment result when
there is no discard; otherwise execute all existing alpha/coverage,
COPY and DEC tests then end with constant output. This lets the linker
eliminate dead color combiner, fog, RGB dither and final blend work.
Preserve source logical shader identity, record order, pinned textures,
actual draw/triangle count, depth and previews. Limit optional variants
to 3/4 of program capacity; fallback still uses exact color masking.
Scoped mask is restored after each draw; deferred canonical and depth
snapshot save/restore caller color mask. Instrument depth_only_draws and
triangles. Test inclusive texture alpha boundary, no-depth-write,
blend-disabled KEEP, later depth occlusion, destination alpha, complete
canonical RGBA/D24 and composed upper after lazy replay. The reference
build disables RGDS_P2_DEPTH_ONLY. No physical performance claim;
measure how often these masks occur in actual gameplay at P2 end.

## P2 first-cycle rejection and exact strip filter

CC9 cycle-0 threshold with no ordered alpha pattern may reject before
cycle-0 RGB or the second combiner. Require explicit texture LOD. Use
identical rounded/clamped ABD alpha and reference uniform, preserve
raw alpha for surviving cycle-1 math, keep independent final coverage
and other discard rules. Ordered alpha dither stays on the old path.
Existing P1 cycle0 RGBA/D24 and P2 exhaustive byte-alpha tests verify
threshold boundaries, independent coverage, blend and all poses.
The exact byte filter for 1xN / Nx1 uses two nearest taps: the collapsed
axis contributes no difference, either triangle reduces to the same
rounded 1D interpolation, and the center average is identical. CPU
sets immutable filter mode 2/3 only for those actual texture dimensions
in the CC9 byte path. Ordinary point and 3/4-tap texture paths retain
all prior semantics; reference switches disable both optimizations.
Independent 1D oracle verifies 128 coordinates across both orientations,
units, wraps and center modes, direct and all replay poses. Log strip
filter batch count, not claimed pixel savings. The uniform branch adds
an alternate path, so physical performance must be compared at P2 end.

## P2 linked sampler liveness and immutable texture generations

Keep the existing conservative donor used-tile flags and validation.
Store the actual tex0/tex1 linked uniform locations separately. A tile
whose sampler was eliminated by the linker cannot affect a fragment;
skip immediate binding for that dead logical sampler and omit the
texture generation from its recorded batch. Earlier or later live
batches retain exactly the previous generation pin/retirement rules.
No dropped texture input that the shader can sample, no missing-data
fallback, no new sorting. Zero dead descriptors allow the existing
adjacent batch merge to combine draws that differ only in unused
texture state. Test overwrite before and after sealing, allocation
counts, exact RGBA on all poses, and subsequent live green/blue
versions. Count dead_sampler_batches, a batch/tile count; not a
measurement of GPU time or texture bandwidth. Reference toggle
RGDS_P2_LIVE_SAMPLERS=0 preserves the conservative ownership path.

## P2 replay no-effect draw elision

When actual KEEP_COLOR blend preserves all color components and the
record has depth writes disabled, the draw has no observable color or
Z effect. Existing material shaders have no storage/atomic writes or
query/stencil side effects. Skip only such later replay batches,
including their redundant decal-target transition, with an already
submitted draw in the current pass. Keep the first actual draw even
for all-no-effect records, preserve all logo and preview boundaries,
never elide depth-writing masks or blend-disabled KEEP, and leave the
state-diff predecessor pointing to the last actually submitted batch.
Apply identically in normal, eager upper and deferred canonical passes.
New counters distinguish eliminated draws/triangles from actual GLES
submissions. Test masks and later occlusion, full canonical RGBA/Z,
all-no-effect records, and reference A/B without changing pose count.
Reference switch RGDS_P2_ELIDE_NO_EFFECT=0. This is a narrow provable
subset, not general transparent geometry culling or sorting. Measure
occurrence on device at final P2 validation.

## P2.7.1 full-overwrite composition

When upper/lower viewports exactly partition the actual default
framebuffer and every RGBA channel is writable, replace the redundant
black color clear with GLES3 InvalidateFramebuffer(GL_COLOR). Old
pixels have no consumers: both fullscreen triangles overwrite them,
with blend/depth/scissor disabled. Do not merely skip clear on a
potential tile renderer: a fast clear may otherwise be replaced by an
old-image load. The invalidation is only a hint, not evidence of a
bandwidth win. All partial layouts and partial color masks retain the
old clear. No changes to shader, UV, lower texture, HUD overlay, menu,
CRT/scanline, swap cadence or game render targets. Count compose_clears
and compose_full_overwrites per report window. New real GLES fixtures
use six actual pbuffer sizes, poison the previous image twice and
compare every RGBA byte, verify black bars/alpha and orientation,
exercise filters/menu dim and partial mask preservation. Existing
fixture still tests HUD overlay and game target isolation. Reference
switch RGDS_P2_COMPOSE_DISCARD=0. Device impact may be neutral or
negative versus a fast clear; retain A/B and assess at P2.11.

## P2.5.4/5 fixed framebuffer aliases and replay transitions

The target graph is canonical RGBA8+D24, three upper RGBA8+D24
presets, preview RGBA8+D24, independent RGBA8 depth-readback target,
and the default composition framebuffer. DEC must read original depth
while drawing to a color-only alias; every ordinary depth-writing
transition returns to its original FBO. All upper targets allocate
once per preset, preview once per context, canonical once at open.
No target images are resized in place. Use one lazy alias for each of
those five color images, validate once, and delete all aliases before
any borrowed texture is freed. No additional image storage, depth
copy, readback or change to draw order. The old single reattachable
alias remains available with RGDS_P2_DECAL_ALIASES=0. Count actual alias
creates, attachment changes, completeness checks and DEC exits.

The normal replay exit already has its last real target bound after
closing any DEC alias. Remove the redundant canonical bind when no
logo readback or final preview return requires it. After eager upper
replay leave the upper FBO bound until composition or an explicit read
selects the correct target. All captures continue to save and restore
both READ/DRAW bindings; composition always binds default before
sampling the upper texture. No color invalidation, global state cache,
or change in actual geometry, depths, previews or poses. Toggle
RGDS_P2_REPLAY_FBO=0 restores prior binds. Record skipped canonical
binds, not theoretical tile-store bytes. New regression repeatedly
alternates all five target lifetimes, compares canonical RGBA/D24,
preview RGBA5551, displayed upper and lower pixels, read bindings and
FBO object counts (including cleanup/error paths). Warm aliases must
have zero further attachments/checks. Both switches disabled in the
reference build. Physical effect remains unmeasured; GLES binding
alone does not establish a tile store or reload on Mali.

## P2.7.2–4 exact composition, dirty panel and scoped state

Plain composition uses one additional GLES program linked with the
original vertex shader and identical normalized nearest RGBA sample.
Use it for the unfiltered, undimmed upper and always for the lower
and opaque overlay. Filtered or dim upper retains the original effects
program; explicit values installed on entry, no reset for plain layers.
No new filter, UV, scaling, color precision or layer-order behavior.

The game/platform already avoids publishing unchanged panel content.
A renderer-owned 307200-byte CPU snapshot catches identical publications
and limits each actual upload to its smallest contiguous changed row
span. No per-pixel scan, hashing, scratch allocation, row-length state,
GPU readback or cadence reduction. First publication and verify/resume
force full upload. Update snapshot only after successful transfer.
Existing panel update counters count actual GLES uploads; [p2-present]
separates all renderer calls, bytes, unchanged and partial publications,
composition program/layer/uniform counts and skipped calls. CPU copy and
comparison cost may offset some benefit; measure at P2.11.

Within one compose call, clear/invalidate does not depend on viewport,
so the redundant full-window viewport is removed. If overlay actually
draws, it leaves flip_y=1 with the same plain program, so lower avoids
repeating that uniform. No global GL cache across owners, no change to
sampling, default framebuffer, game depth, telemetry or HUD sampling.

Switches RGDS_P2_COMPOSE_PLAIN, RGDS_P2_PANEL_DIRTY and
RGDS_P2_COMPOSE_STATE allow independent reference. Host fixture verifies
complete lower RGBA for six publications (240,0,1,101,240,240 rows),
including disjoint changes and resume; exact real overlay RGBA even
under filtered/dim upper; deterministic call counts. Public CI compares
36 complete generated pbuffer images byte-for-byte across optimized
and all-P2-off reference (six drawable dimensions, three filter modes,
two dim modes). These are synthetic non-ROM images, not GPU timings.
Keep physical gains and acceptance pending until the final campaign.

## P2.8.2–3 indexed shaders and pass-local replay state

The program pool still has 1024 stable objects and no eviction.
An append-only 2048-bucket index compares the entire 64-bit mux and
32-bit flags. Publish only linked programs; reject duplicate/capacity
violations, clear on context close. Index memory is about 32 KiB on
ARM64; the load factor is at most one half. Preserve linear reference
with RGDS_P2_SHADER_INDEX=0. Synthetic full-capacity collision stress
and real API pointer/flag reuse check lookup probes and creates, not
claimed CPU milliseconds. Mesa's disk cache remains unchanged.

A local ReplayScope holds the most recent immutable batch for each
program and each physical tile unit. On A/B/A reuse only uniforms
whose last values remain identical; UseProgram still switches, live
values are installed, and all first uses are explicit. Independently
compare texture generation and hardware wrap sampler; skip redundant
binding of either even across a batch with an inactive unit. No
sorting, draw-count change, persistent GL state or sharing across
external operations. DEC transitions touch only texture unit 2. Reset
at new poses/preview/upper targets and lazy canonical materialization;
compose, snapshot, resume and resource upload are outside the scope.
Additional scope uses about 8 KiB stack on ARM64. Reference switch
RGDS_P2_SCOPED_REPLAY=0 uses previous adjacent-only comparison. Track
actual replay state calls plus skipped texture/sampler bindings,
program revisits, lookups/probes/hits and program creations in
[p2-replay-state]. Existing full visual/regression gates remain; new
synthetic A/B/A fixture checks all poses, exact RGBA, changing alpha,
clamp/repeat and context verification. No claim of device FPS gain.

## P2.1.4 work accounting and framed log schema

[p2-window] schema=1 has start/end tick, elapsed_ns, completed draws
(including hidden), actual swaps and exact host timing numerators.
Legacy fields remain compatible. [p2-work] partitions submitted geometry
by target, counts actual target clears, FBO bind/attach/check calls,
RGBA read requests and successful donor texture payloads/renames.
[p2-material] partitions geometry into KEEP, DEC, blend, cutout, opaque
in that priority; dual-sampler, fog and discard traits overlap. These
are not visibility, GPU cycles, tile stores, or actual bus bandwidth.
Legacy top_clears keeps its old scope. No extra GL queries or sync.
[p2-sensor] reuses existing overlay snapshots, one line per sample,
ND for unavailable values, process CPU 100% = one core, per-client
engine estimates never summed. Logging overhead remains to measure.
RGDS_P2_MATERIAL_TRACE=1 logs first-seen program/target/class, bounded
128 descriptors then truncation, not a frequency census. Default off.
Fixtures verify target/class partitions, eager/lazy, texture payload
and rename counts. Host CI first; P2.1.5 follows with archive analysis.

## P2.1.5 offline benchmark evidence reader

Run python3 tools/p2_report.py analyze ARCHIVE.zip --sha256 HASH.
Run python3 tools/p2_report.py compare BASE.zip CANDIDATE.zip with
optional --baseline-sha256/--candidate-sha256 and group selection
(--baseline-group/--candidate-group). Output JSON; no extraction,
network access or external dependencies. Requires the existing
collector summary.json/launch.log/options.txt/route.txt layout;
multiple pilot/calibration groups supported. Optional panfrost.jsonl
missing means unknown. Validate route hashes, build, measured tick
bounds, checkpoints, summary/raw deltas and rates; no warmup or fake
percentiles. Legacy rounded timing numerators weighted by exact count;
new schema uses integer ns. Per-client DRM deltas use elapsed time,
reject reset, malformed sample, gaps >5s, changed client set or multiple
active clients, never sum engines. Need >=85% and <=105% coverage of
measured duration for estimated ms/update; raw external timestamps
are not tick-exact. Missing/ambiguous values remain null, never zero.
Compare only unique matched presets/scenes, exact settings, route and
checkpoints, config, profile mode, governor, drawable and donor; no
silent pooling of repeated passes or pretending same ELF is independent.
The logged conditions are not all physical conditions. Keep full device
acceptance separate. Timer attribution remains excluded. CI downloads
the two original small public evidence ZIPs at pinned source commits,
checks SHA-256, exercises all 30 passes and synthetic failure cases.
No ROM, private input, SDK or new physical test required.

P2.1.4 integrated host regression passed at 7860476 (run 47542011310).
The first parser integration found the historical native-frame
presentation_target/logic_target control record in six baseline runs.
Handle that exact record separately, assert its target agrees with the
runtime config, and keep strict parsing of actual cumulative reports.
All six prior synthetic parser tests passed; a new regression covers
valid/malformed control records. Do not weaken archive or route checks.

P2.1.5 also retains separate collector and in-process sensor series;
normalizes work by logical updates, and reports measured panel CPU and
upload counts, audio pump/queue and cumulative counter deltas, existing
overlay sampler overhead (not log I/O). Saved preset indices must agree
with actual runtime configuration. Missing optional metric families
remain null; partial window families and counter resets are errors.
Comparisons include identically scoped work and auxiliary deltas, not
fabricated zeros for new-only counters. Audio queue observations are
not physical audio underruns, and window-end queue values are not
continuous extrema. Additional independent synthetic coverage.

## P2.3.4–7 material census, exact alpha dependency split

Public donor actor source at 2e5f5864: BgSpot07Taki_Draw uses separate
opaque/translucent display lists and several independently scrolling
two-tile textures (z_bg_spot07_taki.c:84–132). BgMizuWater_Draw has
prim alpha 102/env alpha 128, two independent 32x32 scrolls. SETUPDL_20
uses MODULATEIA_PRIM and threshold/cloud blend. The actual generated
Zoras asset display lists are not present; never identify the water
fixture as a scene capture or infer frequency from it. Existing
water/mote/lens/DEC/coverage/CC9 fixtures provide real GBI decoding of
synthetic lists with those known states.

RGDS_HOST_SHADER_AUDIT is only enabled in the desktop donor test.
Optional dump captures each successfully linked shader's exact GLSL,
active uniforms/samplers and actual submitted geometry counts. Each
triangle's complete target area is a loose upper bound, not actual
raster or visibility. Count observed effective point/3-point/strip
pairs on live units; no new production variant/cache key. Census is
bounded by the existing 1024 program pool, contains no assets, and CI
checks source ordering and live delayed-sample GBI coverage. Retain
JSON and GLSL as generated regression evidence. Host Mesa active
uniforms are actual link results, not Mali codegen register pressure.

A concrete opportunity: early_cycle0 previously sampled both texture
units before its proven legal discard. Use exactly the same signed
range/cancellation rules as the CC9 emitter to determine first-alpha
texture dependencies, then sample only later-used units after that
threshold. Initial COMBINED=0, zero C and A=B are handled; conservative
for all remaining aliases. Explicit base LOD, byte CC9 and the existing
early-cycle gate required; COPY has an independent earlier consumer
and ordered alpha patterns keep old path. No moved implicit derivative,
new shader key, frame order, rounding, alpha/coverage/fog change, or
runtime branching on material metadata. Other GLSL code unchanged.
RGDS_P2_DEFER_ALPHA_TEXTURES=0 restores old placement. Test one/both/no
first-alpha texture dependencies, cancellations, initial COMBINED zero,
point/three-point/mid-texel, wrap, exact 127/128 boundary, RGBA and D24,
direct/three poses plus actual donor GBI. Further lane pruning that
Mesa already performs is not useful without evidence. Wait for fixture
census before deciding if any new filter specialization is justified.
Physical savings unknown, compiler may hoist samples or diverge.

Public CI 47542938348 passed: 34 linked programs, 33 drawn, 2 drawn
with live delayed samples and 35 observed program/filter pairs. These
fixture counts do not justify more filter variants in the production
pool. P2.3.6 is NO-GO for additional default variants in this phase,
not a claim that specialization cannot help on Mali. Revisit only
with actual physical material distribution and measurable opportunity.

Additional isolated donor A/B gate: compile the same patched GBI/matrix
objects once, run complete donor fixture with only
RGDS_P2_DEFER_ALPHA_TEXTURES disabled, compare all visual files and full
320x240 RGBA/D24 for direct and canonical deferred-alpha draws. Inventory
must have the same shader identities, active uniforms/samplers, geometry
counts and observed filter pairs. For changed GLSL, remove only the
identical delayed sample declaration lines: the remaining source must
match byte-for-byte. Independently decode first-cycle alpha mux to
reject any delayed required texture. Source-level proof, independent
pixel oracle and real interpreter equivalence complement each other;
no change to device validation or claim of Mali compiler execution.

## P2.4.4–7 safe rejection and depth/overdraw audit

P2.3 isolated gate 47543187080 passed, including full RGBA/D24, same
linked program identities and exact GLSL except moved samples.
P2.4 does not infer Zoras' material prevalence from synthetic water.
Public Spot07 waterfall/river actor submits distinct opaque and
translucent lists with independently scrolling textures; water color,
second sampler, alpha/fog and depth/blend must retain their order.
The real donor test includes two-sampler scrolling water, Lens,
DEC, motes, coverage and ordered alpha. The generated scene lists
remain unavailable without ROM; do not claim physical census.

Add host-only scissor intersection times triangle count as a loose
submitted pixel bound (not projected area, visibility, overdraw or
actual invocations). Per-window [p2-overdraw] records overlapping
traits: dual sampler + blend, coverage, depth write, natural early
depth candidate (depth test, no discard/DEC; no shader depth output).
These describe eligibility, not what Panfrost executes. No forced
early_fragment_tests, prepass, depth mask change or reordering.

P2.4.6: an enabled zero-size scissor or one wholly outside canonical
bounds is empty for every supported upper target: monotonic scaled
edges and exact endpoints. Restrict proof to safe integer ranges.
No viewport-zero assumption, geometry clipping, visibility guesses
or per-vertex CPU scan. P2.4.7: exact conservative CC9 alpha subset,
direct D when A=B, C=0 or known zero COMBINED. Resolve only byte
registers/zero/ONE/known previous alpha; unknown shade/texture/product
falls back. Final clamped byte < ref proves discard, including
cycle-0 threshold and independent final coverage. Exclude ordered
alpha adjustment and COPY. No elimination of ordinary zero-alpha
blends; even they may write depth. Keep first actual draw of each
pass, all preview/logo records and record-time validation/texture
pins. Replay state describes last actual submission, no skipped
state installed. Cache decision with immutable batch, include reason
in merge equality. Separate reference switches. New work deltas
count eliminated batches/triangles, not GPU cycles. 20-case fixture
compares actual immediate canonical RGBA/D24 with replay, three poses,
320/640, eager/lazy, first draw and logo, plus full stacked image
comparison against reference switches-off fixture. No private CI,
ROM, SDK or physical test. Source investigation rejects broader
translucency deduplication and speculative early-Z/clip algorithms.

Tightened alpha proof: only the initial COMBINED=0 permits removing an
otherwise unknown product. A runtime-zero first-cycle register may
still leave an unknown product in generated GLSL, so the second-cycle
case deliberately falls back, even if ordinary finite values would
reject. Added explicit 21st fallback fixture plus parser coverage for
new overdraw windows, invalid trait counts, tick mismatch and partial
families. No assumption about NaN times zero.

P2.4.4–7 host gate passed at 55bfdd0 (public CI 47543713591): all 21
elision cases at 320/640, reference and optimized complete stacked RGBA
and canonical RGBA/D24 byte-identical; first real draw and logo intact.
All nine parser tests, pinned 30 physical archive passes, real donor
water/alpha/Lens/preview/DEC and isolated P2.3 shader A/B passed. Physical
benefit of each elision and the actual scene census remain pending.

## P2.5.6–7 target lifetime audit / P2.6 texture storage experiment

Source audit at 9871432: full game-target clears are necessary because
ordered replay may leave uncovered pixels, blend against the initial
color, or consume depth via DEC. Clear may itself be a tile fast-clear.
No format change, unconditional color invalidation, or speculative
full-overwrite proof. Upper target allocations are once per preset;
preview is lazy. Port3ds_GetDepth returns a complete canonical D24 CPU
buffer, and pause/transition color consumers share the same sealed
record. Depth-only replay or partial readback would require a new ABI
or risk a second materialization. No readbacks in the measured baseline
windows; retain existing implementation. These are source decisions,
not measurements of bandwidth on Mali.

P2.6 first block: [p2-texture] exact window deltas include small
(<=32x32 in both dimensions) and NPOT RGBA8 uploads and payload bytes,
same-size immutable-generation renames, retained and reused storage.
Traits overlap; not unique assets, decoded N64 format or actual bus
bytes. Existing donor cache keys/TLUT/range/mask rules untouched.

Opt-in RGDS_P2_EXPERIMENTAL_RETIRED_POOL=1: retain at most 16 detached
retired names, <=256 KiB of nominal RGBA8 payload, only on the next
record_begin after forgetting the old deferred canonical. Same exact
width/height only; no content reuse, all bytes uploaded. Commands on
the same GLES context are ordered, so earlier submitted draws retain
semantics even if the driver stalls or renames physical backing.
A pinned/current generation never enters the pool. On error the borrowed
name is deleted without publishing the failed generation. Abort, close
and resume verification release the pool. No sync, extra GPU query,
cache hashing or new driver dependency. Default OFF until device data
justifies any benefit versus deletion/renaming. Host fixture covers
nine replay poses, exact red/green generation isolation, repeated
reuse, oversize rejection, abort and injected subimage OOM. Original
1200-record lifetime and 2400-delete checks remain unchanged with the
experiment disabled. Parser retains historical schema compatibility and
checks reused uploads against subimages and renames. CI pending.

Public host CI 47544761741 passed at 2e59828, including experimental
retired storage reuse and all existing regressions. Default remains off.

## P2.6.3-4 exact physical-view lookup before staging

The 0116 shadow path proves a physical view and revision, then
copies/reinterleaves bytes before checking the decoded cache. Separate
the actions with a stack-local base/pitch/rows/banks/stride plan.
Validity, owner, DXT, bank, palette, mask and revision keys remain
unchanged. Materialize only on a miss. The independent
RGDS_P2_DEFER_TMEM_GATHER=0 reference retains eager copying.
Actual donor fixtures revisit unchanged I8 composite and independent
RGBA32 bank views after other tiles; validate pixels, hit counts and
avoided bytes across direct and replay paths. A/B compares donor visual
artifacts with only the new interpreter switch disabled.
[p2-tex-cache] records hits/misses, shadow subset, logical source bytes,
avoided staging bytes and format/size/unit/wrap-axis partitions. These
are not GPU samples, bus bytes or measured milliseconds. Host gate and
device prevalence remain pending. No SDK, ROM or physical test.

## P2.6.6, P2.7.5 and P2.8.4-6: exactness before speculation

Public gate 47545618316 approved the TMEM lookup-before-staging A/B.
Two live samplers may share a physical generation but differ in wrap,
filter or UV. Collect nested input-batch/triangle opportunities while
copying the existing immutable vertices; no extra vertex pass, no
change to shaders, taps or order. Raw bit equality is an opportunity
signal only. No alias or extra shader branch without device census.
The existing independent-sampler fixture and a four-stage census
check differing generations, wraps, UVs and identical raw inputs.

Composition blit rejected on source evidence: would require read FBO
for lower CPU texture, different orientation/partial-mask/effect paths
and exact nearest tie/default-format proof; no measured bandwidth win.
Keep existing one-triangle plain/effects compositor. Replay already
uploads one 80-byte exact interleaved vertex per input vertex per
logical record; unused stereo flag removed, VAO layout stable. No
quantization or additional in-flight buffers.

Derived program cache: three positive-only pointers on each stable
program for added DEC, KEEP depth-only, or both. Preserve exact key
and flags, optional depth-only capacity fallback, current-program
restoration and context lifetime. No negative caching, shader source
change or extra program. On repeated hits skip indexed lookup entirely.
Reference RGDS_P2_DRAW_VARIANTS=0 retains previous resolver. Host
test revisits all four states, asserts no new programs or index lookups
on cached variants; existing exact depth/color and all-pose gates remain.
Host shader-create ns includes GLSL generation, compilation, linking
and uniform setup; only measured at successful new program creation,
not GPU elapsed time, with timed/invalid-clock partition. Mesa cache
defaults and source portability unchanged. No measured device gain yet.

## P2.9.1-4 host pacing and audio scheduling

Public CI 47546502413 approved the prior sampling/derived-cache work.
Separate nested successful native pose wall spans (geometry submission,
finish incl. drawable query, compose) from the frame-clock outer draw.
The spans are not GPU execution, exclude menu/resume/probe compositions,
and must not be added to the outer draw span. Counts include composed
or true hidden canonicals; track invalid clock samples separately.

Resume posted before the next logic call can no longer rewind a newer
base or charge intentional sleep as late logic; reset interval history
and learned lead only on explicit resume or presentation-rate change.
Normal 20/30/60 scheduling, missed/rejected/suppressed classification,
real canonical depth, and no catch-up logic remain unchanged.

In wait_until, a slow audio pump could keep selecting expired deadlines,
even after the caller deadline. Retain regular cadence and small
catch-up with budget; if severe lag, a pump itself spans a period,
or the deadline is reached, move past expired opportunities. On
deadline completion return to the caller immediately. No PCM queue
discard, change of engine rate, new worker, or governor changes.
Counters describe skipped pump opportunities, not audio drops or xruns.
Fake-clock tests cover slow/overdue pumps, resume and FPS switch;
host parser negatives and real SDL pose count check included.
Device audio/performance measurement and final P2.9.5 audit remain.

## P2.9.5 and P2.10 integration candidate

Prior public gate 47546778559 passed. Add a presentation epoch to
the frame clock on explicit resume/rate change. The existing 1 Hz
sensor window will not attribute mixed menu/suspend/rate intervals to
gameplay CPU/GPU/FPS. Tests cover skipped subsecond calls, discontinuity,
recovery, long gaps, disabled state. No extra reads or GPU sync.

P2-FEATURES.json and p2_candidate_gate.py inventory the 32 compile
switches and reference fallbacks, explicit opt-in retired pool, and
conservative ARMv8-A/O2 profile. Host all-off and isolated donor alpha,
TMEM and derived-program paths are compared; targeted UBSan covers
pure scheduling and overlay, not the whole game.

An explicit candidate request runs the integrated public host gate
first, then the existing pinned, source-only ARM64 full-link recipe
and archive audit, with one SDK preparation. Separate package and
candidate manifest identify source, ELF, ZIP and feature manifest.
No SDK in ordinary host-only pushes. No physical or public release
approval implied. Existing P1.10 stable branch unchanged.

Historical baseline #3 is b525845 source with recorded physical
ELF ef4e6e53fc50a3912c80ce0ece29d77f7af9bad40f3fc16522cd9a1ad5452907.
CI 47526696733 artifact 15935741838 reports ELF
230e9323c8b16088250a4e26a38144d769b2838754a4e0485c6f3e69766f65f0
and ZIP 04e4b213f7cf3a31378be67f3bddf83c81c47718799f3e8772a42e32705d431a.
Mismatch unresolved; do not substitute archived binary for an exact
physical baseline. Use historical evidence with this limitation and
keep any matching original binary, recipe and prep files for rollback.
No baseline rebuild. Back up data/config and saves before replacing
candidate code; runtime cache is bound to the exact ELF/recipe and must
be verified or regenerated locally. Device-only real-ROM validation
and final benchmark remain deferred.

## P2.10 consolidated candidate evidence (2026-12-05)

Public run 47547379492 completed successfully (host job 145758960406,
ARM64 job 145759603266). Candidate source 7db4f8cb006d0eb7915e0d18dbb7ed8a2f6389b1.
Host gates include exact GLES/GBI, isolated reference comparisons,
prep UI/cache fixtures, 30 historical passes, 32 feature switches and
targeted UBSan. ARM64 link and independent archive audit passed:
1179 reconstructed ranges, 1006 asset sections, 173 overlay spans,
92407 symbolic relocations and 21 preparation modules.
Artifact 15943782816 (expires 2026-12-12), inner ZIP SHA-256
35df4c0db0816c70601a9f90f64ec6236b1e3c650953188cfe1fcacb28cc293c,
packaged ELF SHA-256
458d1c01165eb7b9ff88317c46df8916ace9d4f973bcd6e46dfb94b0d2fa502f.
No ROM or private build. No claim of device execution. P2-FINAL-ACCEPTANCE.md
records the test protocol and baseline/harness limitations. This is a
documentation-only update, not a different candidate executable.
