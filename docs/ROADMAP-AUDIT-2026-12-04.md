# Candidate implementation audit — 2026-12-04

Scope: feat/unified-candidate, starting at fe66d9a. Source-only; no QEMU,
private ROM, save, target execution or release. This is a maintainer audit, not
an independent reviewer verdict. Existing physical results belong to da9d639,
not this candidate. See HANDOFF.md and APPROVED-BASELINE.md.

## Autosave and canonical SRAM

- be801fc: configurable 20 Hz scheduler, session/slot binding, event latch,
  bounded retry, explicit completion instead of counting attempts.
- 693418b and 8e4e691: canonical oot-native.sram persistence now uses the
  hosted transactional writer; missing/corrupt pairs fail closed rather than
  silently replace a save, previous complete backup retained, failed writes
  stay dirty. Size validation is not per-slot checksum validation: the donor
  still verifies the slots. Exclusive game-session lock is advisory; launcher
  migration/mirror concurrency and exFAT crash durability need device tests.
- 0098: malformed transferred patch corrected; scene index checked.
- 8ee07b1 / 0100: private opt-in bridge at the real graph logic safe point and
  orderly exit, session recorded at Sram_OpenSave, shared gate for all triggers.
  Wait for 60 gameplay frames in a stable room; conservatively require a sword
  on B, normal button status, no death/cutscene/dialogue/transition/minigame/
  timer/temporary player state. Block chamber/cutscene map and Time Ocarina
  before Song of Time. Gate is stricter than Miyoo; not all transient states
  are proven. Periodic interval and optional exit use existing settings.
  The donor copies current scene flags and saved scene, calls Sram_WriteSave,
  then verifies both exact active slot DMA writes. Abort restores prior SRAM
  and modified save context fields; post-rename unsynced status is distinct.
  Other slots must not be written by that transaction.
- Ordinary builds cannot schedule an autosave, even with stale settings.
  RGDS_PRIVATE_AUTOSAVE=1 is for a clean private validation build only, off
  by default. Do not enable the normal menu until physical verification.
- 0d876e4: inactive save-state codec rejects excessive thumbnail dimensions,
  malformed absent thumbnails, unbound loads and too-small thumbnail outputs.

Evidence: native host regressions and ROM-free AArch64 census passed at
8e4e691 (Actions 47418775388) and 8ee07b1 (47419159779). The census is not
a full private game link. No private game or new package was produced.

Physical acceptance must use disposable copies of known-good saves: three
slots with distinct progress; manual save; periodic, event and exit autosave;
disabled and unsafe paths; failure before publication and retry; restart
after recovery; verify other slots unchanged and native donor checksums.
Do not test against the player's only installed save. Do not use QEMU.

## Miyoo corrections: individual source comparison

Reference: cacuracaptors/oot-miyoomini @
2a7f3799fc56d76db6587f0770b2585de25bf8a5, tools/oot-patch-soh.py
(Fixes, camera surface section), port/gfx/gfx_tri.c. Donor:
Andresac90/OOT-64-3DS-Port @ 2e5f586466b95fd64eb82914a1fc5e83e3de3f94.
The pinned original donor anchors below were checked against the actual
Miyoo behavior. Candidate patch 0097 was inspected. Pending means the
Miyoo adaptation is not established by that comparison; it does not prove
absence from every later renderer path. Do not toggle features based on
names alone. No correction has physical acceptance in this revision.

