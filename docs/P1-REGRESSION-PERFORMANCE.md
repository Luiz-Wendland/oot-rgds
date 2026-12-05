# P1.6 — Integrated regression and measured cost

Production revision: `03a693447a33bef1f8a0731459d31709471a67d0` (P1.5), comparison baseline
`af1fcbe7a18aca7118ee6846097cee34238d2af8` (P1.4). The P1.6
commit changes only fixtures, reporting, workflow and this document;
the private production full-link run 47465911281 continues to validate
the frozen P1.5 source, not this test-only commit.

## Already observed (exact P1.5)
- [Visual CI 47465835317](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47465835317)
  passed actual donor GBI/GLES geometry, original interpolation tags,
  skinned vertices, culling, asymmetric textures, all three poses,
  pause/preview, S2DEX background, Lens, TMEM overlap, CI palettes, fog,
  dither, cache rollover, depth and stacked lower composition.
- [General CI 47465835300](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47465835300)
  passed host regressions (including exact 5-bit filter CPU oracle) and
  partial ARM64 census. The census is not a complete game link.
- Miyoo reference algorithms are pinned in P1-DEPTH, P1-FOG-CLIP,
  P1-COMBINER, P1-BLENDER-COVERAGE and P1-TMEM. Comparisons are synthetic
  algorithm and pixel fixtures, not live screenshots from either retail
  port. No device fidelity or performance claim.

## Paired measurement
The new workflow checks out the two immutable production revisions and
the same pinned donor, applies each exact stack, compiles each with the
same benchmark fixture, and measures 3 cases x 3 trials per revision:
warm point, warm three-point, and 16 unique textures per update (cache
churn). A trial executes 8 warmup updates then 32 measured updates /
96 real poses with the lower panel composed. The donor API wrapper counts
texture uploads and bytes, texture selections, shader creation and
lookup. Renderer counters cover geometry bytes, batches, state calls,
draws, triangles, compositions; assert one GBI walk / record per update,
three poses, no per-pose geometry/texture uploads or shader creation, no
incidental readbacks, resident warm cache and actual churn. Host
record/pose/tick times, total process CPU and wall time are diagnostic,
with one drain at end, not device GPU time. Report exact counters and
median trial results, no arbitrary speed threshold on shared CI.

## Physical acceptance (blocked until private approved package)
Use the exact independently approved candidate, the same save and
scene, native 320x240, 60 mode, both screens active and interactive,
stock BananaOS 0.6.0 GLES/Panfrost. Capture 3 matched 60-second trials
per scene after warmup: Kokiri spawn/camera, outdoor fog + decals/shadows,
water/transparency, pause equipment/Lens and dungeon map/touch.
Compare same camera, lighting, save and scene with the pinned reference
ports where available; separate real scene differences from synthetic
fixture results. Do not claim screenshot parity without matched captures.
Record game logic rate (20 Hz), distinct draws, swap requests, p95/p99
intervals, dropped intermediate poses, missed deadlines, CPU, temperature,
GPU fragment/tiler estimates and availability. Report global GPU N/D
if stock driver does not expose verified busy/total, never substitute
clock or add the two engines. See AGENT5-GPU-UTILIZATION.md for existing
read-only telemetry and authorization requirements for profiling.
Test without any forced kernel or governor changes; no QEMU/Vulkan.

Acceptance is physical gameplay, both screens and touch, stable cadence
near 16.67 ms with no sustained missed deadlines/dropped intermediate
poses in matched scenes, correct graphics and audio. Synthetic host
timing cannot approve 60 FPS. Any new production change requires
fresh full-link and package provenance evidence. No release or ZIP approval.
