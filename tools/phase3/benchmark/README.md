# On-device Phase 3 benchmark harness

This directory contains the deterministic 3-map × 6-preset benchmark used for
the v1.1 physical validation on the RG DS Plus. It is a new harness built on
the Phase 3 runtime; it is not the lost historical `p21` binary and does not
emit synthetic `p21` markers.

## Matrix

- Kakariko Village (`spot01`, entrance `0x0DC`): NPCs, buildings, fog.
- Zora's Domain (`spot07`, entrance `0x153`): water, transparency and fragment load.
- Hyrule Field (`spot00`, entrance `0x0CD`): open field and distance.
- Presets: `320x240-60`, `480x360-60`, `640x480-30`, `640x480-60`,
  `1024x768-20`, `1024x768-60`.
- Per pass: direct scene boot from the in-memory debug save, tick-exact replay
  route (`routes/`), 200 neutral logic updates warm-up, 400 measured updates.
- The benchmark profile is `optimized` (SDL, shader/texture experimental flags
  off, exact GPU probe, audio-first, predictive budget off), with overlay on,
  filters off, dithering on, two panels, and GPU governor `simple_ondemand`
  (restored after the suite).

## Device layout

The source files are intended to be placed inside the installed experimental
package on the RG DS:

```text
/data/roms/ports/Ocarina of Time - Benchmark Suite.sh
/data/roms/ports/oot-rgds-plus-1024-phase3/bench/
  bench-game.elf              # sealed benchmark-capable Phase 3 runtime
  bench-recipe.json
  run_suite.py
  routes/
  oot-rgds-native/            # private cache/data prepared from the user's ROM
```

`bench-game.elf`/`bench-recipe.json` are private build outputs and are not
committed. The launcher is available in the BananaOS Ports menu; the same
suite can be triggered over SSH through BananaOS's `/run/banana/launch` hook.
It writes only bounded text logs and a summary ZIP under `bench/results/`;
canonical saves live in the main package and are not touched.

## Results (RG DS Plus, BananaOS 0.8.1)

18/18 passes valid. Host logic and host swaps per second measured in the
400-update window (not measured panel FPS):

| Preset | Kakariko | Zora's Domain | Hyrule Field |
|---|---:|---:|---:|
| 320×240/60 | 19.74 Hz / 59.10 | 19.79 / 59.22 | 19.81 / 59.38 |
| 480×360/60 | 19.61 / 58.83 | 19.58 / 58.58 | 19.73 / 59.15 |
| 640×480/30 | 19.92 / 29.87 | 19.88 / 29.67 | 19.87 / 29.80 |
| 640×480/60 | 18.72 / 56.16 | 17.07 / 51.06 | 18.99 / 56.95 |
| 1024×768/20 | 19.85 / 19.85 | 19.86 / 19.86 | 19.85 / 19.85 |
| 1024×768/60 | 13.53 / 39.77 | 11.36 / 26.91 | 12.39 / 35.72 |

The full report is in `reports/PHYSICAL_BENCHMARK_REPORT.md`, with tabular
evidence in `reports/evidence/bench-phase3-physical-summary.tsv` and `.json`.
