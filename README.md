<p align="center">
  <img src="branding/icon.webp" alt="Hylian Shield" height="128" />
</p>

<h1 align="center">OoT RGDS</h1>

<p align="center">
  A native dual-screen port of The Legend of Zelda: Ocarina of Time for the Anbernic RG DS Plus running Banana OS.
</p>

<p align="center">
  <a href="https://github.com/Luiz-Wendland/oot-rgds/releases">Download</a> ·
  <a href="docs/installation.md">Installation</a> ·
  <a href="docs/controls.md">Controls</a> ·
  <a href="docs/building.md">Building</a>
</p>

This project builds on [Andresac90's Ocarina of Time N64 3DS Port](https://github.com/Andresac90/OOT-64-3DS-Port). Its native game integration, dual-screen interface and interpolation are the foundation of OoT RGDS.

## Features

- Dual-screen support with gameplay on the upper screen.
- Interactive map, status panel and touchscreen item shortcuts.
- Original 20 Hz game logic with optional frame interpolation.
- 20, 30 and 60 FPS presentation targets.
- Image presets, button remapping and audio settings.
- Game assets prepared locally from your own ROM on first launch.

| Gameplay (top screen) | Map and HUD (bottom screen) |
| :---: | :---: |
| ![Link in Kokiri Forest](docs/screenshots/gameplay.png) | ![Kokiri Forest map and HUD](docs/screenshots/map.png) |

Both screens were captured together on an RG DS Plus running Banana OS 0.6.0.1.

## Screenshots

| First launch | Title screen | Presets |
| :---: | :---: | :---: |
| ![Cover and asset preparation progress](docs/screenshots/first-launch.png) | ![Ocarina of Time title screen](docs/screenshots/title.png) | ![My setup in the Presets tab](docs/screenshots/presets.png) |

## Compatibility

Tested for first launch, gameplay and settings on the RG DS Plus running Banana OS 0.6.0.1. Other devices and firmware are untested. The full game and sustained performance have not been certified by these checks.

## Performance

60 FPS is an interpolation target, not guaranteed performance. In historical hardware benchmarks, 320 × 240 reached about 59 host swaps/s. At 640 × 480, Zora's Domain dropped to 39.82 swaps/s; at 1024 × 768 it dropped to 18.76. These are host measurements from earlier builds, not measured physical FPS or certified results for the current package. Sustained 60 FPS has not been established for this configuration.

See [performance results](docs/performance.md) for the full tables and conditions.

## Development history

This was the result of several native ARM32 and ARM64 attempts, a split GPU worker, renderer experiments and a separate Shipwright investigation. We ultimately chose the 3DS donor's integrated native architecture because it was the strongest basis for faithful dual-screen gameplay on this hardware. The failures, measured limitations and reasoning are documented in the [development retrospective](docs/development/history/architecture.md), with [local historical evidence](docs/development/history/README.md).

## Installation

The current package is available for private device testing only. See [Releases](https://github.com/Luiz-Wendland/oot-rgds/releases). See the [changelog](CHANGELOG.md) for this build's details.

Requires your own Ocarina of Time USA 1.0 N64 ROM. Game assets are prepared locally. The package is intended to exclude ROMs, generated caches and saves.

See the [installation guide](docs/installation.md) for instructions. See [release review](docs/release-review.md) for outstanding checks and [development documentation](docs/development/README.md) for source provenance.

## Credits

- [Andresac90/OOT-64-3DS-Port](https://github.com/Andresac90/OOT-64-3DS-Port) and its contributors — the original native 3DS port, dual-screen interface, gameplay integration and interpolation. Special thanks for making this project possible.
- [zeldaret/oot](https://github.com/zeldaret/oot) — the original Ocarina of Time decompilation.
- [cacuracaptors/oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini) — options menu design and porting references.
- [sm64-port](https://github.com/sm64-port/sm64-port), [libultraship](https://github.com/Kenix3/libultraship) and [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright) — renderer lineage and audio references.
- [Zelda64Recomp](https://github.com/Zelda64Recomp/Zelda64Recomp) and [RT64](https://github.com/rt64/rt64) — interpolation references credited by the 3DS donor.
- [JorreFog/BananaLinux](https://github.com/JorreFog/BananaLinux) — Banana OS and the handheld platform.

See [third-party notices](THIRD_PARTY_NOTICES.md) and the [original donor's credits](https://github.com/Andresac90/OOT-64-3DS-Port#credits) for additional attribution and applicable terms.

Ocarina of Time belongs to Nintendo. This is an unofficial fan project. Public redistribution clearance remains under review.