| Correction | Actual source/behavior | Candidate assessment |
|---|---|---|
| Zora hint | z_en_zo.c:435 only checks GAVE_LETTER_TO_KING_ZORA; Miyoo also checks EVENTCHKINF_31 | 0102: optional Zora hint; device dialogue test pending |
| Enemy spawns near water | z_en_encount1.c:285 subtracts depth; Miyoo adds | 0102: optional corrected sign; z_actor.c confirms waterSurfaceY - actorY |
| Camera drift | z_camera.c:1424/1447 min step 0.2; z_olib.c:80–85 uses trig table; Miyoo zero min and exact trig | 0104: optional both distance clamps and camera-only geographic conversions; physical drift/performance test pending |
| Camera swing | z_camera.c:1815 branches around swing collision helper | 0104: optional collision swing helper in Normal1, preserve donor manual-camera hold path; physical corners pending |
| Ledge swing rate | z_camera.c:4882 uses 0x2710; reference 0xA | 0104: optional 0xA yaw threshold; physical ledge test pending |
| L/R pause color | z_kaleido_scope.c:1864 info panel draw, reference resets primitive color | 0102: optional L/R color match; original highlight preserved |
| Dungeon entrances | z_map_exp.c:463/606 lacks reference zero-Y exclusion | 0102: shared bounds-checked base flag lookup in both displays, optional zero-Y hide |
| Gerudo clothing | z_en_ge3.c:252 fix gated PAL_1_1 in original donor | 0102: optional use of later retail color fix on NTSC 1.0 |
| Eyes sleeping | z_player.c:16160 cue action; reference sets joint 22.x for 28/29 | 0103: draw-time correction for child Link cues 28/29, canonical closed-eye texture; physical opening test pending |
| Silver rupee jingle | 0097 admits fifth note but keeps five-entry scale; reference extends scale to ten | 0101 extends native scale and bounds index; physical audio/puzzle test pending |
| Darunia dance | z_en_du.c:100–106 uses 1.0 speeds; Miyoo selected dance loops .77/.78 | 0103: exact reference loop rates, full animation info retained; physical music sync pending |
| Dampé digging | z_en_tk.c:597/626 heart award flag set on reward, not collection; reference collectible flag 0x19 | 0106: mark the original flag on tagged prize collection; no duplicate live drops, no ambiguous legacy flag clearing; physical save/collection test pending |
| Floor switches | z_obj_switch.c:313 raises position one unit; reference only params 0x1200/0x3A00 | 0103: option only changes the two reference floor switch params; physical scene checks pending |
| Deku nut upgrade | z_parameter.c:1860 Poacher's Saw sets shared flag; z_en_dnt_demo.c:185 gates reward | 0103: prevent saw flag overlap and allow canonical missing upgrade by capacity invariant, no flag clearing; physical save copies pending |
| Broken Giant's Knife | z_parameter.c:1470 vanilla requires all four sword bits; 0097 clears broken bit upon Biggoron award, swaps equipped Knife and icon | Implemented equivalent intent; not optional in current candidate; physical inventory test pending |
| Vine fall | z_player.c:11315 wall flags; reference second collision ray | 0104: optional second wall ray; update wall identity/yaw/flags only on valid hit; physical climb test pending |
| Two-handed idle | z_player.c:8343–8355 original unreachable two-handed branch | 0102: optional independent melee/shield fidget checks | 
| Camera surface hop | z_camera.c:7838/8276/8307; reference decays shake and blends view on surfacing | 0105: bounded main-camera-only presentation blend at logic cadence, collision rejection and resets; physical interpolation test pending |
| Vanishing paths | Miyoo CPU rasterizer zTol = depth gradient with resolution multiplier | Optional GLES slope-only approximation for tested non-writing DEC draws; real Mesa fixture; Mali road/shadow comparison remains mandatory |

Do not bulk-import these modifications. Quest/save-state-affecting fixes require
individual regression evidence. 0097's two native fixes are code evidence,
not a claim that the entire 19-item set has landed.

## Roadmap matrix (scope and remaining acceptance)

| Area | Evidence in branch | Remaining |
|---|---|---|
| Distribution/cache | prep_storage.py, prep_ui.py, run-oot-banana.sh; phase1 fixture | interrupted preparation, full clean install/update and exFAT durability on device, P0 baseline regeneration for new build |
| Dual screen | 0056 panel hooks; rgds_panel; panel fixtures | live Items/Gear/Quest/Map and dungeon floor transitions, restriction and touch ownership tests |
| Enhancements | 0097 and phase4 fixture | gameplay hooks vs menu capability, 19-item audit above, individual physical acceptance |
| Controls/audio/suspend | 0093–0096, banana_platform, banana_audio; phase3 fixture | remap/deadzone/rumble hardware, suspend/resume in multiple scenes, audio queue and recovery |
| PT-BR | rgds_settings and menu labels | dialogue/font/translation corpus still separate; no complete translated game claimed |
| Saves | canonical storage, private autosave bridge, inactive codec | real save reopen/slot/rollback tests; full save-state engine absent |
| Renderer/metrics | gfx_rgds_gles, frame_clock, perf_overlay | hardware image/depth/coverage comparisons, actual 60 FPS and GPU engine utilization; no dynamic resolution claim |
| UI/settings/docs | eight categories, four resolutions, vanilla preset | all exposed actions proven end-to-end; review defaults and capabilities; physical coverage |

