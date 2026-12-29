# Validation and release gate

## Current decision

Development is consolidated on perf/p2-gpu. See
[the release audit](RELEASE-AUDIT.md) for exact build identity, current
technical acceptance, remaining physical checks and distribution limits.
The earlier da9d639 baseline and subsequent P2 physical logs establish
bounded playability, not certification of a later ELF.

The public ARM64 source-only workflow passed for 8d0b12e with all host
and donor gates and the independent ROM-free ZIP audit. The final small
menu/distribution alignment must pass its own source-matched build.
Physical approval and redistribution review remain separate. Do not open
another performance roadmap without a new reproducible regression.

## Historical fixture and bring-up results

The remaining sections preserve the evidence and proposed gates at their
original development stages. “Not run” or “not implemented” in these older
sections is not the current project status. For current gates use the table
above.

### Initial fixtures actually executed

Linux x86-64; Mesa llvmpipe, EGL offscreen GLES context; SDL2 runtime and
SDL dummy audio. C fixtures compiled with C11, `-Wall -Wextra -Werror`.
The current automated regressions use no game ROM, QEMU or RG DS.
Earlier physical issue #1 runs used a private linked ELF, as documented below;
these are distinct evidence levels.

- GLES: 320x240 target, two-cycle combiner, fog, three-point filter triangle
  halves, depth ordering, alpha cutout, separate composition pixels. Three
  distinct matrix poses of resident geometry. Indexed 16-byte raw vertex
  palette poses, signed-normal lighting and no second geometry upload.
- Panel: synthetic data through the real donor interface layout; swizzled
  icon/map changes, top-touch rejection, physical input independence,
  C button requests, ocarina/boots requests, inventory/map/equipment edges,
  cutscene gate. These are request tests, not in-game action tests.
- Scheduler: synthetic timestamps and draw callbacks, 20 logic updates,
  20 canonical draws, 40 interpolated draws, 60 accepted swap requests in a
  simulated second; rejection/late-pose accounting. This is not a 60 FPS
  measurement. Synthetic p95/p99 do not describe performance on hardware.
- SDL: offscreen GLES creation, touch events enqueued through SDL, donor pad
  interface, swap requests, PCM16 stereo at 32 kHz with dummy queue/drain.
- Tool fixtures: synthetic ELF headers, rooted symlink handling, reject ROM
  1.1 and invalid 1.0. No local real US 1.0 checksum verified.

### Original bring-up gate (historical)

| Gate | Status |
|---|---|
| Pinned donor source and numbered patch integration | CI applies patches and compiles real interpreter; ROM-free census, not full link |
| Private AArch64 ELF and USA 1.0 boot | Earlier private ELF reached logo/Play_Init; current patch stack not relinked or run |
| Donor matrix/skinned vertex interpolation | Integrated, synthetic real-GBI pixel tests pass; gameplay camera/animation unverified |
| Pause/preview, S2DEX, mirror/clamp and lens | Real interpreter synthetic pixel tests pass, not actual ROM scenes |
| Dungeon floor selector | ROM-free panel request/pixel tests pass; actual Map_ExportFloors and physical touch unverified |
| Title -> save selection -> Link's house -> Kokiri | Not run |
| Physical controls, lower-panel touch actions, inventory/ocarina/boots/map | Not run |
| Area transition, audible ALSA output, return to menu | Not run |
| Shadows, fog and dirt paths vs matching reference | Not run |
| Both physical displays and scanout timing | Not run |
| Kokiri distinct draw timings and physical p95/p99 with both screens | No measurement |
| Separate Ports launcher and save isolation in real install | Not implemented |

The test fixture binaries are not distribution products. No `Ports` entry
or installable ZIP should be emitted at this stage. A later release must
state actual game logic updates, canonical and interpolated draws, missed
poses, accepted swaps, and (only when directly measured) physical flips.

## Environment limitations

The GitHub connection allowed upstream source inspection and edits in existing
repositories, but supplied no repository-creation or fork operation. The
upstream is read-only. Direct GitHub network access in the local build
container failed. A full donor checkout could not be obtained, so commits
are in an independent local development repository rather than a donor fork.
The current agent does not have the user's private ROM, SDK, or device
connection. GitHub Actions does check out the pinned donor and cross-compile
ROM-free AArch64 units. Earlier user-side native links and physical logs do
not prove the newer HEAD. Neither the old port nor the user's saves were changed.

## Physical issue #1: diagnostic display and input

The new development binary accepts `--panel-probe` without ROM, assets or
save access. It uses the same SDL GBM and GLES compositor as the game.
Upper expected colors, read as a physical screen (top row then bottom):
red / green, blue / yellow. Lower: cyan / magenta, orange / violet.
Touch lower corners: a white cross follows the contact and the log records
normalized and logical coordinates. The short test exits automatically.
A correct pattern does not establish real game texture/matrix orientation.

The layout and touch functions live in the first-party module
`port/panel_frame.c`/`port/panel_frame.h`, derived from the owner's Dobra
core source at 8dc8194643809ca30d0c62781a1e51421e5b89cc. No external
checkout, submodule or generated file from another repository is needed.
Behaviour is unchanged; the unused Dobra presentation-backend API was
dropped, as noted in `THIRD_PARTY_NOTICES.md`. The game retains
its GLES shader and 20 Hz/60 Hz split scheduling. No whole-screen flip is guessed: BananaOS v0.6.0
BP_GBM_Present uses top-left source offsets and BP_MapTouch already maps
the lower sensor into the stacked window. The normal pre-game lower panel
now visibly reports that it is waiting for gameplay.

