# Native monolith — architecture and migration

Status: experimental, no merge or release authorization. Baseline: `2065059f7c742894d0ccf56b0370fe893ab0c316`
(the audited v1.0.1-rc.1 source; hardware acceptance remains separate).

## Decision

One ARM64 process and executable. Original game code keeps its freestanding
GNU C90 ABI; platform/runtime code uses GNU C11. Python remains tooling,
not a per-frame runtime dependency. No new renderer, IPC, ECS, Vulkan,
mandatory shared engine or language migration. Preserve the actual
GBI interpreter and GLES replay, original 20 Hz updates, 20/30/60 presentation,
canonical side effects, texture generations, PCM behavior, SRAM and ROM-free
contracts. Keep existing installation paths.

## Phase P0: editable source and parity

The public repository does not assert a blanket redistribution grant for
the donor. Do not vendor its full source or commit retail inputs. Instead,
materialize the pinned source into an ignored local checkout:

    git clone https://github.com/Andresac90/OOT-64-3DS-Port.git donor
    git -C donor checkout --detach 2e5f586466b95fd64eb82914a1fc5e83e3de3f94
    python3 tools/native_workspace.py prepare
    python3 tools/native_workspace.py verify

Preparation applies `native-base.diff` once and checks its Git tree against
`97f23445d370e9279d7ff03d760adc7039143870`. The receipt records the base SHA-256. Use a fresh checkout
and receipt when migrating from schema 1. Only `--compare-legacy` replays
the historical series in a separate checkout. That checkout must reproduce
`f70158ddd392006db6b6318ad7d7b80d3040c27a` (89 inputs at `1580acb`).
The optional comparison reads the [archived series](https://github.com/Luiz-Wendland/oot-rgds/tree/1580acbcffe0fd0976d8b9112d79ef7c5e7c9661/patches)
directly from Git objects into a temporary directory. For a shallow clone,
fetch that commit before adding `--compare-legacy` to the prepare command:

    git fetch --no-tags --depth=1 origin 1580acbcffe0fd0976d8b9112d79ef7c5e7c9661

The normal workspace, build, tests and package do not require this fetch.

17 minimal-delta donor files remain in `native-base.diff` (see P0 closure update below). Dampé's optional heart prize uses a live item update
callback as its identity; the actor and save layouts are unchanged. The local cooperative OS supplies queues,
clock, input, framebuffer and audio retrace services. The lower panel reads
native inventory snapshots. `native_graph.c` owns the state loop, file-select
HUD handoff and autosave boundaries; the donor still builds display lists.
Native font DMA and gameplay services own the ordered font, alarm, floor
placement, dance rates and King Zora movement. Only the Zora and Forest
Stage actors select the alternate progression queries. Only seqplayer and
playback select the native mixer and sequence envelope reader.
`native-service-bindings` reports the flags shared by Make, the ABI probes
and the independent census. The compiled contract checks the actual imports
and the ownership of both graph entry points.

The native combiner ABI includes the replay alpha threshold. Native room
JPEG decoding processes one MCU at a time and commits the image only after
a successful scan. `native_slot_io.c` seals single-slot writes and leaves reserved bytes untouched.
The save session owns the SRAM device offset and
serializer API. Native cutscene declarations and the LP64 buffer extents
are supplied by the port. `port/native_platform_abi.h` binds LP64 guest
scalars, address conversion and interpolation before donor includes. `port/abi/`
provides segment and panel headers; only freestanding units use its stdint.h.
Retail 64DD entry points share the cartridge-only probe implementation. The synchronous scheduler, cartridge-only disk probe,
audio heap, LP64 audio table storage and signed fixed-point matrix conversions are local C modules. Native
audio packets check the guest address before truncation. The S2DEX interface
uses 32-bit image addresses. The title registers the logo before submission; the
sky suppresses stereo tags and the map uses the linked mark table. Animation DMA
checks the entire relocated bank span before copying a frame. Gerudo material
selection, block acceleration and scarecrow recognition are scoped to their
respective actors. Seventeen pinned donor units use existing little-endian,
static overlay, interpolation and audio code via `native_donor_paths.h`.
Only those units select the donor's `__3DS__` branches, after binding native
color layout and segment resolution. Recheck object parity before extending
this list or updating the pin. The renderer and hosted code are excluded. `native_depth.c` handles CPU depth reads and
`native_system_arena.c` and `native_syscfb.c` own the two low-memory APIs. The 29 inline asset owners use unmodified donor C.
Storage is identified by asset includes; private compilation places these in
`.rgds_payload_inline`, while ROM-free builds reserve the reviewed storage. The three donor audio table sources stay untouched
and are excluded from the game census. `port/native_{samplebank,sequence,soundfont}_table.c`
provide the writable LP64 tables using generated offsets and the game headers. `port/native_scene.c` owns object bank admission and delegates scene and active room
root validation and linked asset lookup to `port/native_scene_commands.h`. `src/overlays/actors/ovl_player_actor/z_player.c`
delegates aim inversion, putaway cooldown, movement speeds and bottle and
Farore timing to `port/rgds_fix_rules.h`. `port/native_room.c` supplies strong definitions for
room bank sizing, DMA admission and JPEG background rendering. The restored
`z_scene.c` and `z_room.c` use weak definitions; the compiled contract verifies both bindings.
 `src/code/z_sram.c` retains the game serializer;
`port/native_save_session.c` checks the live session and coordinates rollback.
 `src/code/z_message.c` delegates bank fallback,
owl choices and text reveal to `port/native_dialogue.c`.
 `src/code/z_play.c` hands the current game state to
`port/native_play_hud.c` for target health, touch eligibility and equipment.
 `src/audio/internal/load.c` delegates soundfont publication,
preload cancellation and cache ownership to `port/native_soundfont.c`.
 `src/code/z_demo.c` delegates scripted START skips to
`port/native_cutscene.c`, built against the same game headers as the interpreter.
It also owns START-skip eligibility for one-point cutscenes and destination commands.
 `src/code/z_camera.c` uses `port/native_camera.c` for RC2 angle conversion and surface view history (behavior from `4c7f378`).
`src/audio/internal/load.c` delegates sample DMA slot policy, synchronous PI
admission, audio table validation and cache sizing to `port/native_audio.c`.
`port/native_audio.c` also owns AudioCmd scalar/pointer packing, full-ring
rejection and queue payload decoding. Pristine `thread.c` uses a force-included
`native_audio_thread.h`: weak command producers are overridden by the native
strong definitions and receives use the compiler's destination object size.
Known four-byte destinations receive scalar values, pointer-sized destinations
retain the complete message, and unknown sizes fault rather than risking an
overwrite. The native synchronous frame drain faults on missing completions;
the diagnostic counts frame completions already drained in the current task.
The binding depends on compiler object-size inference and must be
validated with the actual target toolchain and the receive fixture.
`port/rgds_tmem.h` owns physical texture storage, validity, bank ordering,
revision tracking, gather, source-row staging and decoder capacity checks; the
renderer supplies only a typed view of the current tile.
`port/rgds_material.h` selects blender, fog, alpha and texture flags across the combiner lookup.
`port/rgds_cc_key.h` decodes 1/2-cycle combiner mux words into the backend key
and reports shader input usage, preserving alpha liveness and TEXEL swaps.
`port/rgds_texture_key.h` owns texture cache identity (mirror spans, wrap masks,
TLUT interpretation and palette slices), CI texel decoding, rectangle/LOD
policy, stride-aware invalidation and upload compaction. `rgds_tmem.h` also
owns upper-bank TLUT replication and its invalidation on nonstandard loads.
`port/rgds_clip.h` owns projected fog, clip outcodes and cloud replay
geometry checks. `port/rgds_mote_trace.h` limits particle diagnostics by
group, tick and line count. The interpreter supplies material state.
The donor DMA shim is unchanged upstream and excluded from the native build.
`port/native_dma.c` compiles with game headers and calls
`port/native_cartridge.c`. The DMA adapter passes SRAM transfers to
`port/native_sram.c`, which owns the image, delayed writes and rollback.
`port/rgds_autosave.c` owns the filesystem lock and durable commits.
The host and ARM64 DMA tests cover that boundary.
HEAD stays at the pin for the
existing structural gates. Edit donor C directly, not historical diffs; use
`python3 tools/native_workspace.py status` to view changes from the baseline.
No automatic export or commit of donor files yet. A future reviewed delta
export must reproduce the exact edited tree, exclude generated/private files,
and maintain provenance. Existing public patch delivery is retained until
that gate is implemented. Reusing a dirty checkout is rejected.

## Module boundaries and invariants

| Domain | Owns | Does not own |
|---|---|---|
| Game / compatibility | N64 game state, shims and ABI | SDL, device identification |
| Runtime | update phase, record lifetime, scheduler, suspend/menu coordination | shader equations |
| Graphics | GBI, RDP state, texture generations, immutable replay, targets | physical input |
| Presentation | stacked display, compose and swap ownership | gameplay timing decisions |
| Platform | identity, device discovery, SDL/evdev and lifecycle primitives | gameplay/UI policy |
| Input | physical events, latch and semantic mapping | draw calls |
| UI | owned snapshots, action requests, panel/menu drawing | scene pointer lifetime |
| Audio | PCM delivery and queue telemetry | graphics |
| Memory/storage | checked 32-bit command addressing, payload, save/config durability | display |

Cyclic ownership is forbidden; game ABI adapter symbols may forward into
module APIs. No copies, new allocations, locks or indirect calls in hot
paths without evidence. Keep per-frame record and texture generation
invariants. Do not widen Gfx/Acmd or change low-memory/link layouts as
part of source-only cleanup.

## First C extraction

`port/platform_identity.c` owns filesystem identity detection and firmware
policy. It is independent of SDL, GLES and game headers. The platform uses
its API, preserving original fallback order and warning behavior. Its reader
boundary allows deterministic host tests without /proc or device hardware.
The first pass deliberately leaves mapping/latch logic in the existing
physical-input helpers. Do not infer board from the shared controller GUID.

## Roadmap

- P0: editable workspace, independent tree parity, host and real ARM64 gates.
- P1: extract device discovery, input event/latch ownership and lifecycle from
  banana_platform.c; introduce a capability snapshot grounded in actual
  probes rather than model-specific gameplay branches.
- P2: split settings validation/persistence/presentation; UI snapshots and
  action interfaces; preserve save and input behavior.
- P3: split loop orchestration/diagnostics and declare record phase ownership;
  preserve frame_clock and canonical obligations.
- P4: separate renderer shader, resource, record/replay, targets and compose
  responsibilities internally. Keep order, texture generations and precision.
- P5: assess explicit address domain and asset/tooling simplification
  independently, only after baseline and ROM-free gates.
- P6: profile CPU/GPU/memory, improve layout or allocations only on evidence.

## Gates

Experimental CI runs the existing host, real donor pixel/reference and
source-only ARM64 audit on this branch, plus source-tree parity and identity
fixtures. It does not publish releases or upload a player ZIP. Preserve
previous regression coverage; never weaken tests merely to pass a refactor.
Device-specific SDL/GLES/firmware behavior still needs physical acceptance.
No new performance claim. Build flags and asset contracts remain pinned.

## P1a: controller ownership

The controller module owns SDL selection, built-in preference and mapping,
latch state, hotkey detection, and pad snapshots. All calls remain on the
original owner thread. It consumes settings through the existing read-only
getter. The platform still owns event timing, F2 evdev and lid lifecycle,
menu arbitration, touch and the game ABI globals. The new fixture exercises
instance isolation, quick taps, remapping, hotkey precedence and reset.
No SDL handle or raw axis sampling remains in banana_platform.c.
The initial P0 host and full ARM64 CI passed at 931b592d8932b2e0554fc2edfbc83caf3ae2a5c0
(run 49358004776); P1a requires a new run and device acceptance.

## P1b: Linux device and lifecycle ownership

F2 discovery, nonblocking evdev delivery, SYN_DROPPED recovery, disconnect
and retry, and physical touchscreen-source resolution now live in
platform_evdev.c. Lifecycle owns the lid descriptor, SIGCONT observation,
BOOTTIME/MONOTONIC delta and pending resume state. It reports state only:
the platform still performs audio/GL restoration and menu arbitration.
Tests use actual nonblocking pipes for event delivery and explicit clock
values, not a claim of handheld validation. No new threads or device probes.
P1a CI was still executing at the start of this extraction.

## P1c: display and presentation ownership

platform_display.c owns SDL window/context, drawable observation, pose
composition, the pending backbuffer token, swap requests and host timing
statistics. Its C interface reports observed stacked geometry (640x960
and 1024x1536 both qualify); it does not infer input capabilities from
resolution. The platform retains the policy for menu/resume/probe and
blocks presentation when ownership changes. The renderer's algorithms,
canonical effects and draw order are unchanged. The existing SDL and
real-donor visual fixtures exercise this path; additional tests check
actual desktop geometry and token cancellation/consumption. Keep context
destruction before controller close and window destruction after it.

## P2a: settings persistence and platform bindings

rgds_settings_store.c owns the stable options file schema, legacy parsing,
preset reconstruction, temporary-file writes, rename and directory sync.
It accepts explicit settings snapshots: no direct access to live state or
render/game callbacks. rgds_settings.c retains model validation, live
state, consumer ordering, menu behavior and the original donor C ABI.
The private model/store contract shares validation and image rules rather
than duplicating them. platform_settings.c owns the platform-specific
consumer registrations and resolution fallback; its panel binding has
process lifetime and uses the existing context-free callback ABI.
The existing save fault injection and all prior fixtures are preserved.
A new fixture exercises storage in isolation and confirms that a save or
load of a snapshot does not change live settings.

## P2b: lower-screen and menu ownership

platform_ui.c owns the CPU panel, settings painter, contact state, fallback
settings plate, input ownership and menu repeat/release gates. It has no
SDL, EGL or GLES dependency and does not perform swaps. The platform feeds
normalized input and geometry, clears the controller latch when the menu
opens, neutralizes axes when UI owns a tick, and uploads borrowed pixels
only when the UI asks. Scene retirement keeps the original donor ABI
entry point and clears the same game pointers/requests. Existing touch,
menu, resume and visual integration fixtures remain; a new deterministic
test covers rejected top-screen touch, fallback ownership and exact
350/90 ms navigation timing. No changes to panel painter algorithms.

## P3a: canonical capture ownership

runtime_capture.c owns the game frame capture request and ordered private
desktop capture queue. The renderer still owns preview resources. The game
loop retains the donor ABI and update/record phase, forwards validated
requests, and performs the same synchronous canonical completion before
presentation. Game-owned RAM captures suppress intermediate poses; desktop
captures require a visible canonical without suppressing intermediates.
The original texture invalidation sequence is preserved. A host fixture
checks rejection outside update assembly, alignment, duplicate requests,
one-time consumption, failure ordering, preview completion and queue
boundaries. No changes to the frame clock, renderer, or scheduling policy.

## P3b/c: mixer service and telemetry

runtime_audio.c owns the synchronous pump schedule and counters. The loop
retains update exclusion, ownership checks, clock wait and error policy.
Resume rebases only due time and the last-pump anchor; reporting counters
are retained. A deterministic fixture verifies queue observation, mixer
and diagnostic ordering, the exact existing schedule functions, stalls and
resume behavior. No new threads, reads or changes to audio timing policy.

runtime_telemetry.c owns the report-window baselines, sensor deduplication,
100-update report emission and the existing reporting-only resets. It
receives clock and audio state by pointer, with no frame-clock copies.
All legacy log tags, fields, denominators and cadence are retained.
The scheduler still owns mode changes, the 20 Hz update boundary and
canonical presentation. CI must verify the full ARM64 link and regression
suite. Physical equivalence and timing changes are not yet established.

## P4a: shader source generation

rgds_shader_source.c is a context-free CPU module for GLSL source
construction. It owns the vertex source, fragment emitter, CC9 range
analysis, fog/dither/sample emission and late texture mask. Shared
quantization predicates remain inline in the private header to keep
hot-path behavior. The GLES backend retains shader compilation, program
cache, uniforms, resource lifetimes, replay and sticky error ownership.
The full extracted GLSL string literal sequence is unchanged. CI compiles
the frozen pre-extraction generator (0330e221fa0593c9c4409f3602e3d77121cb3ae8) as an independent
host oracle and compares the actual output bytes, vertex source, bounded
buffer failure and late texture mask across 4096 deterministic full
cases and 512 short-buffer cases in both candidate and reference modes
under UBSan. Existing 48 stacked image comparisons and real donor
GBI/GL regressions are still mandatory. This is a source extraction,
not a new shader algorithm or a performance claim.

## P4b: texture resource ownership

rgds_texture_resources.c owns the context's cache slots, physical
samplers, effective per-tile selection, pinned generations, retired
objects and bounded opt-in pool. The GLES backend retains record phase,
shader liveness, draw ordering, target state and sticky error policy.
Batch snapshots retain the original GLuint and sampler attributes;
replacement uploads publish only after the existing GLES check.
No GL dispatch copies or extra allocations are introduced. Inline
sampler binding and wrap classification remain in the hot replay path.
The experimental pool remains off by default. Resume still drains
retired storage, abort/close release outstanding generations, and close
preserves sampler/record/slot deletion ordering. The immutable policy
gate follows the relocated pool owner without changing its default.
A mocked GLES fixture exercises allocation, upload/subimage,
generation pinning, failure cleanup, default retirement, exact-size
reuse, capacity rejection and balanced teardown. Existing real GLES
and donor visual tests remain unchanged. No new performance claim.

## P4c.1: immutable record ownership

rgds_replay_record.c owns the bounded vertex/batch arrays, adjacent
coalescing, conservative skip classification, input-batch census,
logo/preview boundaries, one-time vertex layout and buffer upload.
Shader program slot identity and shared register equality are private
C contracts; the existing 80-byte vertex layout and source strides
(13 canonical floats, eight alternate floats) are unchanged.
The renderer still resolves live programs, validates textures and pins
the actual generation, then records the batch. Canonical retirement
happens before texture retirement and record reset; the backend checks
GL before sealing and retains all draw, lazy canonical and preview
completion policy. No reordered draws, new thread, extra per-vertex
copy, or per-pose vertex upload. A host fixture checks raw attribute
bytes, adjacency, texture generation, logo/preview boundaries, empty
scissor, reuse of allocated buffers, one-time VAO setup and seal/close.
Full optimized/reference and real donor visual regressions still apply.
The actual per-pass GLES replay remains in the backend for the next
extraction; this is not a complete replay-execution rewrite.

## P4c.2: ordered replay state

rgds_replay_state.c owns actual per-batch uniform and GL-state updates,
including the per-pass cache indexed by stable program slots, actual
texture unit bindings, viewport/scissor edge scaling and depth/blend
transitions. rgds_draw_state.h shares the exact immediate/replay scalar,
decal, blend and uniform rules. The backend still selects probe variants
and targets, performs audit and submits the geometry in the existing
order. The replay context borrows existing owners; no copied record,
texture array, GL dispatch or dynamic allocation. Existing scope reset
boundaries and state-call accounting are unchanged. A mock dispatch
checks A/B/A program revisits, inactive sampler continuity, wrap-only
updates, scaling, dither and explicit cache invalidation at a new pass.
Optimized/reference image and real-donor regressions plus ARM64 remain
mandatory. Multi-pass canonical/preview execution remains with the
backend until target ownership is separated.

## P4d.1: stacked compositor and lower image publication

rgds_compositor.c owns lower RGBA storage, its successful-upload CPU
shadow, row-range dirty detection, fullscreen programs/VAO, filter/dim
selection and stacked layout submission. The renderer borrows the
fullscreen VAO for depth conversion and supplies the upper texture;
depth program and canonical/preview/upper targets remain with the
backend. Shader source strings, compile/link order, init and teardown
ordering, color-mask checks, overlay placement, state accounting and
the caller's final restore/check remain unchanged. The compositor never
swaps, requests readbacks or owns the canonical frame. No new GPU
allocation or extra CPU image copy; existing shadow storage moves
intact. The mock fixture tests dirty row span, unchanged fast path,
failed-upload recovery, resume invalidation, 640x960 and 1024x1536
layout, effects/plain/overlay paths and mandatory clear for letterbox
or partial channel mask. The ARM64 policy gate still checks the exact
opt-in override, now against the relocated compositor field. Existing
real GLES/GBI regression and ROM-free gates remain mandatory.

## P4d.2: render target ownership

rgds_render_targets.c owns canonical color/D24, depth conversion
storage and program, the three prepared upper presets, equipment
preview resources, DEC color-only aliases and the upper presentation
image reference. The renderer remains responsible for record
lifetime, canonical force/lazy policy, borrowed game capture requests
and pass sequencing. Target preparation still saves both FBO
bindings, unit-zero texture and active texture, allocates a private
candidate and publishes only after successful allocation/restoration.
Resource retirement preserves the existing ordering; aliases are
destroyed before their borrowed images. Shared inline dispatch helpers
preserve FBO/readback counters in the target owner and renderer.
Tests exercise zero-name and incomplete-FBO rollback, selection
without publication, stable aliases, explicit depth discard policy,
split binding restoration and balanced teardown. No change to shader
equations, target sizes, GPU allocations, or replay order. No physical
validation/performance claim. The policy gate still checks the exact
keep-upper-depth override, now on the target owner.

## P5a: native memory arena

native_arena.c owns first-fit block layout, 16-byte alignment,
splitting/coalescing, reallocation and statistics over supplied storage.
native_lowmem.c owns the original 64 MiB low-address mmap reservation
and donor-facing PortRgds_Low* ABI. On repacked builds it injects the
existing texture provenance/cache invalidation and copy tracking hooks.
Retirement precedes reuse; copy provenance is tracked before memcpy,
then the original block retires. The arena core has no GL, SDL, mapping,
or donor asset dependency. The LP64 header remains 32 bytes and original
split/merge rules are preserved. New initialization validation protects
the internal borrowed-storage boundary, not a new game address model.
A UBSan host fixture covers deterministic hook order, failed growth,
coalescing, invalid pointers, zero-size ABI semantics and 12,000 mixed
operations with content/non-overlap checks. Existing QEMU low-address
and repacked ABI/shim tests link the new core; fixed mapping window,
donor Gfx/Acmd ABI, ROM-free link layout and assets remain unchanged.

## P5b: VROM lookup and texture provenance

native_vrom_lookup.c owns the pure binary interval lookup and paired
generated-row identity checks. The donor-facing native_vrom.c adapter
owns the linked tables and preserves the exact public result convention:
1 copied, 0 entirely unclaimed, -1 rejected (raw fallback forbidden).
The exact-file lookup shares the same resolver and retains the
changed-layout restriction. A successful DMA still tracks texture
provenance before the same memcpy. native_texture_order.c owns only
the static and dynamic u32 interval inventory, independently of VROM
or the arena; the original implementation body is unchanged except
for its explicit string.h dependency. No assets or address layouts
are replaced. The generated map object keeps its existing filename;
the core is named native_vrom_lookup to avoid an object collision.
A UBSan fixture compares 44,880 synthetic lookups with an independent
linear oracle, including retired precedence, adjacency, crossings,
changed-layout reads, table mismatch and overflow. The existing QEMU
texture-range oracle now links the provenance owner alone, without
dummy VROM tables. All ARM64/real-donor/ROM-free build consumers are
updated. Physical equivalence remains unverified.

## P5c: external asset boot, staging and trust

native_external_boot.c owns only the linker-provided trust and overlay
sections, page-size checks, trusted range assembly and boot diagnostics.
native_external_file.c owns the existing regular-file admission, ENOENT
fallback, bounded private staging and exact EOF read. native_external_auth.c
owns the existing SHA-256 and portable manifest/pointer provenance
verification; it does not access game memory or a filesystem. The existing
native_external_load.c remains the sole writer of game ranges, using
the trusted linker table only after all validation and authentication.
The assembly trust record and overlay table definitions are byte-for-byte
unchanged. No changes to v1/v2 format, authentication equations, pointer
window, limits, restore ordering or packaging policy. The verifier rejects
missing input pointers at its new explicit API boundary. New CI runs an
independent hashlib oracle over 267 lengths (including SHA padding
boundaries) and 801 rejected digest mutations, plus the existing host
portable-auth, overlay and package integration fixtures. The existing
ARM64 boot/diagnostic fixtures link the split modules; historical overlay
diagnostics retain compatibility with a monolithic runtime source tree.
No physical test or performance claim.

## P6a: evidence before changing data layout

The modularization is not itself a speedup. P6 begins with an independent
workload report over actual telemetry, rather than promoting a CPU/GPU
optimization on the basis of line counts. tools/p6_workload_report.py
reuses the validated session windows and checks target/material partitions,
texture upload totals and nested dual-sampler census. Missing families
remain null, no resolution is inferred from the end-of-window rate, and
owner/mixed windows are separate. CI retains its JSON alongside existing
visual evidence. The pinned real issue-5 log
(evidence/oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log) gives 34 complete
windows / 3,400 updates on source 7db4f8c:

| Workload counter | Total |
| --- | ---: |
| Geometry draws | 935,255 |
| Submitted triangles | 12,640,920 |
| Blended draws | 362,161 |
| Shader-discard draws | 324,416 |
| Donor texture uploads / bytes | 3,538 / 7,068,480 |
| Dual-sampler input batches | 34,580 |
| Equal generation and effective sampler batches | 3,443 |
| Also equal UV bits | 0 |

The historical log predates the alpha-pass census and lacks explicit mode
resolution markers. It cannot establish the alpha-pass opportunity or
support a per-resolution matched comparison. Same-sample elimination is
not a good first candidate in this trace. Previous physical evidence
shows resolution-dependent fragment pressure; draw counts are not fragment
invocations or GPU time. No default renderer change is made until a
candidate has a bounded equivalence test and suitable evidence. Priorities:
first retain exact replay/texture work accounting and verify P5; next
measure redundant data movement and phase-specific costs using isolated
CPU/GLES fixtures, then select at most one reversible optimization and
compare against the reference. Do not change 20 Hz logic, target cadence,
canonical obligations, GL precision, asset ABI, or public release policy.

CI repair: the newly enabled overlay host fixture requires the materialized
donor argument and must run after the workspace parity step. The packaging
fixture needs the cross compiler, now explicitly installed in the host job.
SHA-256 and portable-auth tests passed in run 49368685663 before its
overlay argument failure. This repair retains all gates.

## P6b.1: isolated vertex packing experiment (default unchanged)

rgds_replay_vertices.h is the CPU-only owner of the 80-byte ReplayVertex
layout and donor stride conversion. Reference retains the original
copy-and-UV-census loop. RGDS_P6_VERTEX_PACK=1 selects a candidate that
branches once for ineligible batches and switches to a straight copy
tail after the first unequal UV pair. It copies exactly the same bytes,
including arbitrary float bit patterns, with no arithmetic or changes to
the upload, ordering, aliasing requirements, interpolation or census.
The compile-time default remains 0. Both kernels are compared over
1,392 deterministic raw-byte cases per selected configuration, including
float-aligned inputs at varied offsets, 0..3072 vertices, early/middle/
late mismatches, equal pairs and guard bytes. CI checks UBSan host,
baseline ARMv8-A execution in QEMU (functional only), 48 complete
stacked RGBA comparisons, canonical RGBA/D24 and real donor visual
parity with only this switch changed. No test binary is distributed.

A separate alternating-order seven-repeat median microbenchmark records
28 size/eligibility combinations and compiler/host identity as CSV.
Local x86-64 evaluation passed both UBSan builds. Timings were mixed:
3-vertex ineligible candidate/reference ratio ~1.11, 6-vertex ~1.18;
1023-vertex first-mismatch ~0.79. This is synthetic host evidence,
not the target CPU, not a workload-weighted mean and not a reason to
promote the candidate. No default optimization, ARM64 timing result or
FPS gain is claimed. Further work should measure actual batch-size
distribution and preserve the default until matching Cortex-A55 evidence
justifies promotion.

## P6b.2: sealed batch locality census (diagnostic only)

RGDS_P6_BATCH_CENSUS=1, sampled once at GLES open, enables an optional
CPU-only inventory owned by the immutable record module. Default is
off; no per-vertex timing, logging, new GL state, allocation or sorting.
The pending inventory counts input batches by triangle size and by the
existing pack eligibility predicate (ineligible, eligible UV mismatch,
eligible equal UV). At successful seal, the final merged descriptor
array is scanned once for size distribution, contiguous program runs
(including target transitions), target runs, vertex and descriptor
payload bytes. Only sealed records publish; aborted input does not leak
into the next record. The legacy RgdsRenderStats layout and log fields
are unchanged. Runtime prints a versioned delta every existing report
window only when enabled. Resume does not reset the accumulated census.
Bins in triangles: 1, 2, 3-8, 9-32, 33-128, 129-341, 342-87381.
Tools retain absent counters as null, validate size bounds, input/sealed
triangle conservation, run partitions and the 240-byte triangle
payload. They separate count-weighted and triangle-weighted small
batch fractions, eligible fractions and merge ratios.

CI exercises the record lifecycle, all bin boundaries, aborted and
disabled input, parser negative cases and an isolated real-donor
diagnostic-on/off visual comparison. The donor fixture records a
separate census row, not gameplay ticks or target performance.
No promotion of the P6b.1 experimental packing kernel, no replay
sorting, no new memory layout, and no physical improvement claimed.
Use the diagnostic only for measurement: its extra descriptor walk
and counters add CPU work, so do not treat a diagnostic run as a
default-mode benchmark. Program runs are not cache misses or driver
calls, and payload bytes are not memory bus traffic.

## P6c.1: exact alpha-threshold proof and isolated shader lab

rgds_alpha_proof.h owns the existing conservative CC9 constant-lane
analysis, reject proof and three-state pass proof. The record owner
uses the same R.5 examined/pass counters and the same safe-elision
policy. Unknown expressions remain unknown; preview, ordered alpha,
COPY, DEC, depth-only, KEEP and legacy edge tests retain their existing
restrictions. The shader emitter and runtime program selection are
unchanged. No proof is cached across changing constants or frames.

The separate rgds_alpha_pass_lab.h is consumed only by tests: for a
proven pass with explicit LOD, derive flags with ALPHA_THRESHOLD,
ALPHA_CYCLE0 and COVERAGE32 removed. Preserve the combiner key and
every other flag, including alpha replacement, blender, fog and
texture/filter state. Do not generalize a proof to a different batch.
An independent byte oracle checks 262,144 threshold/coverage cases
and 3,328 direct-source cases under UBSan and ARMv8-A QEMU. An
isolated Mesa GLES fixture renders ten proven cases under the original
and experimental flags, two resolutions, all three poses, and later
state-sensitive geometry. It requires actual discard/uniform removal
from the generated source, 60 byte-identical stacked RGBA pairs and
20 canonical RGBA/D24 pairs. Frozen default shader source parity and
all existing donor gates remain mandatory.

This is a lab qualification step, not a new in-game optimization.
The historical issue-5 capture predates the alpha-pass counters,
so frequency, Mali early-depth benefit and shader creation/cache costs
remain unmeasured. Do not install a live variant until physical
opportunity evidence and bounded optional program-cache admission
justify it; never change preview/canonical/diagnostic policy to obtain
a faster benchmark. No change to defaults, no FPS claim.

## P6c.2: pure CC9 analysis and material source identity

rgds_cc9_analysis.h owns the existing signed-nine-bit ranges, product
collapse and live-source analysis. The specialized GLSL emitter uses
the same rules and the alpha proof retains its narrower, syntactic
subset. The default emitted source and existing late texture masks
must remain byte-identical to the frozen pre-extraction baseline.
No new per-draw analysis or runtime cache behavior is introduced.

The laboratory rgds_material_key_lab.h identifies redundant A/B/C
operands in lanes where the actual emitter emits only D. Normalize
only those operand nibbles, keeping D, all flags, the original lane
ranges, both cycles and late texture masks. The candidate is not
installed as a donor or renderer key. Reference/legacy paths are
identity mappings. The source-pair fixture exhausts all 4,096 A/B/C
triples in each of four lanes with varied D, other lanes and flags,
plus 8,192 deterministic whole keys and focused cycle-range cases.
Both optimized/reference builds use UBSan; ARMv8-A QEMU checks the
same optimized fixture. Exact source and mask equality and idempotence
are mandatory, rather than assuming algebraic simplification is safe.

tools/p6_material_audit.py compares the probe's emitted source bytes
to the actual Mesa donor dump, then groups only identical flags and
normalized keys. It rejects source or linked sampler/uniform
mismatches and reports the number of potentially redundant programs,
plus the broader exact-source/same-flags upper bound. No shaders
are removed from the live pool. A zero-opportunity result is valid.
This tests source identity and fixture prevalence only, not Mali
instruction counts, shader creation cost, scene coverage or FPS.
Consider any future cache aliasing only after real workload evidence,
separate bounded-capacity and donor identity design, and full A/B.

P6c.1 CI repair (run 49371734918): the alpha-pass laboratory used a
canonical-ready debug capture API on intermediate poses. It correctly
refused the capture. Read the actual default framebuffer directly as
in the existing P2.4 fixture and check GL error after each read;
retain every full-image comparison and final canonical RGBA/D24 check.
No runtime renderer, lazy canonical or test acceptance policy changes.

## P6c.3: explicit shader pool ownership and bounded admission

rgds_shader_pool.h owns the existing stable 1,024-program array, exact
96-bit index, lookup accounting, mandatory admission, optional 75%
watermark, positive derived-slot classification and linked-program
retirement. The backend retains compile/link, uniform initialization,
GL binding, sticky error, timing, audit, and the same caller-side
variant fallback. No added search, GL call, allocation or source
normalization on the normal lookup path. The full key is never replaced
with a source-equivalent key: donor identity, replay uniform history and
texture flags remain authoritative. No live aliasing or alpha-pass
variant promotion; the laboratory audit is a prerequisite, not a
production policy. The pure pool fixture exercises forced hash
collision, distinct flag identities, stable addresses, optional reserve,
all 1,024 slots, failed admission, exact retirement order and reuse
after context close. Run under both index and linear-reference policies
on UBSan host and ARMv8-A QEMU. Existing visual, source parity and ARM64
package gates remain mandatory. No physical latency or FPS claim.

## P7a: enforce the module boundaries

The target owner previously included draw-state rules, which in turn
included the entire replay recorder. Extract the UpperTarget descriptor
to rgds_target_types.h and the exact effective alpha/fog register helpers
to rgds_register_state.h. Draw state now uses only the small shared
contracts; replay state explicitly borrows the record, while render
targets need only the GLES ABI and target descriptor. Function bodies,
layouts, shader flags, pass ordering and resource lifetimes are unchanged.

tools/native_architecture_gate.py inventories literal includes of
top-level port and checked-in contract sources, including inactive
preprocessor branches, then enforces transitive allowed dependencies for
19 extracted owner families. CPU-only leaves reject OS/SDL/GLES headers;
the shader and target families cannot import recorder/orchestration
ownership. Production cannot include experimental lab headers or other
implementation files. Audited roots reject include cycles. A separate
fixture verifies the real graph and rejects eight mutations; CI exports
the graph as a JSON evidence artifact. This is a source-level boundary
check, not a full C compiler dependency graph or proof of runtime
ownership. Donor/generated headers and macro-generated includes are
outside its scope. Changes to a boundary require a deliberate reviewed
policy change rather than silently accumulating includes.

P7 follow-up: inventory public donor ABI and explicit build consumers;
retain all existing parity/ROM-free gates and physical acceptance as a
separate requirement. No merge, new release, default optimization or
performance claim.

## P7b: build inventory and actual donor ABI witness

The source inventory is checked through Make's actual host/native
manifest targets rather than regex-matching variable assignments.
All 44 port C translation units are accounted for: 25 in the host
module archive, 40 in the base native build and four additional
repacked-asset units. The source-only and planned native lists must
agree. Explicitly account for native-only adapters; reject missing,
duplicate, unexpected or overlapping source/object entries.
An ARM64 witness compiles separately with the fixture declarations
and actual patched donor headers, checks every renderer/window
callback type and compares sizes, alignments, member offsets and
widths of six shared structures, mux constants and all nibble
positions. QEMU executes both witnesses; this does not replace the
existing Gfx/Acmd, pointer relocation or game ABI fixtures.

After the actual BananaOS SDK source-only build, the build contract
checks the compiled manifest, all 44 port objects' ELF machine/type
and dependency records, the generated version dependency, actual
donor API headers (never fixture headers), and the selected linked
donor bridge. The callback tables must retain their 160/64-byte
LP64 extents; bridge functions and build-identity objects must be
defined with expected symbol kinds. The report contains structural
counts and symbol names only, no addresses, binary, payload or local
paths. CI uploads only JSON and text witnesses, not a player or any
assets. Mutation fixtures exercise inventory, dependency and linked
symbol failures. This is a selected interface/build audit, not a
complete ABI signature or hardware equivalence proof. No change to
compiler flags, donor tree, runtime algorithms or release policy.

## P7c: maintainer closure and reviewed donor edits

The [maintainer guide](native-monolith-guide.md) records the definitive
ownership map, contribution workflow, reuse boundaries for the other
RG DS ports and a minimal physical smoke acceptance checklist.
The local reviewed-delta exporter closes the previously documented P0
workflow gap for modifications to existing tracked donor C/header
files. It requires an exact explicit path inventory, excludes
generated/private and binary inputs, refuses staged/untracked edits
and validates the resulting tree through two independent temporary
Git indices. Its output is ignored and private; it never mutates the
donor checkout/index, publishes a patch or changes the historical
series. New/deleted files and public incorporation remain deliberate
review operations, not automatic export. Synthetic negative controls
and exact tree replay run in CI without the actual donor.

The existing candidate policy gate now explicitly protects P6
reference vertex packing and diagnostic-only batch census defaults;
negative fixtures reject accidental activation in source, build or
launcher. The final structural ARM64 artifact also retains the
workspace receipt and the existing exact-identity candidate manifest,
not the ZIP, executable or assets.

Architecture implementation scope is closed with P7c, subject to
exact-commit CI. Physical acceptance, an optional matched performance
run, and an expressly authorized merge/release remain separate.
There is no requirement to invent another optimization or to move
the other ports into a shared library before closing this branch.

### Final acceptance coverage (no new architecture phase)

The exact P7c commit 0e198ab10e59d67704ee415245440a3d7df8b45a
passed both experimental jobs (run 49375666055): 115 files, 175 local
include edges, 33 policy roots, 742 code objects, 45 native dependency
records, 44 linked bridge functions, two ABI tables and sealed candidate
identity. The earlier legacy integration workflow also contains actual
AArch64 donor shim/game/audio tests and synthetic loader/link/VROM/arena
fixtures that were not all invoked by the monolith workflow. Run those
existing scripts in a parallel native-donor-abi job on every exact
experimental commit. This is a coverage closure, not a new algorithm,
ABI change, additional architecture phase or physical game validation.
No assets, ROMs, compiled files or new player archive are uploaded by
this job; no test is removed or relaxed. Require all three jobs green
before calling the automated acceptance complete.

## P0 closure update (2026-12-21)

After consolidating the donor overrides onto `experimental/native-monolith`,
`native-base.diff` contains exactly **17 minimal-delta files** (down from 20 at
`02882a4` and 109 historically):

- **Batch 1 (`f432a74` / `17435e4`, 20 -> 17 files, 3/3 CI green on run `50847383175`):**
  - Removed `src/code/z_camera.c` (20 hunks) via `port/native_camera_{normal1,unique1,drift,surface_bind}.c`, `native_camera_bind.h`, and `camera-table-types.h`.
  - Removed `src/overlays/actors/ovl_En_Encount1/z_en_encount1.c` (2 hunks) via `port/native_water_spawn.{c,h}` and `tools/test-water-terra.sh`.
  - Removed `src/code/z_map_exp.c` (14 hunks) via `port/native_map_upper_bind.{c,h}`.
- **Batch 2 (7 additional logical sites removed with zero donor duplication):**
  - `src/code/z_player_lib.c` (2 `__3DS__` guards via `DONOR_PATH_SRCS`).
  - `src/code/z_message.c` (`Message_FindMessageJPN`, `Message_FindMessageNES`, `Message_FindCreditsMessage` weak/strong wrappers delegating to `rgds_dialogue_lookup()`).
  - `src/code/z_play.c` (`Play_LoadFile` weak/strong wrapper in `port/native_play_load.c`).
  - `src/overlays/misc/ovl_kaleido_scope/z_kaleido_scope.c` (site #1 `KaleidoScope_ProcessPlayerPreRender` via `port/native_kaleido_preview_bind.h` + `port/native_kaleido_preview_adapter.c` + `port/native_kaleido.c`; `z_kaleido_equipment.c:689` untouched).

### Remaining 17 minimal-delta files in `native-base.diff`

| File | Reason retained |
|---|---|
| `include/scene.h` | Struct layout / alignment changes cannot use `#include_next` without duplicating 581 donor lines. |
| `include/ultra64/gbi.h` | Core GBI macro definitions shared across donor and port rendering. |
| `port/src/audio_microcode.c` | Audio ABI/microcode glue required by target build. |
| `port/src/gfx/gfx_pc.c` | Renderer integration delta (`+657/-173`). |
| `src/audio/internal/heap.c` | Held separately in `stash@{0}` (`wip-heap-water-before-batch1-20261221`). |
| `src/audio/internal/load.c` | NO-GO: `SampleBankRelocInfo` is file-private and elimination requires ~35.7% donor duplication. |
| `src/audio/internal/synthesis.c` | Minimal 1-line delta. |
| `src/code/z_actor.c` | Mid-function hooks without clean link seams. |
| `src/code/z_demo.c` | Mid-function cutscene hook without a clean link seam. |
| `src/code/z_message.c` | 13 remaining mid-function hooks inside large message routines. |
| `src/code/z_parameter.c` | Mid-function HUD/interface hooks without clean link seams. |
| `src/code/z_play.c` | 7 remaining mid-function hooks inside `Play_Draw` / `Play_SpawnScene` / `Play_Destroy`. |
| `src/code/z_player_lib.c` | 4 remaining hooks (sleeping eyes, hookshot/bow reticles, preview request). |
| `src/overlays/actors/ovl_Object_Kankyo/z_object_kankyo.c` | Mid-function environment hook. |
| `src/overlays/actors/ovl_Object_Kankyo/z_object_kankyo.h` | Companion declaration for `z_object_kankyo.c`. |
| `src/overlays/actors/ovl_player_actor/z_player.c` | Mid-function player hooks (vine fall, two-handed idle, etc.). |
| `src/overlays/misc/ovl_kaleido_scope/z_kaleido_scope.c` | Sites #2–#8 (mid-function pause/save/L-R color hooks without safe seams). |

### Provenance note

The following `port/` modules contain donor-derived code adapted from the pinned
donor commit `2e5f586466b95fd64eb82914a1fc5e83e3de3f94` and should be reviewed
before any external redistribution:

- `port/native_camera_normal1.c`, `port/native_camera_unique1.c`
- `port/native_map_upper_bind.c` (adapted from `src/code/z_map_exp.c:416-652`)
- `port/native_water_spawn.c` (copies `EnEncount1_SpawnStalchildOrWolfos`, required by `tools/test-water-terra.sh` negative controls against temporary `depthInWater` negation)

Physical RG DS Plus device validation remains separate and pending.

### 2026-12-21 provenance review of `f432a74`

The donor remains pinned at `2e5f586466b95fd64eb82914a1fc5e83e3de3f94`.
Review of that pin found no general authorization for redistribution:
the donor's [permanent pinned `THIRD_PARTY_NOTICES.md`](https://github.com/Andresac90/OOT-64-3DS-Port/blob/2e5f586466b95fd64eb82914a1fc5e83e3de3f94/THIRD_PARTY_NOTICES.md)
and this repository's [local notices](../../THIRD_PARTY_NOTICES.md) identify
the unresolved terms. The `f432a74` extraction moves code; it does not grant
rights. In particular, none of the following functions is cleared for
redistribution:

| Complete donor-derived function | Local implementation | Evidence in this tree |
|---|---|---|
| `Camera_Normal1` | `port/native_camera_normal1.c` | `port/native_camera_bind.h`; batch-1 entry in the ledger above |
| `Camera_Unique1` | `port/native_camera_unique1.c` | `port/native_camera_bind.h`; batch-1 entry in the ledger above |
| `Minimap_Draw` | `port/native_map_upper_bind.c` | `port/native_map_upper_bind.h` and `tools/native_build_contract.py` symbol-binding checks |
| `EnEncount1_SpawnStalchildOrWolfos` | `port/native_water_spawn.c` | `port/native_water_spawn.h`, `tests/native-water-spawn.c`, and `tools/test-water-terra.sh` |

Attribution and notices are insufficient to establish permission. The
preferred future direction is to replace these complete-function copies with
the smallest feasible deltas, starting with water, then map, then cameras;
this is a recommendation, not an implementation or rights determination.
Minimal patches do not by themselves resolve copyright or redistribution
rights.

Any future implementation change is separate from this review decision. It
must repeat source/tree parity, the full applicable CI gates, delta sealing,
and physical validation of the newly produced artifact before acceptance.
The current ledger of 17 files and the CI result for `b9e949f` remain the
baseline; this review does not change either.
