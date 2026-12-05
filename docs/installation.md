# Installation

Requires your own USA 1.0 N64 ROM of *Ocarina of Time*. Game assets are prepared locally on first launch.

## Device-test package (Anbernic RG DS Plus / Banana OS)

1. Download `oot-rgds-release-1.0.zip` from [Releases](https://github.com/Luiz-Wendland/oot-rgds/releases/tag/v1.0.0). This is a private test build.
2. Extract the inner `oot-rgds-plus-p2-candidate.zip` from the download. Keep the outer JSON build reports separately.
3. Copy the launcher and game folder together into `/data/roms/ports/`, preserving their names.
4. Place your ROM at `/data/roms/ports/oot-rgds-plus/baserom.z64`.
5. Launch **Ocarina of Time** from the Ports menu.

Expected layout (selected files):

```text
/data/roms/ports/
  Ocarina of Time.sh
  oot-rgds-plus/
    game.elf
    baserom.z64 (your own ROM)
    recipe.json
    prep/
```

Keep the device powered on during asset preparation. A valid cache can be reused; an updated runtime may require verification or reconstruction.

## Updating

Close the game and back up the game folder. Replace only packaged files. Keep your ROM and the entire `oot-rgds-native/` data tree (including SRAM, saves, configuration and cache). Do not mix executables with recipes or manifests from different builds. Do not rename the launcher or game directory manually.

## Troubleshooting

Check `oot-rgds-plus/oot-rgds-native/logs/launch.log` inside Ports for launch errors. Report the firmware, build identity, settings and relevant logs; do not share ROMs, game data, caches or saves. See [Controls](controls.md) and [Release review](release-review.md).
