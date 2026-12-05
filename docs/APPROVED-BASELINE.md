# Accepted RG DS Plus baseline

**Build tested and accepted:** `da9d639` (`OoT-Special-Menu`), AArch64 ELF
SHA-256 `fb3442c4f01fb2968ed04a9252f0105bbbb1c9b263ad21e5db4b82902dc10eb6`.
Keep this binary and `8566d4f` private as comparison builds. The physical
session was on BananaOS 0.6.0, kernel `7.2.7-banana`; Luiz reported that
**640×480 with `simple_ondemand` felt stable and good to play**. This is
acceptance of the playable foundation, not completion of every requested
feature. `89f4da6` makes that combination the default for new settings and
the game launcher; it is a follow-up, not the physical test SHA.

## Last recorded session

| Evidence | Result and limits |
| --- | --- |
| Launch and exit | The diagnostic launch used UID 65534, GLES on Mali-G52/Panfrost and SDL ALSA. The game completed 3,977 logic updates with `failed=0`, `platform_failed=0`, and launcher exit `0`. At 20 Hz this is about 199 seconds of nominal simulation; it does not give elapsed wall time. |
| Settings | The log shows the menu opening and applying options. F1/Start and F2 are mapped from separately observed evdev events; see [hotkeys](BANANAOS-PORT-HOTKEYS.md). The recorded log does not tag every physical chord or prove every touch action. |
| Frame pacing | In several 100-tick windows, host swap requests reached 57–59/s; some slower windows were about 51–54/s. Windows crossing the settings pause are not comparable. Average host swap call time reached about 7.5 ms in one slower window, versus about 1.2–1.3 ms in later faster windows. This suggests investigating swap/presentation timing; it does not prove bottleneck or physical scanout FPS. |
| GPU | Roughly four seconds sampled at 800 MHz: ~40% fragment and ~7% vertex/tiler for active DRM client 25. Two descriptors shared that ID; client 26 was idle. These are estimates for separate engines of one client. The overlay's multiple-client ambiguity rule can report N/D despite valid raw samples. No matched comparison of governors was captured; do not assign the 800 MHz sample to the accepted `simple_ondemand` configuration. |
| Audio | ALSA opened and the game queued nonzero PCM. The final audio log recorded 68 empty-queue observations and zero submission drops; this does not certify uninterrupted audio. |
| Diagnostic cleanup | The launcher recorded restoration and `profiling=0`. The separate synthetic 320×240 Panfrost probe measured +0.71% median draw time for its workload only; it is not an in-game overhead result. |

Source: the previously inspected physical launcher log and raw fdinfo
samples, plus the player's report. Keep raw logs, ROM, ELF, saves and
captures out of Git. The device was not used for a new run in this review.

## Why this line is the foundation

The earlier branches proved individual subsystems. This revision put them
on the same native runtime and ran that combination on the device. These
specific design choices explain what the build preserves; they do not
attribute subjective smoothness to one switch or claim performance causality.

| Code path | What to protect during cleanup |
| --- | --- |
| `Makefile.native`, `tools/native_asset_pack.py`, `port/native_vrom.c` and the donor ABI patches | The original game's linked code runs as AArch64 with checked VROM and Gfx address tables. Asset layout, N64 command widths, endian conversion, audio DMA and SRAM remain native contracts even when code still has donor-era names. |
| `port/banana_game_loop.c`, `port/frame_clock.c`, `port/gfx_rgds_gles.c` | A single donor walk per tick records geometry for the actual intermediate poses. A fixed canonical 320×240 color/depth path supplies pause captures and preview even when the upper presentation target runs at 640×480. The lower panel does not share that render size. |
| `patches/0051-donor-native-interpolation-frustum-cull.patch` (`8566d4f`) | Only reject world geometry when it is outside all replay poses; avoid the canonical guard band discarding an admitted triangle again. Before/after ROM-free regression covered triangle and `G_CULLDL` rejection. No blanket culling bypass and no documented matched physical A/B or universal pop-in fix. |
| `port/banana_platform.c`, `port/banana_hotkeys.h`, `port/rgds_panel.c`, `port/rgds_settings*.c` | SDL handles the built-in pad; the separately identified F2 evdev device is read without grabbing. The menu owns touch, pauses simulation/PCM, and saves settings before activating them. The lower HUD is per-save, and display ownership is separate from permission to send gameplay touches. |
| `port/banana_audio.c`, native game/audio task shim | PCM16 is queued through SDL to ALSA; retain the queue boundaries, DMA validation and normal SRAM shutdown path. |

## From approved build to first release

Use the baseline to improve the game, rather than treating older experiments
as competing product lines. Keep one active OoT line. Classify old branches,
PRs, workflows and shared consumers before archiving them through [issue
#2](https://github.com/Luiz-Wendland/oot-rgds-native/issues/2) and the
[cross-repository ledger](UNIFICATION-LEDGER.md). Historical
evidence is useful; old instructions should not be active entry points.

The release blocker is distribution: the current private ELF embeds game
data. Follow [the consolidation gates](DONOR-CONSOLIDATION.md) for the empty
runtime, player-side USA 1.0 extraction, provenance/license and archive
checks, and clean installation. Validate changed behavior with focused
regressions as it lands; repeat physical checks for the release candidate
when a device is available. Do not reopen already accepted playability
as a prerequisite for ordinary gameplay work.

## Documentation map

- **Current:** [README](../README.md), this acceptance record,
  [release validation](VALIDATION.md), [hotkeys](BANANAOS-PORT-HOTKEYS.md)
  and [consolidation](DONOR-CONSOLIDATION.md).
- **Technical runbooks:** [private build](NATIVE-BUILD.md),
  [QEMU](PRIVATE-DESKTOP-BOOT.md), [ABI](NATIVE-ABI.md),
  [VROM/asset packing](NATIVE-ASSET-PACK.md), [game loop](NATIVE-GAME-LOOP.md),
  [interpreter](DONOR-P0.md), [replay](DONOR-REPLAY.md),
  [panel hooks](DONOR-PANEL-HOOKS.md) and [fixture contracts](../contracts/README.md).
- **Historical observations:** [integration audit](INTEGRATION-AUDIT.md),
  [Agent 6 handoff](INTEGRATION-CANDIDATE.md),
  [local trial chronology](LOCAL-CANDIDATE-VALIDATION.md),
  [panel](AGENT2-PANEL.md), [input/audio](AGENT3-INPUT-AUDIO.md),
  [controller](AGENT3-PHYSICAL-INPUT-INTEGRATION.md),
  [Miyoo study](AGENT4-OOT-MIYOO-OPTIONS.md) and
  [GPU investigation](AGENT5-GPU-UTILIZATION.md). Their old capability
  lists and test results apply to the SHAs named there.
