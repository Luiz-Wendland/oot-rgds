# Agent 5 — GPU utilization on RG DS Plus

GPU utilization is the primary metric; clock is complementary. Device evidence:
[issue #1 comment 7397825390](https://github.com/Luiz-Wendland/oot-rgds-native/issues/1#issuecomment-7397825390).
The tested d883479 overlay already reads per-client engine counters. The
physical kernel was 7.2.7-banana, with profiling=0. No engine counters were
present. The updated overlay labels busy time, peak-relative estimates, clocks and per-client GPU buffer memory separately.

## Current BananaOS 0.6.0 (no firmware replacement)

In a separate root SSH shell, while the game runs with its overlay enabled
(candidate: bottom SETTINGS > PERF > PERFORMANCE OVERLAY > APPLY, or private
options.txt overlay=1; old standalone ELF: RGDS_PERF_OVERLAY=1), temporarily
set the confirmed device attribute only if the user authorizes profiling:

    printf '1\n' > /sys/class/devfreq/fde60000.gpu/device/profiling

After the test, restore the previous value (0 in the user's report):

    printf '0\n' > /sys/class/devfreq/fde60000.gpu/device/profiling

The safer helper tools/agent5-panfrost-probe.sh records the original state
and restores it on ordinary exit, HUP, INT or TERM:

    sh agent5-panfrost-probe.sh --profile GAME_PID 60 > pf-on.log

Do not run the game as root merely for telemetry. The sysfs setting is
device-wide; it changes profiling for all Panfrost clients. The helper
requires root only in the separate SSH shell and acquires an experiment
lock. Power loss/SIGKILL cannot execute the cleanup trap; restore manually
if needed. No writes are made in --read-only mode. Use the same scene and
save for paired profiling OFF/ON comparisons. The driver charges elapsed
queued-to-completed job time to fragment and vertex-tiler separately.
The percentages are estimates of charged time / elapsed time, not exact
hardware occupancy. Reject invalid, reset, ambiguous or over-100% samples
instead of clamping; never sum the two engines.

## Global driver busy percentage

The firmware's [v0.6.0 Plus defconfig](https://github.com/JorreFog/BananaLinux/blob/v0.6.0/buildroot/configs/banana_rgds_plus_defconfig)
pins Linux v7.2.7. The release lists no patch to Panfrost itself.
The pinned [fdinfo code](https://github.com/gregkh/linux/blob/v7.2.7/drivers/gpu/drm/panfrost/panfrost_drv.c#L745-L778)
only emits engine times and cycle counters when profiling is active.
The pinned [devfreq accounting](https://github.com/gregkh/linux/blob/v7.2.7/drivers/gpu/drm/panfrost/panfrost_devfreq.c#L15-L92)
tracks whether there is at least one busy job and resets governor statistics
after each poll. Ordinary sysfs does not expose the busy/total pair.
The devfreq tracepoint exists in source, but the release base config has
CONFIG_FTRACE unset; availability at runtime has not been demonstrated.
Unstable hardware performance-counter ioctls require opt-in, can force GPU
power on and perform cache-clean/dump operations. They are not a safe
default source for this low-end overlay.

**Scope decision:** stock BananaOS only. No kernel/module patch, firmware replacement, custom sysfs ABI, governor change, or unstable performance-counter ioctl. Global GPU utilization remains N/D because the installed driver does not expose a verified global busy/total counter. The per-engine measurements below remain available with the existing profiling switch, subject to device validation.

## Acceptance

1. Existing ELF, profiling OFF: engine percentages N/D.
2. Existing ELF, profiling ON: changing fragment/tiler percentages when
   readable; independent two-sample fdinfo comparison. Restore previous mode.
3. New ELF, profiling ON: separate labeled per-client engine estimates,
   current/max GPU MHz, GPU buffer memory, global N/D on stock firmware.
4. Compare same-scene overlay OFF/ON and profiling OFF/ON (three 60-second
   trials), actual draw/swap rates, p95/p99, missed deadlines and CPU load.
   No such paired physical measurements have been supplied yet.

## Additional driver metrics (all read-only)

- GPU GAME EST F/T = time charged per fragment/vertex-tiler engine divided
  by wall time. Separate, per-client estimates; not additive.
- GPU PEAK EST F/T = delta drm-cycles divided by delta wall seconds times
  stable drm-maxfreq for that same engine, following
  [DRM usage-stats](https://github.com/gregkh/linux/blob/v7.2.7/Documentation/gpu/drm-usage-stats.rst).
  This is a peak-frequency-normalized estimate (not the same as active time).
  It inherits Panfrost's job queue/IRQ approximation. Never derive it from
  a single frequency reading. Missing, reset, changing max or >100% = N/D.
- GPU MHZ NOW/MAX = verified Panfrost devfreq cur_freq (fallback matching
  client drm-curfreq) and driver drm-maxfreq. Neither represents utilization.
- GPU MEM MIB RES/TOT, ACT/SHR, PURG = resident/total requested/active/shared/
  purgeable GEM buffer sizes for the same unique DRM client, from the exact
  drm-*-memory keys. These are overlapping categories, not additive or
  dedicated VRAM on the shared-memory RK3566. Missing keys are N/D, not zero.
  See [drm_show_memory_stats](https://github.com/gregkh/linux/blob/v7.2.7/drivers/gpu/drm/drm_file.c#L883-L962).
- The expanded bitmap remains cached with a one-second collection interval
  and one GLES composition draw. Actual physical overhead is still pending.

## Dynamic Resolution (Section 21)

- **Status:** Intentionally deferred pending physical RG DS Plus frametime and
  GPU utilization measurements across paired scenes. Fixed internal resolution
  presets (`320x240`, `480x360`, `640x480`, `1024x768`) remain in place.