## Real save-state feasibility

Miyoo port/savestate.c uses fixed ARM32 N64 RAM at 0x80000000 (4 MiB),
build-id-bound memory snapshots, sparse pages, auxiliary renderer state,
and audio sequence/park/restore coordination. Native ARM64 has different
allocation and overlay layout, GLES resources, host queues and frame pacing.
The 64 KiB RGSS payload is only a bounded fixture codec, not a process snapshot.

A real implementation needs an explicitly versioned schema and safe point:
freeze logic at a stable owner-thread boundary, quiesce audio and DMA, reject
in-flight transitions, capture only inventoried mutable game/overlay/arena
ranges with pointer relocation rules and canonical identities, and separately
record the game-semantic audio state. Authenticate exact sealed runtime/ROM/
recipe/schema compatibility; validate all chunks and bounds into staging
memory before altering a live session. Reconstruct graphics caches and audio
devices, not serialized host handles, and reset interpolation/pacing history.
Keep persistent cartridge SRAM independent; never write it just because a
snapshot is loaded. Test rollback if reconstruction fails. Reject unsupported
layouts instead of assuming low addresses solve ASLR, pointers, or resources.
Use the actual native allocator/overlay registry to derive the range manifest.
Review the design independently before enabling full capture/restore. The
codec hardening in 0d876e4 does not meet that gate. Keep save states hidden.

## P0 and next candidate

Do not change the independent provenance baseline to fit an unreviewed build.
Changed code and static layout require fresh private link and independently
audited reference/seal evidence. Preserve 1006 base reservations + 173
initializers (1179 total), original identity/source/scope constraints,
zero resident payload and exact ELF/recipe/inventory binding. Repeat
negative package tests and physical integration of restore -> snapshot ->
nine overlay resets, with five nonempty BSS sections. The previously
validated ZIP/physical baseline is untouched. No QEMU.

### Follow-up: six optional corrections (0102)

Commit `1dc8f76` appends six capability-gated options to the Fixes category,
all off by default and in the vanilla preset. `24b618c` corrects the helper
include placement in the player source patch. Native map entrance bounds are
always enforced, because the pinned donor has 20 visibility flags but 24
position entries, including extended map variants 20 through 23. The base
map supplies the flag; the extended map supplies the position. Negative Y
is valid in the donor's 3DS coordinate system. Both top-screen drawing and
lower-screen export use the same predicate. The optional icon fix suppresses
zero-Y entries. No P0 provenance baseline changes. Tests use synthetic data,
including actual patched donor fragments; neither tests nor census establish
physical acceptance or a full game link.


### Follow-up: four optional progression/animation fixes (0103)

Four new appended options (off by default and Vanilla, no renumbering):
Deku Nut upgrade, raised floor switches, Darunia dance, sleeping eyes.
The Deku Nut fix stops the saw setting the stage flag; the Forest Stage prize
uses the capacity level and separate merchant flag to recognize a missing
stage increment, including legacy overlap saves. It does not clear shared
flags, edit SRAM, or grant items itself: existing Jiji prize/collection logic
does that. Inconsistent and maxed states fail closed. Disabled behavior
preserves the donor flag gate. Verify with disposable save copies before
release, including saw before/after merchant/stage and no-nut inventory.

The floor offset is changed only for types FLOOR/FLOOR_RUSTY and exact
parameters 0x1200/0x3A00. Darunia uses reference rates 0.77/0.78 on the
selected loops, keeping original animation metadata and wrong-song/end
animations. The sleeping eye fix runs at draw time, only for the live child
player in active cues 28/29; canonical PLAYER_EYES_CLOSED is index 2.
Miyoo's packed value 8 maps to WINCING in this donor and would overwrite
mouth metadata if copied wholesale. No joint, save or interpolation writes.

