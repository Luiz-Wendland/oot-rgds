# Local validation chronology: `766e4fc` through `da9d639`

This is the implementation and test chronology. For the accepted physical
session, scope and next steps, see [the baseline record](APPROVED-BASELINE.md).

## First code review

Reviewed the integration boundaries, including settings registration and
persistence, lower-screen touch ownership, and overlay GPU reporting.
Settings Apply validates and saves the draft before invoking consumers.
The lower screen consumes menu taps before handing input to the game,
and clears pending touch actions while the menu owns input. The gameplay
panel independently gates its actions during cutscenes.

Higher resolutions are not connected. Fast dialogue and cutscene skip are
experimental and need separate in-game checks. The overlay separates GPU
clocks from per-engine estimates and does not enable kernel profiling.
These are source observations, not runtime passes. No implementation
change was warranted by this initial review.

## Incremental build

Both donor patch stacks applied to disposable pinned checkouts. The
private donor matched the old `b5545e2` tree before applying the delta.
The full Bootlin AArch64 link succeeded using the existing VROM plan,
with 71,060 Gfx records checked and the final layout audit matching
1,004 asset groups and 51,114 linked symbols. No ROM extraction or
toolchain rebuild was needed.

## Lower-screen visibility and settings entry

Reference for the donor is the pinned OoT-64-3DS-Port, not the commercial
remake. Its `docs/3ds-touch-panel.md`, `Port3ds_TouchUiPoll` in
`port/src/3ds_main.c` and gameplay exports in `src/code/z_play.c` show:

- The donor clears the lower framebuffer to black when the gameplay serial
  has not advanced for four polls (title, file select and other non-gameplay
  sequences), or when a cutscene is active and the HUD export is fresh.
  It clears held/tapped input while hidden and redraws on return. The
  condition is not an unconditional test of the cutscene flag.
- During play the panel shows status, equipped item shortcuts and the
  minimap. Map visibility is separate from panel visibility: it uses the
  game's visibility rules and fade, and stale exports clear the map.
  Dungeon floor selection uses the dungeon's own floor palette and rules.
- Gear, Map and Items request a page of the original pause menu; they are
  not a replacement touch inventory. The donor retains its lower panel
  while paused and tapping a pause tab again sends Start to close it.
- The [commercial Nintendo manual][manual] describes a different UI:
  touch file selection, dedicated touch inventory/equipment/map screens,
  and the commercial remake's item slots. It does not specify a
  frame-by-frame visibility policy for cutscenes. Do not infer the donor's
  black-screen rule from that manual.
- [Commercial dual-screen footage][retail] shows a patterned lower screen
  with a Start prompt at the title, a dark lower screen through most of the
  sampled opening, and a dimmed but still visible HUD during ordinary
  Kokiri dialogue. These observations are scene-specific. The remake's
  live local minimap stays on top, while the donor moves it below.
- The pinned donor's `docs/images/showcase.png` is a reference for stone
  bevels, grain, parchment and colored tabs, not for current hotkeys or
  exact visibility. Use the pinned code for the latter.

RG DS behavior: idle lower screen shows a decorative stone background,
without waiting text, HUD data or touch targets. **F + Start** on the recognized handheld controller opens
our settings and never sends Start to the game or requests exit. Navigation
and closing remain touch-only (Apply/Cancel). Keep the explicitly requested
same-session HUD visible after entering the loaded save, including during
cutscenes; hide the map when its own export is unavailable and keep gameplay
touch blocked during cutscenes. This is an intentional visibility difference
from the pinned donor.

Adapt HUD, map, item/equipment shortcuts and the port settings where touch
adds value. Keep the original N64 file selection, naming, confirmation
and save flow on the upper screen; do not duplicate or move it to touch.

[manual]: https://www.nintendo.com/eu/media/downloads/games_8/emanuals/nintendo_3ds_2/the_legend_of_zelda__ocarina_of_time/ElectronicManual_Nintendo3DS_TheLegendOfZeldaOcarinaOfTime_EN.pdf
[retail]: https://www.youtube.com/watch?v=aMKbb9f96DY

## World geometry during fast camera turns

On native replay, the display-list interpreter records once at the current
camera pose. A canonical frustum rejection used to remove geometry from all
three outputs, even when the two earlier camera poses could still see it.
Patch `0051` checks the already recorded alternate clip positions before
rejecting a triangle or ending an N64 display list. A triangle admitted only
for an alternate pose retains its original vertices so the canonical CPU
guard band cannot discard it a second time. Geometry outside in all three
poses is still rejected; GLES clips each rendered pose independently.
This change leaves actor culling, room selection, LOD and gameplay alone.

The host regression drives the real donor interpreter through a transition
from visible world geometry to off-screen geometry. It checks both the
triangle path and the `G_CULLDL` path, with pixels expected in the first
intermediate pose but not the second or canonical pose. The physical check
is to reproduce the original quick turn in the same location and check for
missing sections of scenery during the turn.

## Special-menu follow-up

Keep `8566d4f` as the comparison build. On the RG DS Plus, evdev reported
F1 as `BTN_MODE` (316) on `retrogame_joypad`, F2 as `BTN_Z` (309) on
`adc-keys-back`, and Start as `BTN_START` (315) on `retrogame_joypad`.
The physical chords still need a test with the new build. The menu design
uses the [Miyoo options screen][miyoo] as its visual reference.

The host fixture checks 50 ms, 33⅓ ms, and 16⅔ ms presentation deadlines
with 20 Hz simulation. In 30 FPS mode, every second canonical render supplies
game depth without submitting a swap. Capture-dependent ticks can still
interrupt cadence. The four resolution presets affect only upper 3D
rendering; at high presets the game keeps its 320×240 canonical target for
depth, pause captures and equipment preview.

The ARM64 `da9d639` build passed the asset-layout and Gfx audits. In Debian
ARM64/QEMU (llvmpipe, SDL dummy audio) the real ELF reached 100 logic updates
and exited cleanly at 320×240/20, 480×360/30 and 1024×768/60. A fourth run
opened the touch fallback, waited in settings, applied 480×360/30, resumed
and persisted both values. These checks show boot and configuration
behavior, not gameplay completion, target frame rates, or physical chords.

On the RG DS Plus (`7.2.7-banana`), temporary profiling exposed nonzero
`drm-engine-*` and `drm-cycles-*` for fragment and vertex/tiler. A GLES probe
rendered 600 draws to a 320×240 FBO with a finish after each draw, with three
alternated runs per mode at 200 MHz. Median time was 1,559.837 ms off and
1,570.981 ms on (+0.71%). This measures only that workload. The probe opened
the render node, then dropped to UID 65534 before initializing GL; the game
was not launched. Profiling returned to `0`. The overlay reports per-client
engine estimates; global GPU busy and physical panel FPS are unavailable.

Freeze the approved build before the donor cleanup in issue #2. That review
will trace the donor README's features, status, controls, settings and
diagnostics to native compiler/link inputs and call sites, distinguishing
source-only removals from actual runtime CPU, GPU or memory changes.

On the RG DS Plus, Luiz reported that 640×480 with `simple_ondemand` felt
stable in play. Fresh options and Restore Defaults now select 640×480;
existing explicit settings are respected, and 320×240 is still the fallback
if a larger render target cannot be created. The special-menu launcher
selects `simple_ondemand` for the run and restores the previous GPU governor
if it still owns that setting. This is a user-selected default, not a
controlled comparison of governor performance.

[miyoo]: https://github.com/cacuracaptors/oot-miyoomini/blob/main/port/miyoo/menu_miyoo.c
