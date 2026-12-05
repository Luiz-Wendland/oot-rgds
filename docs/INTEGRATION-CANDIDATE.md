# Integrated candidate — private local handoff

Historical Agent 6 handoff. For the approved build, current hotkeys,
resolution options and release work, start at [Approved baseline](APPROVED-BASELINE.md).

Branch: `integration/rgds-fidelity-menu-candidate-20261203`. Last runtime/test commit at handoff: `5b6e2d9a890823eabfa4228ea250f18e9c9f0583`.
All five source heads are preserved as merge parents; the earlier integration
`a698ac4b22547d1eb56de0f46b22668a1ca2d5af` and all agent branches remain unchanged.
Private build workflows, obsolete temporary-release references, and branch-specific
private build scripts were deliberately excluded. No ROM, extracted assets, save,
ELF or private screenshots have been published. This is NOT a release.

| Lote | Source HEAD | Integrated SHA | ROM-free CI at handoff |
|---|---|---|---|
| Validation base | `e7d91d68228021c8ed247ab48bf54f62090925b4` | `1af00e827ec1cacf990a24afa8faee5b89ba7bfd` | PASS run 47244701229 |
| 1 graphics | `5bc51b2456ac2614f65da6d82d0bbf31cfee10bc` | `4e30d497cd8ff9b2534a54fcb8373206d04e1ca5` | PASS run 47244739029 |
| 2 panel | `689fda0a418b6c6ab9b5ab794dc1f203e88ceb05` | `e34c5194ccf097249d42d2083d977bd933f533e5` | PASS run 47244749291 |
| 3 input/audio | `484e15686e8c32c7bf00a9033f8ba48438a82bcf` | `b98362b759e6d0953de4bd3c7cfd69b0099300ac` | PASS run 47244778218 |
| 4 settings | `7381c1e0e1f9b69617a71491a00875ea6f7cf4d0` | `c913e8102e46b65770dfe2453c76f5ca61b75ba3` | Pending run 47244992960 |
| 5 telemetry | `9b8d63a9d80777eb84c20786ad5a23c2269a9370` | `a0a333ddb73fdc66f5cf467706f2d715f6a736b4` | Pending runs 47245104321 / 47245104308 |
| Cross-agent review | All above | `5b6e2d9a890823eabfa4228ea250f18e9c9f0583` | Pending runs 47245324851 / 47245323034 |

These are point-in-time results, not a declaration that the latest runtime SHA has passed.
Consult Actions for the exact candidate SHA; the compile census is ROM-free and cannot
establish that the full private ELF links. AArch64 fixtures under qemu-user are not
a full-game QEMU test.

## Integration decisions and open gates

- Agent 1: keep RGB dither, fog, TLUT/tile samplers and transactional texture/cache
  work. Older handheld feedback was positive; no paired donor comparison, no full
  translucent post-blender quantization proof. Replay/renderer remain GLES ARM64.
- Agent 2: keep session-owned HUD, actual item/map textures, floor ownership and
  cached composition. Physical aesthetics are still partially faithful; map and touch
  behavior must be retested. Menu ownership must not leak C buttons, floor or page
  requests. Explicitly opening settings replaces the lower HUD until cancel/apply.
- Agent 3: retain audio and exact built-in GUID variants including `9e90ae0`, one
  A/Start latch, and guide:b10. The old ELF had audible audio but swapped A/B;
  physical A/B retest pending. F+Start only on recognized built-in mapping; F+X
  and F+Y are deliberately not shortcuts. F1/F2 identity remains unverified.
- Agent 4: open settings with F+Start, then use touch for category,
  option and APPLY/CANCEL;
  settings file is private data-dir/options.txt. Fast text and opening skip are
  TEST options, default off, explicitly opt-in only. Prior 1422895 failure remains
  OPEN. Agent 4 should investigate actual message/cutscene state and input logs.
  The four preset numbers and labels exist but no transactional render-target/viewport/
   canonical pause/depth implementation is connected: 320x240 ONLY. The dither
   master toggle is unavailable. DISPLAY > TOP SCREEN HUD controls the donor's
   upper HUD draw; targeting, dialogue and lower HUD exports stay intact.
   Menu style is a procedural approximation, not OoT-3DS parity.
