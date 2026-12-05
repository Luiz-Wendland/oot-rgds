# First-run asset preparation UX audit — before design sign-off

Scope: source review of tools/prep_ui.py, prepare_rom.py, prepare_native.py,
native_romfree_auth.py, prep_storage.py and run-oot-banana.sh at 9871432.
No device screenshot or timing measurements in this review; no visual
implementation or approved design changes. This is a separate gate before
moving beyond P2, not a change to rendering or the ROM-free recipe.

## Findings

- The two panels are nearly identical dark bordered boxes; the upper panel
  repeats machine state/ROM ID/cache instead of establishing identity and
  explaining first-run setup. The lower panel has raw uppercase stage
  strings and a single progress bar, no distinction between completed,
  current and upcoming steps. Font is uppercase 5x7, unsupported glyphs
  become spaces; clipping is fixed character counts, not measured text.
- Global percentages are arbitrary phase weights (ROM 10–45, bundle
  48–96, then 100). Segments/ranges are counted rather than work weighted;
  a slow range, validation or final disk commit can look stalled.
  Callbacks fire every 32 ROM segments / 24 bundle ranges and only at
  completed work. Do not interpolate fictional percent or ETA.
- Cache and dependency verification happens before the first visible
  status (except interrupted recovery). Quiet valid-cache launch is
  intentionally valuable, but slow verification should have a bounded
  feedback policy. There is no distinct visible final verification/write
  stage; the 100% label must be tied to successful publication.
- Each lit glyph pixel calls scissor, clear color and clear through
  ctypes. At every callback, both panels are completely redrawn and
  swapped. This is CPU/driver overhead, not a measured first-run GPU
  bottleneck. Prefer cached bitmap glyphs or software-composed pixels,
  dirty updates, bounded refresh; never interfere with the preparation
  transaction or require extra device dependencies.
- Dual panel selection checks h==1536 from the display mode, not actual
  drawable or explicit stacked-layout contract. Validate real dimensions
  and per-panel aspect ratios; preserve single-panel fallback.
- Error screen has useful retry/exit states, but mouse actions accept
  either entire half of the lower panel, not visible button rectangles.
  SDL_CONTROLLERBUTTONDOWN reads byte 16, while SDL2 controller button
  is at offset 12 (verify with SDL headers/fixture); the code also lacks
  explicit controller-open handling. Check RG DS Plus button mapping,
  keyboard, touch scaling, quit and event pumping during busy stages.
- Keep ROM USA 1.0 verification, offline reconstruction, space checks,
  safe atomic cache publication, interrupted-run recovery and save
  protection. Do not publish ROM/derived assets or bypass validation.
  Make errors actionable in user-facing text, with technical reasons
  retained in launch.log.

## Design discussion, not yet approved

Upper: understated game identity, first-launch explanation, one-time
local setup and clear safety guidance. Lower: current human-readable
stage, real completed/total work where available, overall stage list,
elapsed time and active/indeterminate indicator for unknown-duration
work; final readiness only after success. Normal cached launch should
stay silent or brief. Prefer the existing Zelda UI visual identity over
a generic dashboard. Preserve both screens and 4:3 layout. No fabricated
ETA; no game art supplied by the repository.

## Acceptance before moving past P2

Agree on layout, typography and copy before editing production UI.
Capture deterministic fixtures for first install, valid cache, ROM-only
and bundle-only repair, slow verification, interrupted preparation,
bad ROM, low storage, I/O error, retry and exit. Verify at actual
stacked and fallback drawable sizes; test touch and controller hitboxes.
Instrument callback cadence, UI draw overhead and final publication;
measure on device with the final P2 campaign, not an additional
intermediate test request.

## Approved implementation

User approved the green/gold two-panel direction. Implemented a pure
640x480 RGBA panel layout, compact mixed-case bitmap alphabet and
original geometric emblem (no proprietary assets). Upper explains local
one-time setup; lower lists the four stages, completed/reused steps,
actual segment/range counts, elapsed time and an indeterminate moving
segment only when no count is available. No estimated completion time.
Preparation runs on a worker while SDL/GLES stays on the main thread.
Quiet valid-cache start stays invisible if verification finishes quickly;
slow checking shows feedback after 0.6 s. Progress callbacks per completed
segment/range, visual refresh coalesced to the changing state/quarter-second
activity, log throttled. READY only after verified atomic publication and
marker removal. Busy quit is deferred until the transaction finishes.
Actual drawable aspect-fit, one GLES texture per panel, dirty uploads and
fullscreen triangles replace per-glyph GL clears. Exact error hitboxes,
SDL2 controller button byte 12, physical mappings and controller handles;
headless fallback remains. No changes to trusted hashes, package format,
save paths or ROM-free generation semantics. New deterministic screenshots,
mocked transaction/cache cases and real desktop SDL/GLES pixel gate.
Physical RG DS Plus display and timing acceptance remains pending P2.11.