Normal launch: preserve stderr and actual process exit code. The main
and graph transition logs are enabled, and fatal signals record signal,
PC, LR, SP, fault address, stage and logic tick via an alternate stack.
Stage codes are in port/native_diag.h. Decode PC/LR in the private,
unstripped AArch64 ELF with addr2line -f -C -e <elf> <pc> <lr>.
Shared-library addresses instead need matching library/map information.
The handler does not capture SIGKILL, OOM-killer or launcher-forced exits;
for such exits capture kernel logs and launcher status. No gameplay or
physical display correctness is claimed by these diagnostics.

### Issue #1: exit 133 after console logo

4d78df2 reached the logo destructor, then SIGTRAP. The native RAM pointer guard rejects `OS_K1_TO_PHYSICAL(0xA8000000)`, used by Sram_InitSram and subsequent SRAM callers. Patch 0025 separates the original PI SRAM device address (0x08000000) from native RAM addresses at every SRAM call; pointer checks remain strict. The diagnostic now captures SIGTRAP, including AArch64 BRK, and traces destructor and SRAM entry/exit. A ROM-free fixture uses the actual SRAM initializer, PI and file backend, and two separate processes to test persistence in an isolated temporary directory. The physical next gamestate, visual orientation, gameplay save behavior and touch still need validation.

### Retest 4f7fb16: message loading after console logo

The physical log confirms SRAM and enters Play_Init before VROM rejection.
Font_LoadOrderedFont calculated a ROM offset by subtracting a fixed N64
VMA from a real native pointer. Use exact native group symbol bounds
from the verified private plan for ordered font and NTSC JPN/NES/staff
messages; do not weaken partial VROM rejection. JPN words are converted
BE to native; all copies require exact symbol spans and terminal commands.
The message arrays, VROM map and existing asset plan remain unchanged.
Play_Init logging is enabled. Physical scene rendering remains unproven.

### Native texture order and visual gate
The donor's little-endian texture/TLUT conversion used to be gated by __3DS__. Native Linux now restores ^7 and the donor's exact u32 exceptions (^3), including DMA copies and overlapping overwrites. The GLES fixture exercises real asymmetric GBI textures, direct and mapped, and captures the actual two-panel default framebuffer in canonical and three replay poses. Captures use synthetic assets; they do not establish physical GBM scanout or game-level visual correctness. No whole-screen flip is applied without evidence.

The AArch64 font regression links the actual NTSC Font_LoadOrderedFont, donor kanji lookup and DMA shim. It verifies exact byte spans, UTF-independent Shift-JIS word order, two real mapped glyph reads, and preservation of the next glyph slot. The fixture uses synthetic text and glyph bytes, not a private game image.


### BananaOS 0.6.0 Ports launcher disables the lower backlight