Dampé remains deliberately pending. The old ITEMGETINF_1C is set on spawn,
not collection, so a legacy flagged save is ambiguous. The reference
collectible flag 0x19 also needs scene ownership and duplicate-live-drop
validation, including option toggles/reentry and save/reload. No automatic
flag clearing or extra heart piece is introduced in this round.

Fixtures cover the settings mask, persistence, Vanilla, scrolling, capacity
state matrix, and compiled actual donor fragments for all four fixes. CI
results must be checked for this commit; physical acceptance and private
full-game linkage remain pending. P0 and approved baseline unchanged.


### Follow-up: camera and vine fixes (0104)

Four more appended, disabled-by-default menu options: camera drift, camera
swing, ledge swing rate and vine fall. Existing option indices and Vanilla
are unchanged. The capability mask is near its current limit; extend it
with a reviewed API migration before adding further options.

Both camera distance clamps use the reference zero minimum when enabled.
Instead of globally modifying OLib's conversion (which is also used by
actors and gameplay), all four camera-local geographic conversion call
sites use a native wrapper with the reference low-two-bit quantization,
original geographic pitch convention, and accurate 65536-unit radians.
The native build already links libm; actual performance remains unmeasured.
Camera Normal1 calls the existing collision swing helper when enabled;
donor manual C-stick hold remains on its existing collision path. Hanging
ledge yaw uses the reference 0xA threshold. No renderer, input mapping,
interpolation history, timing, overlay provenance or P0 changes.

The vine recheck follows the reference 20/50-unit horizontal ray and
26-unit height, only on climbable walls. A miss or null polygon preserves
the old wall; a valid hit updates the canonical polygon, bg ID, yaw and
flags before the existing ledge/climb logic. No save writes.

Synthetic native and donor-fragment tests are included. CI for this commit
and physical tests (wall corners, Z targeting, held camera controls, ledge
turns, vine edges, 20/30/60 presentation) are required. Surface hop is
deferred pending per-camera ownership/reset and interpolation review;
Dampé remains deferred pending non-duplicating migration design.

### Capability expansion

The settings capability set now uses one indexed byte per option. Owner registration,
validation, getter gating, presets, and the panel redraw snapshot use the complete
set, independent of integer bit width. The legacy low-word API remains bounded for
existing callers and fixtures; new callers use full snapshots. Option indices and
key-value file format are unchanged. Boundary coverage above index 63 will be added
with the next options. No save, donor, renderer, or P0 changes in this migration.


### Follow-up: water-surface camera (0105)

The option fix_camera_surface_hop (index 63) is appended, off by default and
Vanilla. Use the final camera view coordinates only; the canonical camera
position, input direction, water quake, distortion, gameplay and timing
remain untouched. Trigger only on falling water/diving edges of the active
main camera during normal gameplay; do not carry history into cutscenes,
scene/room transitions, new camera lifetimes, disabled options, new dives,
or missing logical ticks. The 10-tick decay uses gameplayFrames, so a second
Camera_Update in one logical frame does not shorten it. Cap the transition
at 64 world units (reject larger cuts), reject invalid/degenerate poses,
and reject an obstructed eye path using the actual camera collision query,
not Camera_BGCheckInfo's known uninitialized return on a wall hit.
Leave donor View interpolation and cut detection intact. This is a scoped
adaptation, not a transplant of Miyoo's global shake and view statics.

Host fixtures cover convergence, repeated tick, rejected collision, context
and owner reset; donor fixture compiles the actual presentation hook.
Physical checks: surfacing repeatedly, underwater camera crossing, near
walls, active subcamera changes, scene/room boundaries, 20/30/60 FPS,
CPU cost, and disabled behavior. No physical acceptance or full link yet.


### Follow-up: Dampé gravedigging reward (0106)

