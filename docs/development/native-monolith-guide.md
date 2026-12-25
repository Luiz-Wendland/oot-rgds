# Native monolith: maintainer guide

Status: experimental branch. This guide describes the implementation,
not a release approval or a statement of physical compatibility.
See [migration and test history](native-monolith.md) for individual
phases and [the experimental workflow](../../.github/workflows/native-monolith.yml)
for executable acceptance gates.

## Design and ownership

One ARM64 Linux executable and one owner thread; game/compatibility
code preserves the donor freestanding C90 ABI, hosted code uses C11.
The original GBI interpreter records actual geometry. At 20/30/60 Hz
presentation targets, the scheduler decides which poses to draw and
which composed frame may request a swap; the game advances at 20 Hz.

| Boundary | Main owners | Contract |
| --- | --- | --- |
| Device identity and events | platform_identity, platform_controller, platform_evdev, platform_lifecycle | Probe hardware, latch input, report lifecycle; no gameplay decisions |
| Display | platform_display, dobra_frame | Context, physical geometry, dual-screen layout and swap token |
| Settings and UI | platform_settings, platform_ui, rgds_settings, rgds_settings_store, rgds_settings_panel, rgds_panel | Validated settings, owned snapshots, actions; never retain arbitrary game pointers |
| Runtime | banana_game_loop, frame_clock, runtime_audio, runtime_capture, runtime_telemetry | Sole update/record/pose orchestration; no game update or swap from an observer |
| Audio | banana_audio | PCM queue, pause/resync and queue observations; no new mixer thread |
| Renderer | gfx_rgds_gles | Pass ordering, error propagation and donor ABI |
| Shader state | rgds_shader_source, rgds_cc9_analysis, rgds_alpha_proof, rgds_shader_pool, rgds_register_state | Stable logical program identities, unchanged GLSL, constants and exact proof subset |
| Geometry | rgds_replay_record, rgds_replay_vertices, rgds_replay_state | Immutable sealed record; pin texture generations, preserve order and replay side effects |
| GL resources | rgds_texture_resources, rgds_render_targets, rgds_target_types, rgds_compositor | Context-owned names and lifetime, transactional presets, borrowed presentation image, final compose |
| Memory | native_lowmem, native_arena, native_vrom_lookup, native_vrom, native_texture_order | Low 32-bit command addressing, LP64 bounds, map/retired checks and texture provenance |
| External boot | native_external_boot, native_external_file, native_external_auth, native_external_load | Read into private staging, authenticate against trusted linked digest, only then restore |
| Persistence | rgds_autosave, rgds_savestate | Existing game save semantics and explicit ownership |

Game-facing symbols are adapters, not invitations to import game state
into unrelated owners. The renderer coordinates the owners rather than
sharing mutable implementation internals. The include gate audits 19
families; the build gate checks the actual compiled source inventory.
Do not make new public APIs just to mirror every private helper.

## Making a change

1. For platform/renderer changes, edit the owning source under `port/`.
   Keep its interface narrow, preserve owner-thread and failure contracts.
2. For donor game/shim changes, materialize the pinned checkout using
   `python3 tools/native_workspace.py prepare`; edit its C directly.
   Normal builds use `native-base.diff`. Use `--compare-legacy` only for
   an independent reproduction of the 89 historical inputs and a check
   of which donor paths changed. Test behavior separately.
3. Add a fixture at the smallest relevant boundary and preserve existing
   integration and reference parity tests. Run the matching host test,
   then the real donor and ARM64 workflow on the branch.
4. Do not turn an experimental switch on because a synthetic benchmark
   improves. Use physical matched evidence. Review both resulting images
   and mandatory canonical/capture effects.
5. Keep changes scoped. Do not change game assets, original game ABI,
   fixed link layout, save/config formats or install paths as a side effect.

### Reviewed donor delta (local only)

After the workspace is prepared, leave the reviewed edits unstaged.
Export only existing tracked text C/header changes under the approved
source roots; enumerate **all** changed paths explicitly:

```sh
python3 tools/native_workspace.py status
python3 tools/native_workspace_delta.py \
  --path src/code/graph.c \
  --out build/reviewed-graph-change
```

This example assumes only that file has changed. The exporter rejects
untracked, staged, generated/private, new/deleted/renamed and binary
changes. Two independent temporary indices compare the tree of the
edited worktree with the tree produced by replaying the exact diff.
It leaves the real checkout and its index unchanged. Inspect
`reviewed.patch` and `receipt.json` locally. The output is ignored,
not a commit, upload or license/redistribution grant. Incorporating a
reviewed delta into the public pinned series is a separate explicit
review action; no exporter automatically updates that series.

