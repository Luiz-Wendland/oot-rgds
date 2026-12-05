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

## Features

- Upper-screen gameplay with a touchscreen map, status panel and item shortcuts.
- Original 20 Hz game logic with 20, 30 and 60 FPS presentation targets.
- Green-and-gold settings menu with image presets and a remembered My setup.
- In-game button remapping and independent audio and gameplay settings.
- English first-launch progress with game assets prepared from your own ROM.

| Gameplay (top screen) | Map and HUD (bottom screen) |
| :---: | :---: |
| ![Link in Kokiri Forest](docs/screenshots/gameplay.png) | ![Kokiri Forest map and HUD](docs/screenshots/map.png) |

Both screens were captured together on an RG DS Plus running Banana OS 0.6.0.1.

## Screenshots

| First launch | Title screen | Presets |
| :---: | :---: | :---: |
| ![Cover and asset preparation progress](docs/screenshots/first-launch.png) | ![Ocarina of Time title screen](docs/screenshots/title.png) | ![My setup in the Presets tab](docs/screenshots/presets.png) |

## Compatibility

First launch, gameplay and the settings screen were observed on **RG DS Plus / Banana OS 0.6.0.1**. Other hardware and firmware are untested here.

## Installation

Download the private test package from [Releases](https://github.com/Luiz-Wendland/oot-rgds/releases). See the [changelog](CHANGELOG.md) for this build's details.

Requires your own Ocarina of Time USA 1.0 N64 ROM. The ZIP does not include a ROM, generated cache or saves.

See the [installation guide](docs/installation.md) for instructions.

## Credits

- [zeldaret/oot](https://github.com/zeldaret/oot) — decompilation project.
- [Andresac90/OOT-64-3DS-Port](https://github.com/Andresac90/OOT-64-3DS-Port) — native port donor and dual-screen design.
- [Luiz-Wendland](https://github.com/Luiz-Wendland/oot-rgds-native) — Banana OS and RG DS integration.
- See the [third-party notices](THIRD_PARTY_NOTICES.md) for renderer, menu and other contributors.