The firmware's [run-port](https://github.com/JorreFog/BananaLinux/blob/v0.6.0/system/rootfs/usr/libexec/banana/run-port) calls
[one_panel_dark top](https://github.com/JorreFog/BananaLinux/blob/v0.6.0/system/rootfs/usr/libexec/banana/one-panel)
before starting the port. That writes 4 to the other panel's bl_power and
records its path in /run/banana/panel-off. The daemon uses the same marker
to keep the panel dark after lid/wake transitions. SDL stacked rendering
alone cannot cancel that policy. The GBA DS launcher uses the same firmware
contract to release it.

After the actual stacked SDL/GLES context opens, native OoT now validates
the marker, opens the named backlight power node, removes the marker and
writes 0 once. It does not change brightness, poll or force power after
suspend, alter DRM layout or modify firmware. A ROM-free regression checks
the marker contract in an isolated directory. Physical lower-panel light,
scanout and touch remain to be verified; the fixture does not prove them.

### BananaOS after v0.7.0 records the dark panel's connector on a second marker line

The released v0.7.0 still writes one line. [Commit dae0cb4a](https://github.com/Bananalinux/BananaLinux/commit/dae0cb4ae5a1471942c67f4e5d37a5c572876789) (after v0.7.0) introduced the newer [run-port](https://github.com/Bananalinux/BananaLinux/blob/5aa0e8de76a5afe277c18066c4ad91fe4052bee5/system/rootfs/usr/libexec/banana/run-port)
launches every port with [one_panel_dark top follow](https://github.com/Bananalinux/BananaLinux/blob/5aa0e8de76a5afe277c18066c4ad91fe4052bee5/system/rootfs/usr/libexec/banana/one-panel),
so panel-off gains a second line: the dark panel's DRM connector (DSI-1),
read by [bananad's panel_follow](https://github.com/Bananalinux/BananaLinux/blob/5aa0e8de76a5afe277c18066c4ad91fe4052bee5/system/bananad/bananad.c)
to light the panel once a port draws on it. The strict single-line parser
rejected that file as invalid, and banana_platform.c fails startup when the
launcher could not release the marker first (BANANA_SECOND=0, or a
missing/failed firmware helper, which the launcher only logs before
continuing). The C parser and prep_ui.py now accept the optional connector
line: one 1–62 byte [A-Za-z0-9._-]+ token, newline-terminated, with nothing
after it. Both parsers reject embedded NULs and input over 255 bytes. The released backlight still comes from the first line alone,
which keeps its full traversal-avoidance validation; empty, unterminated,
overlong, separator-bearing and third lines remain invalid. bananad only
reads the marker and never writes it, so the released marker keeps the
same wake behavior as on 0.6.0. No physical RG DS run on the newer
firmware has confirmed the release yet; the fixtures check the contract
in isolated directories.

### Experimental monolith: newer firmware and zero-copy diagnostics

Firmware recognition accepts numeric 0.6.0.x, 0.7.x and 0.8.x families
(including 0.6.0); this is identification only, not hardware certification.
The lifecycle distinguishes an unavailable boot/monotonic sample from a
valid zero difference and uses an overflow-safe delta comparison. SIGCONT
remains independent of the clock sample. Existing lid ownership is unchanged.

The patched BananaOS SDL selects its costly readback path if
`SDL_BANANA_READBACK` is present, including an empty value or "0".
Both game startup and preparation UI clear inherited values on handhelds;
`RGDS_DIAG_READBACK=1` is the explicit diagnostic override. This prevents an
environment-forced fallback, not fallback caused by actual EGL/GBM failure.

For an isolated diagnostic launch set `RGDS_EGL_PROBE=1`. The existing game
log records `[egl-probe]` at context open and up to four subsequent swaps.
The probe queries the current SDL EGL display and draw surface for buffer age,
partial update and both swap-with-damage extensions, with age query status.
It creates no additional context, makes no damage calls and changes no
rendering or swap algorithm. Buffer-age queries may acquire a back buffer;
do not use this diagnostic run as a performance baseline. A supported
extension is not evidence of safe or profitable partial composition. The
normal renderer continues to compose both panels.

### Console-logo I8 and source-stride cache regression
The original ConsoleLogo_Draw uses 16 I8 strips (192x2), a second TMEM tile,
shifted texture coordinates and two-cycle blending. The new fixture exercises
the same command shape with asymmetric synthetic data in canonical and
interpolated draws, including a second-tile update at the same address.
The native donor cache also distinguishes source strides for LOADTILE and
invalidates overlapping source ranges on DMA, rather than only a texture's
starting address. A regression draws both layouts and an in-place partial
overwrite. These are interpreter/GLES pixel tests, not a real boot or physical
scanout result. No ROM-generated assets are included.

### Pause/transition background capture (native canonical target)
The pinned donor's Play_Draw uses an explicit frame capture rather than
RDP copies and CPU coverage filtering on 3DS. Enable that same path for
native Linux. The request is latched on the logic thread, intermediate
poses are skipped for that update (counted as dropped, not repeated), and
only the completed canonical top target is copied back. GLES bottom-up
RGBA8 is packed into the donor's top-down RGBA5551 u64 texture order;
texture provenance and overlapping cache entries are invalidated. No
normal frame readback, firmware changes or CPU coverage filtering are
introduced. A fixture captures real GLES colors and restores them using
the donor COPY-cycle strip command shape. The equipment-page offscreen
Link preview and arbitrary color/depth image routing are still separate
work; this commit does not implement them or prove physical pause behavior.

### Equipment page: explicitly registered native preview target
Player_DrawPause now selects the donor's own 64x112 render texture and
registers it with the native owner. Skip the donor's N64 memory-copy and
coverage-filter path for this texture; use a separate lazy GLES FBO with
its own depth texture. Tag target transitions in the immutable draw record;
render preview batches only at canonical time and copy only the 64x112
region into native RGBA5551 order once, then invalidate texture provenance
and overlapping cache entries. The game can sample the completed result on
the following update, matching the donor's one-frame delay. The production
clock skips intermediate poses for preview updates, not ordinary gameplay.
The fixture records screen/preview/screen transitions, proves no intermediate
write, checks color/origin and samples the preview through real GBI on the
next update. This handles the explicitly registered equipment preview only;
arbitrary color/depth target routing, feedback effects and physical menu
behavior are not proven by this fixture.

### Pre-rendered room backgrounds: donor JPEG and S2DEX2
Room_DecodeJpeg now selects the existing donor baseline JPEG decoder on
native Linux, not the N64 RSP JPEG task. The decoder preserves the donor's
nearest chroma and RGBA5551 truncation model. The native path rejects a
failed JPEG without treating its compressed bytes as a texture; basic
segment/table bounds and supported dimensions are checked. It invalidates
native texture provenance and overlapping cache entries after decoding.
The real interpreter is tested with a generated 320x240 4:2:0 JPEG and
BG_COPY / unit-scale BG_1CYC commands, including strip seams, integer
quake offset and return to F3DEX2. No original JPEG assets are included.
This is not full JPEG security validation or general S2DEX emulation:
non-unit scale, arbitrary image offsets/flip, real rooms and on-device
performance remain unverified.

### MIRROR+CLAMP texture semantics (Lens of Truth prerequisite)
The donor already expands a two-period mirrored tile into one clamped
texture for PICA, but that path was 3DS-only. GLES has the same mutually
exclusive wrap modes, so enable the bounded donor expansion for native.
Include the requested span in the texture-cache identity for mirrored
clamped axes, preventing a one-period upload from being reused for the
expanded mask. The test exercises a synthetic 64x64 I8 mask in both axes,
including a cache hit after returning to one period and out-of-range clamp.
This fixes the mask texture sampling prerequisite, not the complete lens
blender/depth-only pass or actor visibility behavior.

### Lens of Truth: explicit memory-preserving depth mask
The donor's HIDE_ACTORS pass uses a blender with zero input and unit memory
weight, but the generic alpha-blend detection treated it as source-alpha
blending, incorrectly changing the scene color. The native interpreter now
recognizes only that exact one-cycle primitive-depth, alpha-threshold,
force-blend mode. GLES uses ZERO/ONE blending for that batch, preserving
destination RGB and alpha while leaving the shader's discard and depth
write active. The existing native rectangle depth of zero matches this
specific game command (not general SETPRIMDEPTH emulation). The original
red tint pass still uses source-alpha blending. Direct and recorded paths
share the mode, including subsequent restoration of normal blending.
The fixture uses the donor's real lens command shape, generated mask and
depth-tested actor geometry to check both modes and all three replay poses.
This is not a general N64 blender or a physical gameplay validation.

### Dungeon floor selector on the actual lower-panel path
Reuse the donor's Map_ExportFloors data and request contract: a touch sends
the selected slot, not a START or controller bit; selecting the same floor
or tapping the map returns to the current room. Render both 48x85 CI4 halves
with their 2048-byte aligned stride and original game palette, highlighting
Link's room. Retain the list through pause while HUD data stays fresh; clear
selection on dungeon exit, invalid slot, game-state destruction or cutscene.
Require a newer export serial for a new request so a stale texture cannot
appear. The ROM-free panel test checks touch and pixel behavior; it does not
execute the ROM-dependent Map_ExportFloors path or prove physical touch.

### Fixture state ownership correction
The isolated raw GLES depth-query test previously changed backend depth-test,
depth-write and shader state without going through gfx_pc.c. Its interpreter
cache still described the earlier draw; subsequent GBI fills could write
near depth despite their NOOP render mode and later actors would be rejected.
Move the direct-backend test after all interpreter tests rather than hiding
the discrepancy by resetting production state every frame. The lens fixture
also resets the full other-mode word for its background fill and mirrors the
actual donor final tint pass (no Z_UPD). Keep the unmasked actor and isolated
D24 mask assertions. The subsequent 484050c workflow 47183228858 passed the unmasked geometry,
D24 center/corner checks for both masks, both combined modes and final tint
in direct and recorded rendering. It also passed the earlier regressions.
This validates the specific lens command contract, not game-level behavior.

### Differential GLES state during ordered replay
The original replay installed every program, uniform, viewport, depth and
blend state for every batch. Native GLES now compares consecutive batches
within a pose and reinstalls full state at each target transition. Keep
geometry and ordering exactly unchanged. The state-call counter excludes
frame setup, texture restoration and composition; it counts the actual
batch-loop API calls (including both bind calls and two wrap setters for
each reinstalled texture). A ROM-free Mesa fixture verifies three batches
across three poses with a uniform change and unchanged draw/pixel counts.
This is a deterministic reduction in redundant driver calls, not a Mali
frame-time or 60 FPS measurement. Physical performance is still required.

### Native timing attribution (no pacing policy change)
BananaOS v0.6.0's GBM panel path waits for outstanding flips in
BP_GBM_Present. The swap call can therefore block; its duration must not
be attributed to renderer submission. The clock now attributes host
monotonic time to logic/record, draw/composition, wait (including audio
pumping) and swap; separately track render deadline misses and update
overruns. Report actual host rates per 100-update interval, draw and swap
completion percentiles, GLES batch-state calls and readback counts.
The fake-clock fixture proves attribution with a blocking swap and slow
draw. These are CPU-side wall-clock measurements, not GPU execution
queries or physical DRM page-flip timestamps. No changes to 20Hz logic,
pose selection, sleep policy, audio frequency or swap interval.

### Lower-panel room-map base reuse
The pinned donor's 3ds_main.c explicitly caches the resampled map and
parchment; its measured Old 3DS panel cost motivated separating static
map pixels from the dynamic markers. Native now reuses the map base when
only arrows/markers change, using exact byte comparison and metadata
rather than a sampled hash or retained game pointers. Changes of the
source contents at the same address, tint, dimensions, format or floor
inset rebuild the base. Opaque panel rectangles use clipped direct RGBA
writes, not alpha compositing at alpha=255. Tests verify unchanged colors,
map movement, same-address overwrite, tint and floor inset. This is a
reduction of CPU work, not a measured improvement on the Mali device.

### Replay sampler restoration only for modified live generations
The original replay restored wrap parameters for every pinned cache slot
at the end of each pose, even when its wrap was never changed. Track the
recorded texture's slot and GL generation and mark only actual differences
from the final donor state. Retired immutable texture generations cannot
modify a live slot. The fixture records distinct same-slot uploads, changes
wrap with no final draw, checks all three poses and a subsequent direct
GLES draw; unchanged texture objects need no restoration. The counter
counts restored texture objects, not GL calls or device timing. The lower
panel clipped rectangle loop also avoids incrementing its pointer beyond
the end of the framebuffer after the last row.

### Adjacent replay batch coalescing
Consecutive triangle lists are merged only when their explicit state,
shader, constants, texture generations, sampler parameters, target and
viewport/scissor/depth/blend state match, and their vertex ranges are
contiguous. Primitive order remains unchanged; no sorting or lossy
geometry reduction. Counts expose input and merged batches in the native
phase log. The module fixture checks the previous three-input example
(6 vs 9 draws across three poses, identical triangles/pixels), as well as
exact RGBA equality for overlapping translucent triangles against two
separate direct draws. The real donor regressions remain the fidelity gate.
No Mali FPS gain is inferred from these small synthetic cases.

### Compact native replay stream and persistent VAO layout
The processed donor input still has 13 floats per vertex. The native
GLES shader consumes its first 12 (position, UV pairs, shade) plus the two
interpolated clip positions. It never reads the donor stereo flag. Pack
only the consumed values into the replay VBO (80 instead of 84 bytes per
vertex, no precision reduction). The VAO keeps the same five float4
attribute definitions and VBO association across BufferData calls, so
initialize those only once per context. Direct/raw APIs are unchanged.
The fixture asserts byte counts and layout initialization across multiple
records, plus the original pixel and interpolated geometry regressions.
This reduces submitted bytes by 4.76% and ten attribute setup calls per
subsequent record; it is not a measured device speedup.

### No color/depth clear during command recording
The native donor's gfx_rgds_record_frame invokes gfx_start_frame before
walking the display list, but records all triangles without drawing.
The shared GLES start routine previously cleared the actual top target
then each replay pose cleared it again. Skip that one clear while
recording. Preserve logical state setup and depth snapshot invalidation;
each real direct/replay draw still clears color and depth normally.
The fixture checks the prior color image survives recording/sealing and
exactly three clears happen for the three real poses, with matching RGBA.
At 20 Hz this removes 20 unnecessary top-target clears per nominal second
(80 to 60 on fully interpolated updates); actual Mali cost is unmeasured.

### Distinguish intentional canonical capture from missed replay slots
The pause background/equipment preview paths deliberately render only the
canonical pose for a capture update. Previously these omissions appeared
in the same counter as deadline misses or draw failures. The clock now
queries the already-existing capture policy after the game record and
attributes both intermediate slots to suppression, even if recording was
slow. A separate count records missed deadlines and rejected intermediate
draws; the original total remains their sum. The fake-clock test verifies
all three reasons and restoration of normal 3-pose replay next update.
No new capture rule, swap interval or scheduling cadence is introduced.
BananaOS v0.6.0 BP_GBM_Present waits for previous panel flips and queues
new page flips after EGL swap; host swap completion is not proof of a
physical flip. Device timing is needed before changing the pacing policy.

### Defer draw-only GLES state during recording
The donor walks each display list once into immutable batches; there is no
GPU geometry submission during that walk. Cached shader selection, texture
selection, viewport/scissor and depth/blend setters now update logical
state without issuing the draw-only GL calls. Texture uploads and sampler
changes still operate on real objects, and newly linked shaders still set
their sampler uniforms on the real program. Every actual replay pose
installs the recorded state; immediate/raw draw during recording fails
explicitly rather than rendering with deferred state. The fixture compares
exact RGBA to direct draws with two textures and scissor changes, and
counts 41 avoided calls in that record. No device FPS claim is made.

### Low arena lifetime invalidates texture cache as well as provenance
Native LowFree and shrinking LowRealloc already removed CPU-side texture
byte-order provenance, but did not evict uploaded donor texture entries.
A newly allocated owner at the same address could otherwise reuse stale
pixels if its texture was produced without cartridge DMA. Retire the exact
freed/truncated span in both inventories; moving realloc tracks the copied
provenance before freeing the old span. The production-macro AArch64 arena
fixture checks shrink, no-op realloc, same-address reuse and moving realloc
with observed retirement callbacks. Actual overlapping eviction is already
exercised by the donor GLES fixture. This handles the low arena boundary,
not every possible suballocation or procedural texture write inside it.

### Validate the actual native Acmd command stream before dispatch
The donor validates sample/state operand addresses, but its dispatcher
previously dereferenced the command-list pointer and silently truncated
oversized streams to 8192 commands. Native now checks task type, 8-byte
alignment, low-address window, exact command stride/count, and complete
mapped span before the first command. Failure reaches the game loop as
an explicit diagnostic; the existing invalid-sample silence fallback
is unchanged. Execute the actual donor audio_microcode.c under AArch64
QEMU with LOADBUFF, INTERLEAVE and SAVEBUFF, verifying signed stereo PCM,
misalignment, size, high-pointer alias, partial mapped span and task type.
This test uses known synthetic allowed spans and does not establish
retail soundfont playback, real SDL/ALSA timing or audible device output.

### Native audio attribution without changing the mixer or cadence
The 60 Hz audio pump runs synchronously during the clock's wait callback;
previous phase metrics included its CPU time in wait. A separate periodic
native-audio-phase line now reports actual monotonic pump cost and maximum
pump gap, raw SDL queued frames, obtained device buffer size, accepted and
rejected frame totals, resyncs and observed empty-queue events. Preserve
all existing priming, queue-cap and donor margin semantics. SDL queue
occupancy is not a hardware playback position and empty observations are
not ALSA xruns. The SDL dummy regression now also checks rejected oversized
submission, resync while priming, and re-priming after draining; the test
proves accounting and control flow, not audible hardware output.

### Index the pinned static u32 texture inventory
The donor lists 86 weak static u32 texture/TLUT symbols. Build a sorted,
merged index once from linked symbols; ignore absent weak entries and empty
ranges. Swizzle lookup now uses binary search for both static and inherited
ranges. DMA provenance and retirement begin at the first overlapping range
instead of walking unrelated prefixes. Preserve exact byte-order semantics,
including copied and partially overwritten intervals. The AArch64 fixture
compares every byte against an independent oracle over 1000 deterministic
transfers/retirements. The original real-donor pixel regressions remain in CI.
No actual Mali frame-time improvement is claimed.

### Verify actual final linked asset bytes and pointers
The partial-link layout comparison alone did not inspect the final ELF's
VROM map. The native build now audits grouped sections, every planned
member offset/size, start/end linker symbols, map pointers/counts and
retired range table bytes after static Gfx fixups. A ROM-free test links
real AArch64 grouped objects into an ET_EXEC and checks that corrupting
an actual map pointer or member offset is rejected. The private full-game
ELF has not been audited in this session; that check runs on its next link.

### Native raw ROM initialization checks
The donor's hosted cartridge loader previously cast ftell directly to u32,
ignored seek failures, and read through an unchecked allocation. Native
keeps the in-RAM cartridge strategy (important for the donor's synchronous
sample DMA), but requires a positive representable length within its
256 MiB VROM address window, successful seeks, allocation and complete
read/close before publishing the image. The native fread declaration uses
LP64 size_t. The existing actual AArch64 DMA fixture also rejects empty,
oversized sparse and absent files. This is I/O and lifetime validation, not
an additional content checksum: the private build helper verifies the
retail/decompressed checksums, while the device entry still checks the ROM
header. No audio streaming or buffering policy was changed.

### Identify the tested ELF at boot
Replace the fixed development version string with a generated source
fingerprint and log native HEAD (or archive), native source SHA256, donor
HEAD, tracked donor diff SHA256 and private asset-plan SHA256. Recompute
on local make invocations; do not rewrite an unchanged generated C file.
Only hashes are logged, never local ROM paths or ROM/asset contents. The
fixture checks deterministic output and changes to each input. This is
traceability, not a reproducible-build guarantee or a complete binary hash:
untracked donor files and external toolchains are not represented.

### Native object bank admission and shorter room lists
The original handler dereferenced the next object ID even when a new
room's list had ended. It also used debug-only ASSERT for slot and bank
capacity. Native validates the combined persistent/new list and aligned
sizes before modifying it, stops reading at the new list length, and
checks persistent/pending loads, allocation and DMA admission. Pending
objects are left to the original async update rather than indexing the
object table with a negative ID during a reload. Invalid slots report not
loaded. The actual z_scene handlers are exercised on AArch64 with NDEBUG
and synthetic object ROM entries. Existing object-space budgets are not
increased; a true expanded-asset capacity failure is diagnosed rather
than corrupting memory. Real retail scene sizes remain unverified.

### Native room bank reservation and transition admission
The donor reserves raw room sizes but aligns each room address; expanded
native groups need not have the same trailing alignment as MIPS groups.
Reserve independently rounded 16-byte lengths for connected rooms. The
native request checks the room ID, page, destination bounds and overlap
with the current room before DMA, and publishes the new room only after
admission to a fresh completion queue. Invalid/busy/duplicate requests
return false; invalid bank geometry fails with context. The full real
Room_SetupFirstRoom/Room_RequestNewRoom/Room_ProcessRoomRequest handlers
run in the synthetic AArch64 regression. Play_LoadFile additionally checks
VROM size, remaining arena and DMA admission; actual scene assets and
retail memory budgets remain to be validated. Native does not support 64DD.

### Non-mutating native scene command traversal
The donor terminates a primary header after choosing an alternate by
writing END into the following command. With native relocations a command
stream can be in the linked asset group rather than its DMA copy. Do not
modify either command list. The native dispatcher follows the selected
alternate as an iterative replacement, including the original adult-night
fallback, and checks command and alternate table pointers against the
loaded file and its exact linked VROM counterpart. Invalid layers,
missing terminators, out-of-range command pointers and repeated alternate
jumps fail explicitly; no unbounded recursion. The AArch64 regression
uses actual SceneCmd and segment resolver, checks multiple layer visits
and unchanged command bytes, and rejects invalid references. The bounds
are file-level, not the symbol-level length of every scene payload; real
scene-specific tables, collisions, actors and cutscenes remain unverified.

The object alignment admission uses the exact rounded size, not the
worst-case padding. A 47-byte object fits a 48-byte remaining slot; the
actual scene-object fixture checks this exact-fit boundary.

### Physical b133a59: Link animation initialization
Issue #1 comment 7391186486 confirms the old font DMA crash is gone:
Play_Init passes message setup, scene spawn and Interface_Init, then
rejects VROM 0x03d75a40 size 0x86 during Actor_InitContext. 0x86 equals
22 Vec3s (6 bytes each) plus the animation frame's two trailing bytes.
The pinned donor's AnimTaskQueue_AddLoadPlayerFrame already avoids this
stale VROM calculation on 3DS: header->segment is a real relocated
pointer into link_animetion. The native Linux branch now uses that same
representation, checks the exact linked group and frame bounds, and
posts a real queue completion; raw VROM rejection stays strict. The
actual donor handler and completion function run in the AArch64 fixture.
The precise failing call has not yet been captured on hardware; next
private test must pass Actor_InitContext. The absent 3D N64 logo remains
a separate graphical defect.

### Real console logo model (not the synthetic 2D strip)
The b133a59 physical log confirms correct Nintendo text but no visible 3D
N64 model. The donor explicitly documents the original logo's invalid
LookAt reference at segment 01 offset 0x2e50 (one-past the original file).
Native skips only the two matching LookAt commands while walking the real
logo DL, retaining the LookAt built by ConsoleLogo_Draw. A single fully
visible canonical logo frame marks actual model batch boundaries, logs
input/output triangle counts, and compares top RGBA pixels before model,
after model and after overlays. No pixels or original assets are exported.
The readbacks can stall that one diagnostic frame; no readback or extra
batch split is performed during normal gameplay. This does not establish
that the missing 3D model is fixed: a physical run must confirm it.
# Requested RG DS Plus follow-ups

## Handheld feedback on the separate agent builds

- **Agent 5 — Performance overlay (`d883479`):** Luiz reports that the
  overlay does not show GPU utilization on the physical RG DS Plus.
  On BananaOS 0.6.0 (`7.2.7-banana`), the game's Panfrost fdinfo showed
  frequencies and memory but no `drm-engine-*` or `drm-cycles-*`.
  `/sys/class/devfreq/fde60000.gpu/device/profiling` existed, was root-writable
  and read `0`; it was not changed. Upstream Panfrost emits engine counters
  only with profiling enabled and describes them as estimates. Verify the
  firmware's implementation, permissions, overhead and per-client/per-engine
  scope before reporting GPU use. Frequency alone is not utilization.

- **Agent 1 — Graphics (`bcbdf90`):** Luiz reports that dithering, textures
  and fog all look OK on the RG DS Plus, and that the overall presentation
  looks acceptably faithful. This is a positive visual playtest, without
  a matched comparison against the OoT-3DS donor.
- **Agent 2 — Lower panel (`41c3473`):** Luiz reports a clear improvement
  over the previous lower-screen UI. Some elements resemble OoT-3DS, but
  the panel as a whole still looks too simple and falls short of the desired
  fidelity. Compare the map, frames, buttons, icons and textures against the
  donor for the next pass. This is visual feedback, not touch validation.
- **Agent 3 — Input/audio (`01e8b15`):** Luiz reports that physical B
  acts as N64 A. On the handheld, the launch log shows `builtin=0` and
  SDL's fallback `a:b0,b:b1` for GUID `19009b4d4b4800000111000000010000`.
  Compare the actual GUID and button captures with the built-in mapping;
  verify both physical buttons after correcting it. Cutscene skipping is
  a separate Agent 4 feature, specified for Start.
- **Agent 3 audio:** Luiz confirms audio was already working on the RG DS
  Plus in this build, before the A/B mapping fix (`9e90ae0`). The earlier
  report of silent audio applies to the older build.

## Implementation stages

1. **Reference and baseline.** Record which scenes show incorrect textures,
   missing fog and silent audio on RG DS Plus. Compare matching scenes with
   OoT-3DS, investigate Miyoo 64's approach, and review the existing button
   captures. Keep the current ARM64 build as the performance baseline.
2. **Graphics fidelity on both screens.** Fix texture decoding and rendering
   in the world, the original game menus and the interactive lower-screen
   panel. Compare palettes, icons, map tiles and equipment assets with the
   donor, in addition to world textures. Diagnose fog and implement the
   game's RDP dithering. Check equivalent frames before adding resolution
   presets.
3. **Lower-screen UI, controls and audio.** Treat the second screen itself as
   part of the menu work: validate the look and touch actions for map, items,
   equipment and HUD. Keep the HUD visible after file selection, including
   during cutscenes, while respecting touch restrictions. Verify physical
   buttons and audible music and effects on the handheld.
4. **Settings and optional enhancements.** Integrate Graphics and
   Enhancements into the two-screen experience, with touch usable on the
   lower screen. Add the four fixed resolution presets, optional Start to
   skip supported cutscenes, and optional A to reveal the current dialogue
   box before a separate press advances it. Add a menu toggle for a compact
   MSI Afterburner-style performance overlay on the top screen.
5. **Integrated hardware validation.** Check gameplay with both displays,
   real touch actions, correct textures on both screens and true
   interpolation at 20 Hz logic. Compare frame pacing at each preset and
   distinguish software swap telemetry from physical presentation.

### Performance overlay

Show FPS, frame times, CPU and GPU utilization, RAM usage and temperature.
Inventory the counters actually exposed by BananaOS 0.6.0 on the RG DS Plus:
Linux process/system statistics, Mali/Panfrost or devfreq utilization, and
labeled thermal sensors. Identify the source, scope and units for each metric.
Distinguish game CPU/RAM from system totals, utilization from clock frequency,
and software swaps from measured physical presentation. Label temperature by
sensor and mark unavailable counters as unavailable. Compare overlay readings
with independent samples on the same device and scene, and measure the overlay's
overhead with it enabled and disabled.

### Detailed requirements

- **Menu scope:** review the donor and Ship of Harkinian menus for useful
  options rather than limiting the design to the initial list. Prefer a
  compact touch-first layout for RG DS Plus. Prioritize graphics fidelity,
  lower-screen/HUD behavior, controls, audio and practical enhancements;
  group optional telemetry under Performance. Keep sensible defaults and
  add a setting only when its effect is relevant and verifiable on this
  handheld. Avoid copying desktop-only controls or exposing unsupported
  options.

- **Direction:** investigate the Miyoo 64 approach alongside the OoT-3DS
  donor and Ship of Harkinian before choosing broader changes. Identify how
  Miyoo 64 handles assets, rendering, presentation and settings, and compare
  visible results in matching scenes. Prioritize graphical fidelity and an
  integrated settings menu over adding individual enhancements. Treat
  renderer or architecture changes as candidates to evaluate, while keeping
  the RG DS Plus touch and interpolation requirements.

- **RDP dithering:** reproduce the N64's RGB dither modes, including magic
  square, at the 320×240 game target before scaling. Respect the game's RDP
  state and leave the lower panel unaffected. GLES `GL_DITHER` is not evidence
  that the N64 pattern is reproduced.
- **Fog:** Luiz reports that fog does not work on the RG DS Plus. The affected
  scene is not yet recorded. Compare the same scene against the donor in 4:3
  and trace the fog state through the interpreter, GLES and replay before
  deciding what to change.
- **Texture fidelity:** Luiz reports very smooth motion and a working map on
  the RG DS Plus, but incorrect textures. Identify a visibly affected scene
  and compare its generated texture bytes and draw state with the pinned
  donor. The native build already reuses donor extraction; isolate differences
  in VROM repacking, byte order, palette decoding, tile state or GLES sampling
  before changing the extraction pipeline.
- **Occasional flicker:** Luiz reports brief flicker at a few isolated,
  seemingly random points on the RG DS Plus. It does not bother him in play
  and is a lower-priority observation. Record a reproducible scene before
  changing the renderer for it.
- **Audio on hardware:** Luiz reports no audible sound on the RG DS Plus.
  SDL initialization and queued PCM counters do not prove audible output.
  Check whether game music and sound effects produce nonzero PCM, then
  verify the SDL/ALSA output and mixer against a working port on the same
  firmware. Keep the game's original mixer and timing.
- **Graphics and Enhancements settings:** use Ship of Harkinian's
  `SohMenuEnhancements.cpp` and `Enhancements/Text/TextSpeed.cpp` as references
  for organizing optional settings and implementing text behavior. Group visual
  settings under Graphics and gameplay conveniences under Enhancements.
- **Fixed internal resolutions:** offer four Graphics presets for the top
  gameplay screen: 320×240, 480×360, 640×480 and the RG DS Plus panel's
  native 1024×768. Preserve 4:3 and leave the lower panel and touch
  coordinates unchanged. Measure each preset on the handheld before
  making any 60 FPS claims.
- **Cutscene skip:** with the enhancement enabled, Start skips supported
  cutscenes, beginning with the Deku Tree introduction. Preserve the normal
  completion transition and save state. Start retains its normal behavior
  outside supported cutscenes.
- **Reveal dialogue with A:** with the enhancement enabled, pressing A while
  dialogue is typing reveals the current box. A separate press advances the
  completed box through the normal dialogue flow; do not skip pages or choices.
- **Physical controls:** use the existing button-capture notes to verify
  physical labels → BananaOS/SDL bindings → N64 actions. Cross-check
  BananaLinux `system/bananad/bananad.c` and the SDL mapping in
  `system/rootfs/usr/libexec/banana/run-gw`; verify the mapping actually
  active when launching from Ports. The firmware documents physical A as
  `BTN_EAST` and B as `BTN_SOUTH`. In the current port, the right trigger
  emits C-Down, the left trigger has no binding, and the D-pad changes
  behavior in menus. Compare these with the donor controls and validate
  both sticks, all face buttons, Start/Select, shoulders/triggers, item
  actions, and touch sharing the pad state before changing bindings.
- **Acceptance:** retain both screens with working touch and real 20-to-60 Hz
  interpolation. Report software swap telemetry separately from physical
  presentation measurements.
- **Persistent gameplay HUD:** after confirming a save and leaving File Select,
  keep the HUD visible during gameplay and cutscenes, including the intro.
  Verify the bottom panel and the top HUD when enabled. Use the last valid HUD
  state across temporary data gaps within the same save session; never show
  data from a previous save. HUD visibility must not enable touch actions
  that the game normally blocks during a cutscene.


## Agent 6 integration candidate (2026-12-03)

See [INTEGRATION-CANDIDATE.md](INTEGRATION-CANDIDATE.md) for the exact
source/merge provenance, pending CI, private incremental build and local full-game
QEMU acceptance gates. Previous physical test observations remain scoped to
the separate ELF SHAs; menu/dialogue/skip failures are OPEN, GUID A/B retest
is pending, and global GPU busy/physical panel FPS remain N/D. No current
candidate full-game QEMU or physical RG DS Plus result is available.