Public first-run UI and consolidated donor gate 47545150844 passed.
Follow-up: cache the immutable upper image in CPU memory, coalesce busy
draws at 4 Hz (except real transitions/resizes), keep independent
activity dots visible during determinate-but-slow work, and move the
step count clear of the divider. Measured progress remains untouched
by animation. Follow-up CI and physical device acceptance pending.

## Physical report and corrective scope

P2 candidate 7db4f8c: user saw the upper initial panel, no lower
progress, and the initial screen on relaunch. Do not treat host
screenshots as hardware acceptance. Source comparison identified a
concrete missing integration: unlike banana_platform.c, preparation
never released BananaOS's /run/banana/panel-off policy after opening
a stacked drawable. The old upper panel was static and hid all live
status. Also the 0.6-second quiet-cache timeout showed a first-time
screen during ordinary cache validation. These are confirmed code
defects; their exact contribution to the physical report awaits the
actual launch.log and retest.

Hotfix: mirror the game's strictly scoped marker validation and one
backlight-power write after stacked context initialization; no forced
brightness or mode setting. Log actual display geometry, policy
result and first swap. Mirror real status/progress/errors on upper,
retain the complete lower layout. Restore silent cache-hit launches
even for slow validation, clear interrupted marker only after
validated cache, serialize cooperating setup sessions before recovery
or temp cleanup. No changes to trusted hashes, recipe, runtime ELF or
save format. New regression covers marker absence, invalid marker,
missing backlight, successful one-shot release and actual successive
dual framebuffer draws at 640x960 and 1024x1536. Device scanout is
still not certified by Mesa host tests.

## Reopened physical cold-start gate (P2.R.UI)

The user reports lower progress still absent and upper insufficient
during cold generation with the 049977d hotfix. The earlier physical
issue #5 session has a valid-cache hit, so it cannot certify cold
preparation or scanout. No device access in this development session.
Confirmed code weaknesses: inherited EGL_PLATFORM=surfaceless could
skip setup even on BananaOS; the only backlight policy attempt was
before first swap; upper determinate status could remain static
through long blocks. Correct these without changing assets or recipe.
Upper always shows real stage/count/bar, independent activity and
elapsed time; no fake percent. Recheck the strictly validated
firmware marker once at first actual swap, after context attempt;
log geometry, result and power readback. No guessed backlight device,
repeated power writes, kernel or brightness changes. If no marker
exists, no power write; firmware behavior still needs device evidence.
Host GLES snapshots now include independent upper/lower files and
a dark-lower conceptual crop; actual GLES swap fixture mocks only
the policy. They are NOT photographs or physical scanout evidence.

Use tools/prep_device_probe.py on the RG DS Plus with the game closed.
It pins 049977d ELF and prep UI/view Git blob hashes (or explicitly
select candidate), creates a new sibling test root for each run, uses
the installed ROM/ELF/recipe read-only, runs real preparation and
game with explicit isolated data directory, then warm prep and main
input hash comparison. The main ROM, cache/config/saves/logs are
not written by the script. Never upload the generated test cache or
entire session directory. The test label lower-on/lower-off records
the observed starting condition; the probe does not set sysfs power.
Use the firmware controls to establish each starting condition.
Record photos of both screens during preparation and after handoff;
collect launch.log and report.json only. Direct diagnostic entry
does not itself reproduce every frontend launcher policy; if the
failure is frontend-specific repeat through an isolated Ports copy.
Physical gate remains open. Keep original hotfix available for A/B.

## P2.R.UI — align with simplified Mario and real Ports handoff