## Handheld acceptance and performance evidence

Run `python3 tools/p6_workload_report.py launch.log --output report.json`
on a complete, single-session telemetry log. Use `RGDS_DIAG_TRACE=1`
for SDL setup diagnostics. Compare against a separate launch with
`RGDS_DIAG_READBACK=1`; inherited `SDL_BANANA_READBACK=0` also forces
readback in the firmware, so the handheld setup clears it by default.
Record board, firmware, build SHA, scene, resolution and presentation
target separately. A GBM surface proves allocation only. Check both
physical displays and record DRM errors, including after resume.

### Reading intermediate-pose suppressions

`[native-frame] suppressed` is cumulative within one runtime session, not a
per-window delta. For a report window, subtract its value at the starting
tick from the value at the ending tick. Pair those boundary frame records
with the `[p2r-runtime]` record at the same ending tick: its `owner_skips`
is already a window delta and is a subset of suppressed intermediates.
Thus `canonical_only` suppressions for that window are
`Δsuppressed - owner_skips`; do not add `owner_skips` to `Δsuppressed`.
Start a new calculation after a new launch/session; do not difference
cumulative counters across separate sessions. Resume does not by itself
make these suppression counters per-window.

Example (synthetic): if `suppressed` is 12 at tick 800 and 27 at tick 900,
and `[p2r-runtime] end_tick=900` reports `owner_skips=4`, then the window
has 15 suppressed poses: 4 owner skips and 11 `canonical_only` suppressions.
The parser checks that owner skips do not exceed the suppressed delta.
`canonical_only` covers a pending frame capture or equipment preview; it
does not identify which one. `preview_clears` is renderer work, not a count
of pending-preview ticks. Ownership may also suppress poses, so preview
activity alone does not attribute the whole remainder.

### Local input trace (commit `47858db`)

For one diagnostic launch, create an **empty regular file, not a symlink**,
at `<Ports>/oot-rgds-plus/.rgds-input-trace`. It is local runtime state and
must not be added to the package. The canonical `Ocarina of Time.sh` launcher
logs `[launcher] input_trace=1`; the runtime must also log
`[physical-input] input_trace=1`. These confirm opt-in reached both layers.
Without the marker and without inherited `RGDS_INPUT_TRACE=1`, tracing stays
off. To disable it, remove the marker and clear any inherited
`RGDS_INPUT_TRACE` override from the launch environment.

