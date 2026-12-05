# Performance

The original 20 Hz game logic is retained. Interpolation offers presentation targets of 20, 30 and 60 FPS. **Stable 60 FPS has not been established for the current device-test package.**

## Historical hardware results

The following measurements were collected on a physical RG DS Plus running Banana OS 0.6.0.1. Values are host swaps per second, not independent measurements of physical panel FPS. The binaries were earlier development builds, not the v1.0.0 package.

### Controlled benchmark (P1.10, b525845)

[18-pass benchmark and logs](https://github.com/Luiz-Wendland/oot-rgds-native/issues/3). Both displays active, filters off, dithering on, overlay and Panfrost profiling enabled, simple_ondemand. 400 updates per pass.

| Internal resolution / target | Kakariko | Zora's Domain | Hyrule Field |
| --- | ---: | ---: | ---: |
| 320 × 240 / 60 | 59.33 | 59.46 | 59.48 |
| 480 × 360 / 60 | 58.32 | 55.03 | 59.05 |
| 640 × 480 / 60 | 53.48 | 39.82 | 52.79 |
| 1024 × 768 / 60 | 31.36 | 18.76 | 28.24 |
| 640 × 480 / 30 | 29.88 | 27.65 | 29.79 |
| 1024 × 768 / 20 | 19.89 | 17.32 | 19.90 |

### Later free-play session (P2.R, af161d3)

[Device report and logs](https://github.com/Luiz-Wendland/oot-rgds-native/issues/7). Predictive budget disabled, audio-first enabled. Medians of complete fixed-mode windows:

| Internal resolution / target | Host swaps/s | Logic Hz |
| --- | ---: | ---: |
| 320 × 240 / 60 | 58.65 | 19.59 |
| 480 × 360 / 60 | 58.12 | 19.37 |
| 640 × 480 / 60 | 55.79 | 18.63 |
| 1024 × 768 / 60 | 44.15 | 16.34 |
| 1024 × 768 / 30 | 29.34 | 19.69 |

These sessions are not a matched A/B comparison. Diagnostic flat-color rendering results are not representative of normal gameplay.

## Recommended settings

Start at 320 × 240. The 60 FPS option is a target, not a promise. Higher internal resolutions substantially increase fragment workload; reduce the resolution or presentation target if the game slows down. Historical tests reported audio distortion and flicker under overload; the exact current build requires renewed acceptance. Host swaps, distinct interpolated poses, game logic and panel scanout are different measurements.

See [release review](release-review.md) for the outstanding checks.
