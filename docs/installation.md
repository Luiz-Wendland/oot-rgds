# Installation

Requires your own matching USA 1.0 N64 ROM of *Ocarina of Time*. The package
does not include the ROM or prepared game assets; assets are verified and
prepared locally on first launch.

## BananaOS Ports package

Download the prebuilt ZIP from
[GitHub Releases](https://github.com/Luiz-Wendland/oot-rgds/releases/latest).
The v1.1 Phase 3 package uses the `oot-rgds-plus-1024-phase3/` folder alongside
six `Ocarina of Time - *.sh` launchers. Extract the launchers and folder
together into `/data/roms/ports/`, keeping their names. Put your own USA 1.0 ROM
at `/data/roms/ports/oot-rgds-plus-1024-phase3/baserom.z64`, beside `game.elf`.
Launch **Ocarina of Time - Optimized 1024** for the recommended SDL evaluation
profile, or choose Reference / Experimental GLES / Direct KMS / Max Experimental
/ Diagnostic from the Ports menu. Keep the device powered during preparation.

The Phase 3 folder keeps its own persistent data tree and does not write to an
older stable `oot-rgds-plus/` installation:

```text
/data/roms/ports/
  Ocarina of Time - Optimized 1024.sh
  Ocarina of Time - Reference 1024.sh
  Ocarina of Time - Experimental GLES.sh
  Ocarina of Time - Direct KMS.sh
  Ocarina of Time - Max Experimental.sh
  Ocarina of Time - Diagnostic.sh
  oot-rgds-plus-1024-phase3/
    game.elf
    recipe.json
    baserom.z64                 # your own ROM; not included in the package
    oot-rgds-native/            # persistent data; preserve during updates
      config/options.txt
      saves/oot-native.sram
      cache/
      logs/
```

## Updating without losing progress

1. Exit the game normally and make an independent backup of the entire
   `oot-rgds-plus-1024-phase3/` folder to other storage before updating. At
   minimum, retain your ROM, `oot-rgds-native/`, and any save backups.
2. Extract the new package over the existing installation, allowing it to
   replace the files it supplies. **Do not delete or replace the existing
   `oot-rgds-native/` directory.** Keep the new `game.elf` and `recipe.json`
   from the same package; do not mix files from different builds.
3. Keep `baserom.z64` in place. Launch once and leave the device powered while
   the runtime verifies or rebuilds its cache. Cache reconstruction does not
   require deleting saves or settings.
4. The normal packaged launchers do not enable input tracing. If tracing was
   previously enabled with the empty `.rgds-input-trace` file in
   `oot-rgds-plus-1024-phase3/`, remove that file to return to the default; an
   inherited `RGDS_INPUT_TRACE=1` also opts in.

The canonical normal game save is
`oot-rgds-plus-1024-phase3/oot-rgds-native/saves/oot-native.sram`. The runtime
also uses `oot-rgds-native/oot-native.sram` as its active SRAM image. The
launcher automatically synchronizes changed SRAM and rotates up to three prior
copies in `saves/` (`oot-native.sram.bak.1` through `.bak.3`) during
preparation. These are safety copies, not a substitute for the independent
backup above. Settings are in `oot-rgds-native/config/options.txt`; generated
data is in `cache/`; launch logs are in `logs/`.

Do not start an update or retry a failed save/settings write when storage is
full. Free space first, then check that the existing files are intact. A
settings message **Applied, sync failed - Start to retry** means the new
settings have already been applied and published, but the directory sync still
needs retrying with **Start** in the open Settings menu. This is not the same as
a failure before publication, which leaves the prior settings active. Keep the
independent backup on other storage even when the launcher has rotated save
copies; those copies are not a replacement for an independent backup.

## Device and validation limits

Both models use the same package and stacked-display layout, but have different
display resolutions and controls. The RG DS Plus has two 1024×768 panels; the
original RG DS has two 640×480 panels. The documented 640×960 and 1024×1536
sizes refer to the combined stacked drawable, not one panel.

Compatibility remains experimental. The v1.1 Phase 3 package was physically
benchmarked on the RG DS Plus with BananaOS 0.8.1 (18/18 protocol passes; host
metrics and limits in the [physical benchmark report](../reports/PHYSICAL_BENCHMARK_REPORT.md)).
That does not certify normal save/suspend/resume flows or every later candidate.
The original RG DS has only early reported gameplay on a modified older build,
not equivalent validation of this package. Build/CI checks do not replace
testing the exact package on each model.

The recommended **Optimized 1024** launcher keeps `SHADER_EXACT=0`,
`TEXTURE_CONST=0`, SDL and the exact GPU probe; experimental shader/texture/KMS
profiles are opt-in. Host swap rates from benchmarks are not measured panel FPS,
and third-party provenance/licensing review remains open (see
[release review](release-review.md)).

For controls, see [Controls](controls.md). For a packaged copy of the
installation/update steps, see [`docs/INSTALL.md`](INSTALL.md).
