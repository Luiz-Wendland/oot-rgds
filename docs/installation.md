# Installation

Requires your own matching USA 1.0 N64 ROM of *Ocarina of Time*. The package
does not include the ROM or prepared game assets; assets are verified and
prepared locally on first launch.

## BananaOS Ports package

Download the prebuilt ZIP from
[GitHub Releases](https://github.com/Luiz-Wendland/oot-rgds/releases/latest).
The same `oot-rgds-plus/` package is used on the **RG DS Plus** and original
**RG DS**. Install the launcher and game folder together under
`/data/roms/ports/`, keeping their names. Put your ROM at
`/data/roms/ports/oot-rgds-plus/baserom.z64`, beside `game.elf`, then launch
**Ocarina of Time** from Ports. Keep the device powered during preparation.

The package folder also contains the persistent user data directory:

```text
/data/roms/ports/
  Ocarina of Time.sh
  oot-rgds-plus/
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
   `oot-rgds-plus/` folder to other storage before updating. At minimum, retain
   your ROM, `oot-rgds-native/`, and any save backups.
2. Extract the new package over the existing installation, allowing it to
   replace the files it supplies. **Do not delete or replace the existing
   `oot-rgds-native/` directory.** Keep the new `game.elf` and `recipe.json`
   from the same package; do not mix files from different builds.
3. Keep `baserom.z64` in place. Launch once and leave the device powered while
   the runtime verifies or rebuilds its cache. Cache reconstruction does not
   require deleting saves or settings.
4. The normal packaged launcher does not enable input tracing. If tracing was
   previously enabled with the empty `.rgds-input-trace` file in
   `oot-rgds-plus/`, remove that file to return to the default; an inherited
   `RGDS_INPUT_TRACE=1` also opts in.

The canonical normal game save is
`oot-rgds-plus/oot-rgds-native/saves/oot-native.sram`. The runtime also uses
`oot-rgds-native/oot-native.sram` as its active SRAM image. The launcher
automatically synchronizes changed SRAM and rotates up to three prior copies
in `saves/` (`oot-native.sram.bak.1` through `.bak.3`) during preparation.
These are safety copies, not a substitute for the independent backup above.
Settings are in `oot-rgds-native/config/options.txt`; generated data is in
`cache/`; launch logs are in `logs/`.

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

Compatibility remains experimental. Earlier physical testing documented the
Plus on BananaOS 0.6.0.1; that does not certify every later candidate or
firmware. The original RG DS has only early reported gameplay on a modified
older build, not equivalent validation of this package. Build/CI checks do
not replace testing the exact package on each model.

For controls, see [Controls](controls.md). For a packaged copy of the
installation/update steps, see [`docs/INSTALL.md`](INSTALL.md).
