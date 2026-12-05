<p align="center">
  <img src="branding/icon.png" alt="OoT RGDS" width="128" />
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

## Installation

The current package is a private device-test build, not a public release. Download it from [Releases](https://github.com/Luiz-Wendland/oot-rgds/releases). See the [changelog](CHANGELOG.md) for this build's details.

Requires your own Ocarina of Time USA 1.0 N64 ROM. The ZIP does not include a ROM, generated cache or saves.

See the [installation guide](docs/installation.md) for instructions.

## Credits

- [Andresac90/OOT-64-3DS-Port](https://github.com/Andresac90/OOT-64-3DS-Port) and its contributors — the original native 3DS port, dual-screen interface, gameplay integration and interpolation. Special thanks for making this project possible.
- [zeldaret/oot](https://github.com/zeldaret/oot) — the original Ocarina of Time decompilation.
- [cacuracaptors/oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini) — options menu design and porting references.
- [sm64-port](https://github.com/sm64-port/sm64-port), [libultraship](https://github.com/Kenix3/libultraship) and [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright) — renderer lineage and audio references.
- [Zelda64Recomp](https://github.com/Zelda64Recomp/Zelda64Recomp) and [RT64](https://github.com/rt64/rt64) — interpolation references credited by the 3DS donor.
- [JorreFog/BananaLinux](https://github.com/JorreFog/BananaLinux) — Banana OS and the handheld platform.

See [third-party notices](THIRD_PARTY_NOTICES.md) and the [original donor's credits](https://github.com/Andresac90/OOT-64-3DS-Port#credits) for additional attribution and applicable terms.

Ocarina of Time belongs to Nintendo. This is an unofficial fan project. Public redistribution clearance remains under review.
