# P2 GPU bottleneck probe — physical acceptance only

This is a measurement candidate, not a claimed speedup. It retains the
exact renderer by default, including the issue #6 preparation fix.
Issue #7's predictive frame budget is now explicit opt-in; audio-first,
render resolution, two displays, interpolation, and clocks otherwise
retain their prior behavior.

## Four controls in one ELF

Select RGDS_P2_GPU_PROBE before process startup. A context never changes
modes during a run. An absent variable means exact; unknown values fail.
The three diagnostic modes intentionally change visible upper pixels.
They do not change the immutable record, geometry, draw order, blending,
lower panel, 320x240 canonical replay, canonical color/depth consumers,
or equipment/preview/logo passes. Use an isolated test installation.

| Mode | Presentation behavior |
| --- | --- |
| exact | Unmodified material and DEC shaders. |
| flat-rgb | Replace only the final RGB output with neutral gray; retain alpha, rejection, depth, blending and DEC. The linker may eliminate RGB-only calculations/samples. |
| dec-alias | Remove shader DEC depth sampling/comparison but retain the existing color-only alias FBO transitions and all geometry. |
| dec-main | Use the same unchecked DEC shader, keep the main FBO, and disable fixed-function depth tests for these read-only DEC draws. Normal draws restore their ordinary depth state. |

Only resolution presets 480x360, 640x480 and 1024x768 use the diagnostic
upper presentation variants. The canonical 320x240 renderer is exact in
every mode. Warm shader caches before measuring: the first presentation
of a new variant can compile/link a shader. The mode is logged as
[p2-gpu-probe] at context creation. No new GPU synchronization or timing
query is inserted into the render path.

## Physical procedure

Use the existing isolated Ports test entry, with the candidate ELF and
matching recipe/scripts from the same ZIP. Preserve the old installation
and saves. Do not copy the existing cache into a new candidate. Finish
reconstruction once and warm the exact same checkpoint/route for each
mode. The original older ELF is E0 only if its identity is known; an
archived ZIP from a different ELF is not an exact baseline.

From the directory containing the isolated entry, launch:

    RGDS_P2R_BUDGET=0 RGDS_P2R_AUDIO_FIRST=1 RGDS_P2_GPU_PROBE=exact bash 'Ocarina of Time - Prep Test.sh'
    RGDS_P2R_BUDGET=0 RGDS_P2R_AUDIO_FIRST=1 RGDS_P2_GPU_PROBE=flat-rgb bash 'Ocarina of Time - Prep Test.sh'
    RGDS_P2R_BUDGET=0 RGDS_P2R_AUDIO_FIRST=1 RGDS_P2_GPU_PROBE=dec-alias bash 'Ocarina of Time - Prep Test.sh'
    RGDS_P2R_BUDGET=0 RGDS_P2R_AUDIO_FIRST=1 RGDS_P2_GPU_PROBE=dec-main bash 'Ocarina of Time - Prep Test.sh'

Start with Zora's Domain, 640x480, target 60, fixed checkpoint/camera/route,
same governor, overlay, dithering, filter, power state, and temperature
range. Keep the existing DRM engine profiling setup consistent across
runs (if available, use the established reversible procedure; no kernel
changes). Warm each mode, then collect at least three complete 100-update
windows, without entering menus or changing presets. Alternate exact with
the diagnostic controls, repeat if the apparent gain is within run-to-run
variation, and copy launch.log after each run before rotation. If a mode
already reaches the 60 cap, also compare 1024x768/60 for headroom, using the
same route and all settings. Do not export ROM, save, cache, or assets.

Use wall time per logic update, host swaps/s, logic Hz, fragment engine
activity/cycles if available, swap and draw timing, CPU and audio. Record
GPU frequency and temperatures. Per-pass query attribution from issue #4
is not a valid GPU timing decomposition; swap time is not GPU time.

## Interpretation

- exact vs flat-rgb: tests removable RGB-only shader work. Alpha-dependent
  filtering remains, so a small gain does not exclude texture/alpha costs.
- exact vs dec-alias: removes the actual DEC sampling and rejection; may
  change the number of surviving fragments and dependency submission.
  Not an isolated measure of FBO switching.
- dec-alias vs dec-main: same unchecked DEC color, alpha, and geometry;
  isolates the alias transition path without the real depth read. It is
  not proof of the exact DEC dependency cost with real depth sampling.
- Check the original material/draw census, pose counts, and alias
  entry/exit counters. A meaningful gain must exceed paired run variation,
  with 20 Hz logic and unchanged requested resolution/presentation target.
- No probe output is acceptable for a fidelity release. Implement an
  exact optimization only if a measured signal justifies it. If none
  is significant, stop this optimization round instead of speculative
  rewrites.

## Host gate

Synthetic GLES fixtures compare all three poses, complete canonical RGBA
and D24, unchanged lower pixels, immutable draw/triangle/upload/merge
counts, alpha preservation in flat-rgb, exact native-resolution output and
pixel equality of the two unchecked DEC controls. Existing reference
pixel tests remain required. Host approval is not physical performance
approval.