Brief physical check: launch from Ports, verify both confirmation lines,
then try Start/A and the left stick at the title screen. If F2+Start opens
settings, test navigation and cancel. `physical-event` records raw SDL
button events before platform filters; `physical-sample` records the
platform's logical delivery after menu/input ownership; `[input-trace]
n64-pad` records changes to the mapped game-controller mask. They describe
different boundaries. Without active trace markers, missing event lines do
not establish an SDL failure. Review logs for local paths and other private
details before sharing; do not publish an unreviewed log. Trace runs are
diagnostic, not performance measurements.

When emitted, `[input-trace] logic` is printed only when the measured
`total_ns` is at least 32,000,000 ns (32 ms). Its `tick` is the next candidate
update (`completed_updates+1`), and `start_ns`/`end_ns` delimit that logic
trace using the monotonic clock. Duration values are nanoseconds. The current
field names are `total_ns`, `input_ns`, `pause_menu_ns`, `reconfigure_ns`,
`padmgr_ns`, `null_audio_ns`, `sram_ns`, `update_ns`, `gfx_record_ns`, and
`residual_ns`, and `unclassified_ns`; `result` is the update result.

`total_ns` is the enclosing interval. `input_ns`, the named phase durations,
and `update_ns` are measured top-level intervals within it. `gfx_record_ns`
is nested inside `update_ns`, measured around `gfx_rgds_record_frame`; it is
informational and must not be added to `update_ns` or subtracted a second time
when accounting for `total_ns`. `residual_ns` is the legacy remainder:
`max(total_ns - (input_ns + pause_menu_ns + reconfigure_ns + padmgr_ns +
null_audio_ns + sram_ns + update_ns), 0)`. The planned `unclassified_ns`
keeps that same top-level accounting meaning: time in the trace not covered
by those measured intervals. It is not a separate phase and must not subtract
the nested `gfx_record_ns` again. Keep `residual_ns` for compatibility; do not
silently redefine it when adding or clarifying fields.

These are inclusive group durations: `total_ns` includes all work in the
trace, and `update_ns` includes the graphics recording nested within the game
update. They are host CPU-side elapsed times, not GPU execution or scanout
times. A trace below 32 ms is omitted, not emitted with zero durations.

With `RGDS_INPUT_TRACE=1`, a successfully sealed record whose measured
record interval is at least 32 ms also emits `[rgds-record-trace]`:
`start_ns`, `end_ns`, `begin_ns`, `seal_ns`, and `mixed_ns`. The timestamps
are `CLOCK_MONOTONIC` nanoseconds. `begin_ns` spans record begin;
`seal_ns` spans record sealing/publication; `mixed_ns` is the interval
between the end of begin and the start of seal. The record trace covers
`start_ns..end_ns` and should be matched to an `[input-trace] logic` interval
that contains it; it has no separate tick field. Its begin/mixed/seal
durations partition that record interval. `mixed_ns` is not a measurement
of `gfx_run`: it includes the intervening recording work and any other
work in that interval, so do not label it or interpret it as a standalone
`gfx_run` duration.

`[native-audio-empty]` likewise retains `tick` and `gap_ms`, adding monotonic
`start_ns`/`end_ns` and `anchored`. Its tick is the number of updates already
completed when the pump starts; with no prior pump anchor (including directly
after resume/rebase), `anchored=0`, `start_ns=end_ns` at the current pump
sample, and `gap_ms=0`. Otherwise the timestamps delimit the pump-to-pump
gap. These fields correlate diagnostic events in one monotonic-clock session;
they do not turn logical ticks into elapsed-time counters. Existing parsers
may ignore the appended key/value fields.

The SDL regression detaches the live GLES context before both immediate
and deferred resume. It checks that the same window and context are
rebound and that the stale backbuffer is never presented. A destroyed
context is a separate failure: the renderer currently keeps texture
names and dimensions, without CPU copies of all retained generations.
If GL reports context loss or missing panel resources, stop drawing and
return through normal shutdown. Reopening an empty context alone would
leave recorded poses pointing at invalid textures and programs.

For a separate diagnostic pass set `RGDS_DIAG_GPU_TIMER=1`. On drivers
advertising `GL_EXT_disjoint_timer_query`, one visible pose in every 30
at most is sampled, from recorded drawing through composition, excluding
swap. The owner checks availability before reading a result. A pending
query at shutdown is discarded. Clock resets and interrupted poses are
excluded. The session-wide mean and peak mix all modes; use one scene
and setting per session. An unavailable extension or missing summary
leaves timing unknown. Compare default runs separately for timer overhead.

Use `RGDS_DIAG_GPU_TIMER=composition` in a separate run to enclose only
the GLES composition of the stacked image, including the overlay when
enabled. The query excludes recorded drawing, top-target finishing and
swap. It reports the two panels together; it does not isolate either
panel, measure scanout, or turn the difference between two session means
into an exact GPU cost on a tiled renderer.

For a new handheld baseline, record the commit and ELF checksum, model,
firmware, kernel, Mesa, and observed GPU frequency and temperature. Start
with 320×240 at a 60 Hz presentation target, then repeat the same route
at 480×360 and 640×480. Capture the steady portion after warm-up with
one resolution and set of effects per session. Run with diagnostics off
first; then repeat with each GPU timer scope independently. Keep logic
updates, host swaps, actual DRM flips (if observed), pacing percentiles,
and audio queue observations distinct. An empty queue observation alone
does not establish an audible underrun. The
[P2.1.1 archive](history/report-3.md) is a historical reference, not the
baseline of a newer executable.

For the independent-panel experiment, keep `platform_display.c` responsible
for choosing and restoring the display path. The first KMS prototype should
use physically sized buffers and the existing GLES sampling and effects.
Discover connectors, CRTC/plane compatibility, formats and modifiers rather
than assuming a DRM card number or connector order. Validate both panels in
one atomic `TEST_ONLY` request before attempting a live commit. Retire a
buffer only after completion of the commit that **replaces** it on that
panel; completion of the commit that first displays it is insufficient.
Keep the SDL path available if capabilities are missing, and validate
suspend, resume and shutdown before considering runtime fallback. The
combined SDL composition remains the pixel reference for both models.

For the shader investigation, `RGDS_P6_BATCH_CENSUS=1` adds effective
filter counts for each live sampler unit: point, triangular, strip X,
and strip Y, weighted both by sealed batches and by their triangles.
`tools/p6_workload_report.py` aggregates these fields over complete
windows; older logs report the counters as unknown. These counts measure
sealed descriptors, before replay repetition or elision. They are not
fragment invocations or a breakdown of GPU time.

The historical `7db4f8c` Plus log has 34 complete windows, 3,400 updates,
1,709 lower uploads, 18 HUD redraws, 245 empty queue observations and a
240.504 ms maximum pump gap. Peak process RSS was 167.754 MiB. The log
lacks a known steady resolution and GPU timing. Investigate queue gaps
across suspend/menu boundaries before changing the audio buffer. Compare
panel content and forced restores before eliding any upload. These counts
cannot establish a regression or a performance result for the current build.

Before promotion, use disposable data directories on both boards. Verify
first launch and warm launch, touchscreen corners and upper rejection,
menu and right-stick controls, sleep by lid and power, direct exit and
group termination, settings round-trip, SRAM reopen and GPU governor
restoration. Include BananaOS 0.6 and 0.7 regression checks and 0.8.0
and 0.8.1 follow markers. A failed context check aborts presentation;
recreating lost GPU assets is outside the current recovery path.

## Reuse in the other RG DS ports

This is a source-level reuse map, not a claim that SM64 or Zelda3
currently share an ABI or have been migrated. Start with a standalone
fixture per candidate, then a game-specific adapter in each port.

| Candidate | Reuse boundary |
| --- | --- |
| Identity probing, display geometry/Dobra layout, physical-input/hotkey primitives | Highest value. Share hardware facts and mapping primitives; preserve each game's semantic controls. |
| Frame clock and PCM queue | Reuse contracts selectively; do not impose OoT's 20 Hz logic or audio format on another game. |
| Settings persistence and overlay presentation | Reuse mechanism, not OoT option IDs, menu contents or save format. |
| GLES dispatch, resource lifetime and texture/target helpers | Candidate after matching GL formats, context and ownership; no forced shared renderer. |
| N64 combiner, immutable replay, VROM, low arena, ROM-free reconstruction | OoT/donor-specific until independently proven applicable. Zelda3 need not implement N64 contracts. |
| HUD, touch actions, equipment preview, game-side shims and saves | Remain game-specific. |

No new shared library or cross-repository dependency is required to
finish this branch. An independent shared platform can be evaluated
later with explicit versioning and real tests for each consumer.

## Acceptance and release boundary

Automated acceptance is the **exact commit** with all three jobs
`real-donor-visual`, `native-donor-abi` and `p2-arm64-candidate`
successful, not merely a green compilation. The donor ABI job runs the
existing ARM64 game/audio and synthetic consolidation suites; it does
not execute a complete retail game or require a ROM. Check donor tree parity, architecture boundaries,
actual donor ABI, fixture/source/pixel/D24 parity, all native objects
and the sealed ROM-free archive gate. Once both prerequisite jobs and
all ARM64 package checks pass, the workflow retains structural and
visual evidence plus the audited installation ZIP, SHA256SUMS and
candidate manifest in the `oot-rgds-native-monolith-<commit>` Actions
artifact (14 days, subject to repository retention policy). The outer
Actions archive is not the installation ZIP: extract it first, verify
`sha256sum -c SHA256SUMS`, and install the inner ZIP according to the
installation guide. The manifest binds the source, ZIP, sealed ELF,
recipe and link identities. No unsealed objects, ROM, local cache or
saves are uploaded. The artifact is an experimental device-test
candidate, not a stable release or physical validation. Rebuilding may
produce a different archive hash.

Physical acceptance is deliberately short and separate. After explicit
authorization to build a test package, back up the game folder and
keep the local ROM/data tree as described in [installation](../installation.md).
Record candidate identity, model, firmware and settings; do not upload
the ROM, cache or saves.

| Smoke test | Pass criterion |
| --- | --- |
| First launch/cache | Local preparation completes and title opens; second launch reuses the valid cache |
| Normal gameplay | At 320x240 and normal 60 FPS target, upper image, lower map/HUD, audio and controls behave as on the prior build; no new crash or obvious regression |
| Menu/ownership | F2+Start opens/closes settings; change one presentation preset and restore it; close/reopen lid; resume both displays and sound |
| Save/relaunch | Normal save survives exit via F1+Start and relaunch; use a safe test slot or backup |
| Original RG DS | Separate physical check if a device becomes available: geometry, two sticks, lower touch and hotkeys; otherwise retain experimental support |

No exhaustive new playthrough or resolution sweep is required just
to establish this initial smoke test. It does not certify every
scene, long-run stability or FPS. A new performance claim needs a
matched physical measurement; diagnostic-enabled runs are not default
benchmarks. Keep vertex packing at reference default and batch census
off unless explicitly running a diagnostic. Alpha and material-key
labs must never be selected by production code.

If a smoke test fails, keep the known release and report the precise
candidate identity, failing subsystem and minimal reproduction. Do not
repair it by weakening the parity or archive gates. Main and release
publication require separate maintainer authorization. The historical
baseline is not evidence of physical validation of this branch.