Option index 64 (first above the legacy low word), off in defaults and
Vanilla. Unlike Miyoo's use of a new collectible bit 0x19, this port keeps
the original ITEMGETINF_1C and marks it only when the tagged heart piece
is accepted by the player. A native-only trailing EnItem00 runtime member
identifies the drop. Actor_Spawn allocates and zeroes profile->instanceSize
and En_Item00_Profile uses sizeof(EnItem00); existing member offsets and
save/scene formats are unchanged. Full clean native link is still required
to verify this ABI change. A failed spawn never sets the flag. The existing
actor list prevents more than one live tagged prize, including an option
toggle before collection. Collection uses the original actor acceptance
path even after disabling the option. Room/scene unload naturally removes
the runtime tag; an uncollected unflagged prize can be dug again.

Vanilla's ordinary spawn flag behavior is preserved; flagged legacy saves
remain ambiguous and are not automatically repaired. The implementation
does not claim to recover a heart already lost in an old save. No new flag,
no save migration, no direct item grant, no changes to reward probabilities.
Fixtures cover the actual native drop and pickup fragments, including
failure, re-entry, toggles, other heart pieces, and legacy protection.
Physical tests must verify the actual grant and durable save/reload with
disposable saves. P0's approved inventory and baseline remain unchanged;
regenerate and independently audit the new private candidate as usual.


### Follow-up: optional vanishing paths (GLES)

Miyoo at 2a7f3799, port/gfx/gfx_tri.c:1259-1264, uses
2 * max(1, resolution scale) * (abs(dz/dx)+abs(dz/dy)) + 16 in
RDP Z18 units. Its comparison is one-sided against decompressed Z. The
GLES implementation uses hardware polygon offset (factor * maximum
window-depth slope + implementation-dependent units), not the compressed
RDP domain. See Khronos OpenGL ES glPolygonOffset reference. A conservative
approximation uses factor -2 * actual target width/320 (minimum scale 1),
leaving units at -1. This does not exactly reproduce the L1 gradient or
the RDP constant/DZ/coverage behavior. No depth texture sampling, shader
depth writes, CPU rasterization, new draws, new targets or new readbacks.

Only the existing DEC mode with depth compare and no depth write qualifies;
preview draws, ordinary geometry, depth-writing decals, and disabled
behavior retain the baseline -1/-1. The current API does not identify roads
separately from other non-writing decals; sloped shadows may also change.
Do not claim verified shadow equivalence or exact N64 fidelity. The option
is index 65, off by default and Vanilla. The selected state is captured
when recording starts, and the correct factor installed on target/pose
transitions with no additional replay state calls in disabled mode.

The Mesa EGL fixture compares real pixels for near-coplanar sloped surfaces,
an intervening opaque occluder, canonical depth preservation, the excluded
modes, immutable settings across poses, all four resolutions, and unchanged
draw counts. Synthetic success is not a Panfrost measurement. Before
release, compare the exact Hyrule Field road and Link shadow in a physical
A/B at 320x240 and higher resolutions; inspect decal bleeding, depth probes,
GPU_ACTIVE, and frame times. If this scope is insufficient, collect the
actual failing display list and derive material-specific handling rather
than raising global bias. Keep P0 and prior package baseline unchanged.


### P0 follow-up: reuse the Miyoo overlay semantics

Miyoo 2a7f3799 port/ovl_reset.c and tools/oot-ovl.py snapshot initial
.data and clear .bss, with explicit actor/effect/state lifecycle tables.
The pinned 3DS donor already implements the same fundamental mechanism
in port/src/overlay_statics.c using generated VROM identities and
linker-defined boundaries. Replacing it with the Miyoo ARM32 machinery
would duplicate lifecycle handling and drop the donor's cutscene endian
cache invalidation. Keep the existing implementation. Add an executable
host regression combining production authenticated external boot and the
complete donor reset translation unit (tests/native-overlay-host-fixture.py).
This exercises boot ordering, tamper rejection and reset isolation on
synthetic data without a ROM or QEMU. No runtime, P0 trust pin, or approved
inventory modification. The release gate still requires matching private
ARM64 link evidence, 1006 reservations and 173 restored spans with
independent provenance review; copying the Miyoo reset code cannot
establish any of those facts. See tests/native-overlay-reset-integration.md.
