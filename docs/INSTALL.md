# Installation — Ocarina of Time RG DS (v1.1 Phase 3)

The same BananaOS Ports package supports the RG DS Plus and original RG DS
experimentally. It contains no ROM or prepared game assets. Provide your own
matching USA 1.0 N64 ROM. The v1.1 package was physically benchmarked on the
RG DS Plus with BananaOS 0.8.1; that does not certify every model, firmware or
normal save/suspend flow.

## Install or update safely

Download the release package from
[GitHub Releases](https://github.com/Luiz-Wendland/oot-rgds/releases/latest).

1. Exit the game normally. Before installing or updating, make an independent
   backup of the whole existing `oot-rgds-plus-1024-phase3/` folder to other
   storage, including your ROM and all of `oot-rgds-native/`. An older stable
   `oot-rgds-plus/` installation is separate and is not overwritten.
2. Extract the ZIP into `/data/roms/ports/`. Keep the six supplied
   `Ocarina of Time - *.sh` launchers beside `oot-rgds-plus-1024-phase3/`.
   When updating, overwrite supplied package files, but do not delete the
   existing `oot-rgds-native/` data directory. Keep `game.elf` and
   `recipe.json` from one package together.
3. Place your own `baserom.z64` beside `game.elf` in
   `oot-rgds-plus-1024-phase3/`. Keep the device powered during first-run
   verification/preparation. A valid cache may be reused; a runtime update may
   require verification or reconstruction. Do not delete saves or settings to
   repair/rebuild the cache.
4. Launch **Ocarina of Time - Optimized 1024** for the recommended SDL
   evaluation profile (experimental shader/texture/KMS flags off). Reference,
   Experimental GLES, Direct KMS, Max Experimental and Diagnostic launchers are
   also supplied. The normal launchers do not enable input tracing by default;
   remove an old empty `.rgds-input-trace` file if present.

Persistent data is inside the package directory, **not** in a separate
`oot-rgds-native` sibling:

```text
oot-rgds-plus-1024-phase3/
  baserom.z64
  game.elf
  recipe.json
  oot-rgds-native/
    config/options.txt
    oot-native.sram
    saves/oot-native.sram
    saves/oot-native.sram.bak.1
    cache/
    logs/
```

The canonical game save is `oot-rgds-native/saves/oot-native.sram`; the active
SRAM image is `oot-rgds-native/oot-native.sram`. On preparation, changed SRAM
is synchronized and up to three previous canonical images are rotated in
`saves/` as `.bak.1`–`.bak.3`. Keep these files, but also keep your own
independent backup. Settings are in `config/options.txt`; generated cache and
logs are safe to recreate/rotate, but should not be confused with save data.
Use the game's normal save and exit before removing the SD card; do not run two
instances against the same data directory.

There are no save-state slots in the normal package. The optional safe-point
autosave is disabled in the normal package; builds that enable it show the
in-game **SAVED** notice only after durable file and directory sync. This is
separate from the launcher's SRAM synchronization and rotating copies.

## Model-specific and validation limits

The RG DS Plus has two 1024×768 panels; the original RG DS has two 640×480
panels. Combined stacked drawable sizes are 1024×1536 and 640×960,
respectively. The v1.1 package was physically benchmarked only on the RG DS
Plus with BananaOS 0.8.1 (18/18 protocol passes). The original RG DS remains
experimental, with early gameplay reports on a modified older build rather than
equivalent validation of this package. CI/build results and benchmark host
rates do not prove physical panel FPS or complete visual acceptance on either
unit.

The recommended Optimized profile keeps the conservative graphics path
(`SHADER_EXACT=0`, `TEXTURE_CONST=0`, SDL, exact GPU probe); experimental
shader/texture/KMS profiles are opt-in. Full host/device benchmark results and
limits are in [the physical benchmark report](../reports/PHYSICAL_BENCHMARK_REPORT.md).
Third-party provenance/licensing review remains open; see
[`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md) and
[the release review](release-review.md).

For launch errors, check `oot-rgds-native/logs/launch.log` under the installed
`oot-rgds-plus-1024-phase3/`. Share only necessary, reviewed log excerpts; never
upload the ROM, saves, cache, or complete data directory. See the project
Controls guide for input instructions.
