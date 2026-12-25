# Installation — Ocarina of Time RG DS

The same BananaOS Ports package supports the Anbernic RG DS Plus and original
RG DS experimentally. It contains no ROM or prepared game assets. Provide your
own matching USA 1.0 N64 ROM. This candidate was built with the BananaOS 0.6.0
SDK; earlier builds were played on the Plus with BananaOS 0.6.0.1. Neither fact
certifies this exact candidate or every firmware/model combination.

## Install or update safely

Download a release package from
[GitHub Releases](https://github.com/Luiz-Wendland/oot-rgds/releases/latest),
or use the specifically identified Actions candidate only for its intended
review/testing.

1. Exit the game normally. Before installing or updating, make an independent
   backup of the whole existing `oot-rgds-plus/` folder to other storage,
   including your ROM and all of `oot-rgds-native/`.
2. For a GitHub Actions candidate, extract the outer artifact archive, then
   extract `oot-rgds-plus-p2-candidate.zip` into the BananaOS Ports directory.
   Keep the supplied `Ocarina of Time.sh` beside `oot-rgds-plus/`. When
   updating, overwrite supplied package files, but do not delete the existing
   `oot-rgds-native/` data directory. Keep `game.elf` and `recipe.json` from
   one package together.
3. Place your own `baserom.z64` beside `game.elf` in `oot-rgds-plus/`. Keep the
   device powered during first-run verification/preparation. A valid cache may
   be reused; a runtime update may require verification or reconstruction.
   Do not delete saves or settings to repair/rebuild the cache.
4. The supplied launcher has input tracing off by default. If an earlier
   diagnostic left an empty `.rgds-input-trace` file in `oot-rgds-plus/`,
   remove that file to restore the default. `RGDS_INPUT_TRACE=1` in the
   launch environment also explicitly enables tracing.

Persistent data is inside the package directory, **not** in a separate
`oot-rgds-native` sibling:

```text
oot-rgds-plus/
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

There are no save-state slots in the normal package. The optional
safe-point autosave is disabled in the normal package; builds that enable it
show the in-game **SAVED** notice only after durable file and directory sync.
This is separate from the launcher's SRAM synchronization and rotating copies.

## Model-specific limits

The RG DS Plus has two 1024×768 panels; the original RG DS has two 640×480
panels. Combined stacked drawable sizes are 1024×1536 and 640×960,
respectively. The package folder name remains `oot-rgds-plus/` on both.

Earlier physical evidence covers the Plus on BananaOS 0.6.0.1 with earlier
builds, not certification of this exact candidate. The original RG DS has
early gameplay reports for a modified older build, not equivalent validation
of this package. CI/build results do not prove physical operation on either
unit. Do not treat presentation targets as guaranteed panel FPS.

For launch errors, check `oot-rgds-native/logs/launch.log` under the installed
`oot-rgds-plus/`. Share only necessary, reviewed log excerpts; never upload the
ROM, saves, cache, or complete data directory. See `THIRD_PARTY_NOTICES.md`
for credits and licensing limitations. See the project Controls guide for
input instructions.