Reference Mario experimental/rgds-rom-later at
9eed9f31e732f7a97cab19e51ce6faf6c83171d5, firstboot_loading.c and
Super Mario 64 Two Screens.sh. Older test branches retain the
checklist; the selected reference is the simplified layout.
Both use the exact same font header blob
7819ad92bd05d9e53b54b488b63e2f7fdff6b707. Python embeds its glyph
alpha/width/offset arrays, verified against the existing header;
logical 320x240, outer card (10,10,300,220), inner (20,66,280,148),
bar (28,137,264,13), title/actions 2x when they fit, count in
the same position as Mario. Zelda gold/green palette and Triforce
badge. Upper ALWAYS renders primary progress, including when lower
is on. Lower shows current action, real phase-local count/bar and
heartbeat; no timer, offline, checklist, overall percentage or
second progress domain. Indeterminate bar never implies completion.
Existing error details and Retry/Back controls on both panels, same
Mario button geometry; controller/touch retained. Warm verified cache
keeps existing silent path. No change to reconstruction or recipe.

The old OoT launcher did not call the actual firmware helper used
by Mario. Now source /usr/libexec/banana/one-panel in a subshell,
invoke one_panel_dark top and one_panel_restore before prep and
after successful prep teardown, with the same failure handling and
BANANA_SECOND=0 opt-out. Read-only power/brightness logs before and
after, never assume power readback proves physical visibility.
Retain bounded UI marker fallback. Host shell fixture uses a fake
helper, not physical backlight. No kernel/sysfs brightness writes
added by OoT itself.

Actual Ports test (game closed, separate candidate ZIP extracted):
python3 tools/prep_ports_probe.py setup --ports /path/to/ports --candidate /path/to/unpacked
This makes exactly oot-rgds-plus-prep-test and a new "Ocarina of
Time - Prep Test.sh" entry; copies only the audited launcher,
prep scripts, recipe, ELF, notices and a separate local ROM copy.
No save/cache/config copied and no overwrite of a previous test.
Open through Ports with lower initially dark; record physical photos
of both panels during cold prep and after gameplay starts, exit,
open SAME entry again, verify no loading UI; then
python3 tools/prep_ports_probe.py report --ports /path/to/ports
Log-only report checks main input hashes, cold commit/handoff and
warm cache skip/handoff. It cannot certify panel visibility.
Attach launch.log, probe-report.json and physical photos to issue #6;
never attach test dir, ROM, cache, saves or ELF. Host snapshots
remain separate. Physical test pending, no new ARM64 build.

Follow-up: eliminate repeated indeterminate status text. Scope the
symlink restriction to the diagnostic entry, preserving ordinary
launcher compatibility. Evidence requires an isolated cold UI swap,
reconstruction commit, handoff and normal exit, followed by a
distinct later warm cache hit/handoff and normal exit with no setup
swap. Reverse-order or failed warm sessions cannot pass. Still no
physical acceptance from logs alone.

## R.A.2 isolation review

The isolated Ports entry now validates the complete test tree before
mkdir, log rotation or preparation. Reject symlinked roots and any
nested symlink (including dangling links), multiply linked regular
files, special files and detectable nested mounts. Test only; normal
Ports paths remain compatible. This is a preflight for accidental
aliases, not a security sandbox against concurrent filesystem changes.
Snapshot of main data must not silently skip links or unreadable
directories: fail closed on uncertifiable inputs. Test the actual
launcher against synthetic main sentinel data and each alias; no
creation of the test log on rejected input. Physical gate still open.


## P2.R.UI physical feedback follow-up (issue #6)

The physical cold-start test of af161d3 on BananaOS 0.6.0.1 confirmed
both panels restored and a successful warm cache hit. The remaining
defect is duplicated progress. This supersedes the earlier policy of
always displaying progress on the upper panel. The pinned Mario
reference uses a cover above live progress, with a conservative
fallback when the lower panel is not known to be visible.

The preparer now reads the DSI-1 device-tree backlight phandle and
requires a unique matching backlight with bl_power=0 and positive
actual_brightness before selecting the Zelda cover. Missing, malformed
or ambiguous data remains unknown; a firmware panel-off marker or an
unlit panel keeps the upper progress visible. The read-only probe is
bounded to one per second with an immediate recheck after the existing
first-swap restore. Visibility changes invalidate the UI render key
even if the worker has not advanced. Errors retain both panels and
Retry/Back controls. The launcher, game runtime, ROM recipe, cache
format, scheduler and GPU settings are unchanged.

The public prep-only repack now pins the exact af161d3 ELF/recipe and
package/link receipt hashes from run 47556889010, not the older P2
runtime. No ARM64 rebuild or SDK download is necessary. Host fixtures
check the actual upper/lower pixels and visibility transitions;
physical photos and a cold/warm retest remain required before closing
issue #6. Issue #7 (performance) is intentionally separate.
