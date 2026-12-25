# Physical benchmark report — Phase 3 / v1.1 candidate

Executed on the RG DS Plus (`board=rgds-plus`, BananaOS `0.8.1`) with the new
Phase 3 benchmark harness on the physical handheld, two stacked panels
(`1024×1536` drawable, Mali-G52 / Panfrost). Profile: `optimized` (SDL,
`RGDS_P3_SHADER_EXACT=0`, `RGDS_P3_TEXTURE_CONST=0`, `RGDS_DISPLAY_KMS=0`,
exact GPU probe, audio-first, predictive budget off). Overlay on, filters off,
dithering on; GPU governor `simple_ondemand` during passes and restored to
`performance` afterward.

Protocol: direct in-memory debug-save scene boot, tick-exact route replay, 200
warm-up updates and 400 measured logic updates per pass; 3 maps × 6 presets =
18 passes. Markers and validity checks: `[bench] CONFIG/CHECK/MEASURE_*`,
`[p2-window]`, `[native-phase]`, `[native-frame]`. `PASS` means valid protocol,
scene/route markers and complete windows; it is not a claim that the FPS target
was met.

## Results

Host logic rate and host swap rate in the measured 400-update window:

| Preset | Kakariko logic / swaps | Zora's Domain | Hyrule Field |
|---|---:|---:|---:|
| 320×240/60 | 19.74 Hz / 59.10 | 19.79 / 59.22 | 19.81 / 59.38 |
| 480×360/60 | 19.61 / 58.83 | 19.58 / 58.58 | 19.73 / 59.15 |
| 640×480/30 | 19.92 / 29.87 | 19.88 / 29.67 | 19.87 / 29.80 |
| 640×480/60 | 18.72 / 56.16 | 17.07 / 51.06 | 18.99 / 56.95 |
| 1024×768/20 | 19.85 / 19.85 | 19.86 / 19.86 | 19.85 / 19.85 |
| 1024×768/60 | 13.53 / 39.77 | 11.36 / 26.91 | 12.39 / 35.72 |

All 18 passes returned status `PASS`. The full ZIP (logs, options, routes,
summary) has SHA-256
`ee27fec029a79e97a3730d569574171e9c4084e4aa7388bede8a14ca0cac5dd0`.
Tabular evidence is in `reports/evidence/bench-phase3-physical-summary.tsv`
and `reports/evidence/bench-phase3-physical-summary.json`.

## Comparison with the historical P2.1.1 baseline

The GitHub historical baseline is build P1.10 `b525845` on BananaOS `0.6.0.1`
(`docs/development/history/report-3.md`, `evidence/oot-p21.1-rgds-plus-logs.zip`).
It is not a strict A/B: firmware, codebase and profiling instrumentation differ
(old run had Panfrost profiling active; this run did not).

Average over the 3 maps:

| Preset | Historical logic / swaps | Phase 3 logic / swaps | Change |
|---|---:|---:|---:|
| 320×240/60 | 19.82 / 59.42 | 19.78 / 59.23 | ~equal (−0.2%) |
| 480×360/60 | 19.17 / 57.47 | 19.64 / 58.85 | +2.5% |
| 640×480/30 | 19.41 / 29.10 | 19.89 / 29.78 | +2.5% |
| 640×480/60 | 16.24 / 48.70 | 18.26 / 54.72 | +12.4% |
| 1024×768/20 | 19.04 / 19.04 | 19.85 / 19.85 | +4.3% |
| 1024×768/60 | 10.92 / 26.12 | 12.43 / 34.13 | +13.8% logic / +30.7% swaps |

Largest gains: Zora's Domain 640×480/60 (`13.29 → 17.07 Hz`, `39.82 → 51.06
swaps/s`, about +28%) and 1024×768/60 (`9.21 → 11.36 Hz`, `18.76 → 26.91
swaps/s`, about +43% swaps). 1024×768/60 still does not sustain the 20 Hz
logic target (11.36–13.53 Hz observed), and Zora's Domain 640×480/60 remains
below 20 Hz/60 swaps.

## Graphical fidelity and limits

`optimized` keeps `SHADER_EXACT=0`, `TEXTURE_CONST=0`, SDL and exact GPU probe;
the experimental shader/texture path remains opt-in (`experimental_gles` /
`max_experimental`). Compared with `reference`, it changes scheduling
(audio-first, budget off), full-overwrite composition invalidate, dead upper
depth discard and effective-register batch comparison, not the graphics
translation or shader source path.

The final offline suite reported 329 `PASS` lines and fidelity gate
`42 PASS / 0 FAIL / 0 SKIP`; FID-05 still lacks an independent external
licensed oracle, and the physical visual/manual checklist was not a
pixel-acceptance run. Host swaps are not measured panel FPS or scanout flips.
This report records physical benchmark evidence for the v1.1 candidate; it does
not close G6 provenance/licensing or claim universal retail/Mali fidelity.