- Agent 5: actual overlay registered after GLES creation; SETTINGS > PERF >
  PERFORMANCE OVERLAY > APPLY, default off, option persists. No environment override
  in this candidate. Samples once per second when on, separate upper compositor
  draw, no canonical capture or lower framebuffer changes. Stock Panfrost global
  GPU busy and physical panel FPS remain N/D. Per-client fragment/tiler estimates
  require readable counters and profiling; frequency is separate. No kernel change,
  no automatic sysfs write. Do not run the game as root. Optional read-only probe
  only by default; any profiling experiment requires explicit permission.

## Ordered donor stack and incremental local link

Pin: `2e5f586466b95fd64eb82914a1fc5e83e3de3f94` (`donor.lock`).
Order: 0001 through 0044 (0002 updated), 0045 TLUT, 0046 fog/RGB dither,
0047 tile samplers, 0048 texture stability, 0049 experimental dialogue/opening
(renumbered from agent 4's 0045), then 0093 and 0094 audio. Apply every numbered
patch exactly once in C locale. Never apply the updated 0002 on top of an
already applied different 0002 or apply both 0045 versions.

On a new clean pinned donor checkout, `tools/build_native.py` applies this exact
order; use the private verified USA 1.0 input and local BananaOS 0.6.0 ARM64 SDK.
MD5 compressed: `5bd1fe107bf8106b2ab6650abecd54d6`; decompressed:
`6829a16db1a34e8ce989847cd8da8d9a`. No network fetching of private input by CI.

For an existing private worktree, use the exact native source revision recorded
in the previous ELF's `[native-build]` provenance (not a guessed branch).
Reconcile old -> new donor changes in disposable worktrees, then apply only the
checked delta to the private donor. The script below refuses a worktree that
does not match the previous patch tree. Do not reset the private worktree.

```bash
set -euo pipefail
export LC_ALL=C
NATIVE=/absolute/path/to/oot-rgds-native
DONOR=/home/luiz/dev/oot-3ds-reference
WORK=/home/luiz/dev/oot-rgds-native-full
PIN=2e5f586466b95fd64eb82914a1fc5e83e3de3f94
OLD=<exact-previous-native-source-SHA> # replace with recorded SHA
test "$(git -C "$WORK" rev-parse HEAD)" = "$PIN"
tmp=$(mktemp -d)
mkdir "$tmp/old"
git -C "$NATIVE" archive "$OLD" patches | tar -x -C "$tmp/old"
git -C "$DONOR" worktree add --detach "$tmp/old-donor" "$PIN"
git -C "$DONOR" worktree add --detach "$tmp/new-donor" "$PIN"
for p in "$tmp/old"/patches/[0-9][0-9][0-9][0-9]-*.patch; do
  git -C "$tmp/old-donor" apply --check "$p"
  git -C "$tmp/old-donor" apply "$p"
done
for p in "$NATIVE"/patches/[0-9][0-9][0-9][0-9]-*.patch; do
  git -C "$tmp/new-donor" apply --check "$p"
  git -C "$tmp/new-donor" apply "$p"
done
git -C "$tmp/old-donor" add -A
git -C "$tmp/new-donor" add -A
oldtree=$(git -C "$tmp/old-donor" write-tree)
newtree=$(git -C "$tmp/new-donor" write-tree)
GIT_INDEX_FILE="$tmp/private-index" git -C "$WORK" read-tree "$oldtree"
GIT_INDEX_FILE="$tmp/private-index" git -C "$WORK" diff --quiet
git -C "$DONOR" diff --binary "$oldtree" "$newtree" > "$tmp/delta.patch"
if test -s "$tmp/delta.patch"; then
  git -C "$WORK" apply --check "$tmp/delta.patch"
  git -C "$WORK" apply "$tmp/delta.patch"
fi
make -C "$WORK" -f "$NATIVE/Makefile.native" -j8 native-elf \
  CC="$BANANA_CC" OBJCOPY="$BANANA_OBJCOPY" \
  SDL_CFLAGS="$BANANA_SDL_CFLAGS" SDL_LIBS="$BANANA_SDL_LIBS" \
  RGDS_ASSET_PLAN="$WORK/build/rgds-native-plan"
```

Replace OLD before executing; all SDK variables must point to the existing
private target toolchain. The scratch worktrees can be inspected and removed
separately after successful reconciliation. If the diff check fails, stop:
inspect local tracked differences, or use a fresh private build. No blind reset.
The 1–5 additions modify game code, native modules and test/build wiring, not
asset objects, spec groups or the asset manifest. Reuse the verified native
VROM plan if the previous private plan corresponds to the same donor and native
asset ABI. A missing/stale plan or layout audit failure requires regeneration
with `tools/build_native.py --stage elf` in a fresh isolated worktree. Never
ignore the final link audit. The source and asset plan hashes at boot identify
the actual tested ELF. This procedure itself has not been run on the private PC.

## Local full-game QEMU gate (after exact SHA CI succeeds)

Use an isolated AArch64 guest with matching glibc/SDL2/GLES3 runtime; no fake
BananaOS version. Start with a new `oot-rgds-native` data directory (not existing
saves). As described in PRIVATE-DESKTOP-BOOT.md:

```bash
RGDS_INPUT_TRACE=1 RGDS_SETTINGS_TRACE=1 \
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  ./oot-rgds-native.elf --desktop \
    --rom /absolute/private/baserom-decompressed.z64 \
    --data-dir /absolute/new/oot-rgds-native \
    --capture-tick 85 --capture-tick 330 --capture-tick 550
```

Use the documented RGDS_DESKTOP_INPUT script or a windowed GLES3 guest with
controller. The ticks are example capture points, NOT a proven input sequence;
pick actual menu ticks from local captures. Keep ELF, captures and saves private.

1. Boot: visible Nintendo + N64 3D logo and title, no fatal signal.
2. File select: create save A, reopen after restart and confirm original save UI.
3. Default options: original intro, two panels visible after save confirmation;
   lower HUD persists across cutscene and transient scene state. Touch items/map
   blocked in cutscene; no stale input or previous-save values.
4. Link's house -> outdoor Kokiri: actual movement, camera, A/B, Start, item
   and map/floor touch, pause/equipment, exit/re-enter. Compare matching donor
   scenes for texturing/fog/dither/decal, test no visible flashes or map corruption.
5. Open settings with F+Start, cancel, apply overlay by touch, verify only upper composition changes
   and settings survive restart; toggle OFF, confirm no overlay work when disabled.
6. Experimental separate run: enable fast text and skip only by explicit choice.
   Trace A while typing reveals current box and does not advance; release and
   press again to advance normally. Start skips only supported opening destinations
   through original transition. If either fails, preserve trace and return to
   Agent 4, disable option; do not claim a pass. Graphics presets beyond 320x240,
   dither master toggle is unavailable. Test TOP SCREEN HUD under DISPLAY and
   verify that it leaves the lower HUD and targeting reticle intact.
7. Inspect audio queue/nonzero PCM. Dummy audio is not audible output; a guest
   with real audio backend can test guest audio but still not handheld ALSA.
8. Reopen save B, verify no save A HUD/state leak; exit normally and recheck saves.
9. Report logic ticks, canonical/interpolated draws, missed deadlines, software
   swaps and p95/p99 separately; real 20 Hz logic/60 pose target, not a QEMU or
   physical FPS guarantee. Only device instrumentation can establish physical
   scanout. QEMU cannot verify Panfrost, physical touch, F1/F2 or physical audio.

After local private QEMU succeeds, a separate physical test can decide whether
to replace the previous playable ELF. Record each stage independently (CI, full
game QEMU, handheld); do not mark previous handheld failures resolved by merge.
