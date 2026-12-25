<p align="center">
  <img src="branding/icon.webp" alt="Hylian Shield" height="112" />
</p>

<h1 align="center">OoT RGDS</h1>

<p align="center">A native dual-screen port of The Legend of Zelda: Ocarina of Time for the Anbernic RG DS Plus and original RG DS (experimental) running Banana OS.</p>
<p align="center"><em>Journey through Hyrule on the upper display, with a dedicated map, status panel and touch item shortcuts below.</em></p>

<p align="center">
  <a href="#compatibility-and-performance"><img src="branding/readme/device.svg" alt="RG DS Plus" /></a>
  <img src="branding/readme/platform.svg" alt="Banana OS · ARM64" />
  <img src="branding/readme/screens.svg" alt="Dual-screen" />
  <a href="#license"><img src="branding/readme/license.svg" alt="License notices" /></a>
</p>

<p align="center">
  <a href="https://github.com/Luiz-Wendland/oot-rgds/releases/latest/download/oot-rgds-prebuilt.zip"><img src="branding/readme/download.svg" alt="Download the latest prebuilt ZIP" width="218" /></a>
  <a href="docs/installation.md"><img src="branding/readme/install.svg" alt="Installation guide" width="218" /></a>
  <a href="docs/controls.md"><img src="branding/readme/controls.svg" alt="Controls guide" width="218" /></a>
</p>

<p align="center">
  <a href="https://github.com/Luiz-Wendland/oot-rgds/releases">Releases</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="docs/building.md">Building</a> ·
  <a href="https://github.com/Luiz-Wendland/oot-rgds/issues">Report an issue</a>
</p>

| Upper screen — Gameplay | Lower screen — Map and status |
| :---: | :---: |
| ![Link in Kokiri Forest on the upper display](docs/screenshots/gameplay.png) | ![Kokiri Forest map and HUD on the lower display](docs/screenshots/map.png) |

<p align="center"><sub>Both displays were captured together on an RG DS Plus running Banana OS 0.6.0.1.</sub></p>

Based on [Andresac90's Ocarina of Time N64 3DS Port](https://github.com/Andresac90/OOT-64-3DS-Port). Its native game integration, dual-screen design and interpolation made this port possible.

## Features

| **Made for two screens** | **Native GPU rendering** |
| --- | --- |
| Interactive map, status information and touchscreen item shortcuts. | ARM64 Linux and OpenGL ES / Panfrost, with adjustable internal resolution and original 20 Hz logic. |

| **Flexible presentation** | **Local asset preparation** |
| --- | --- |
| 20, 30 and 60 FPS presentation targets; image presets, remappable buttons and audio settings. | First-launch preparation from your own USA 1.0 ROM; persistent cache and normal game saves. |

## Download and installation

| Banana OS · RG DS Plus | |
| --- | --- |
| **[Download oot-rgds-prebuilt.zip](https://github.com/Luiz-Wendland/oot-rgds/releases/latest/download/oot-rgds-prebuilt.zip)** | Prebuilt ARM64 package |
| [SHA256SUMS](https://github.com/Luiz-Wendland/oot-rgds/releases/latest/download/SHA256SUMS) | Verify the ZIP checksum |
| [Release notes and older versions](https://github.com/Luiz-Wendland/oot-rgds/releases) | Changes and previous builds |

**Required:** your own legally obtained USA 1.0 N64 ROM of The Legend of Zelda: Ocarina of Time.

1. Download and extract the prebuilt ZIP.
2. Copy the launcher and included game directory together into `/data/roms/ports/`, preserving their names.
3. Place the ROM at `/data/roms/ports/oot-rgds-plus/baserom.z64`.
4. Launch **Ocarina of Time** from the Ports menu.

The first launch prepares game assets locally and reuses the generated cache on later launches. No compilation is required for the prebuilt package. No ROM download is provided.

For exact file paths and update instructions, see the [installation guide](docs/installation.md). Keep your existing ROM, settings and saves when updating.

## Compatibility and performance

First launch, gameplay and settings were tested on the **RG DS Plus with Banana OS 0.6.0.1**. The original **RG DS (640×960 stacked)** uses the same ZIP. Support is experimental. [Malboury](https://github.com/Luiz-Wendland/oot-rgds/issues/1) reported early gameplay on a modified v1.0.0 build. Performance figures below apply only to the Plus.

The 60 FPS option is an interpolation target, not a locked frame rate. Earlier physical-device benchmarks recorded about 59 host swaps/s at 320×240; Zora's Domain dropped to 39.82 at 640×480 and 18.76 at 1024×768. Higher resolutions are substantially more demanding. These measurements are from earlier builds and are not independent measurements of panel FPS or a certification of v1.0.0.

**Experimental candidate in this checkout — not the published release ZIP:** the default profile is Balanced (480×360, 60 FPS presentation target). The other image-only presets are Performance (320×240/60), Quality (640×480/30), and Original (320×240/20); presets do not change controls, audio, or gameplay preferences. F2 + Start opens settings; Start applies staged changes. F1 + Start opens an exit confirmation.

See the candidate’s [controls guide](docs/controls.md) for its current menu behavior. These candidate details do not describe the published release. [Historical performance results](docs/performance.md).

## Screenshots

| First launch | Title screen | Image presets |
| :---: | :---: | :---: |
| ![Cover and local asset preparation](docs/screenshots/first-launch.png) | ![Ocarina of Time title screen](docs/screenshots/title.png) | ![My setup in the Presets tab](docs/screenshots/presets.png) |

[View all device captures](docs/screenshots/).

## Development

This was the result of several native ARM32 and ARM64 attempts, an ARM32/ARM64 GPU worker, RGDS64 and Dobra renderer experiments, and a separate Shipwright investigation. The integrated 3DS-derived native architecture was selected as the strongest engineering foundation for this device.

[Development retrospective](docs/development/history/architecture.md) · [Historical evidence](docs/development/history/README.md) · [Build guide](docs/building.md) · [Release review](docs/release-review.md) · [Contributing](CONTRIBUTING.md)

The experimental modular branch is documented in the [native architecture and maintainer guide](docs/development/native-monolith-guide.md). This branch's CI results are separate from physical compatibility and release claims above.

## Credits

- [Andresac90/OOT-64-3DS-Port](https://github.com/Andresac90/OOT-64-3DS-Port) and its contributors — the original native 3DS port, dual-screen interface, gameplay integration and interpolation. Special thanks for making this project possible.
- [zeldaret/oot](https://github.com/zeldaret/oot) — the original Ocarina of Time decompilation.
- [cacuracaptors/oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini) — options menu design and porting references.
- [sm64-port](https://github.com/sm64-port/sm64-port), [libultraship](https://github.com/Kenix3/libultraship) and [Ship of Harkinian](https://github.com/HarbourMasters/Shipwright) — renderer lineage and audio references.
- [Zelda64Recomp](https://github.com/Zelda64Recomp/Zelda64Recomp) and [RT64](https://github.com/rt64/rt64) — interpolation references credited by the 3DS donor.
- [JorreFog/BananaLinux](https://github.com/JorreFog/BananaLinux) — Banana OS and the handheld platform.

Additional attribution: [third-party notices](THIRD_PARTY_NOTICES.md) and the [original 3DS donor credits](https://github.com/Andresac90/OOT-64-3DS-Port#credits).

## License

This project contains components with different licensing terms. See [LICENSE](LICENSE) and the detailed [third-party notices](THIRD_PARTY_NOTICES.md). No repository-wide redistribution grant for the combined work has been established.

The Legend of Zelda: Ocarina of Time belongs to Nintendo. This is an unofficial fan project, not affiliated with Nintendo or Anbernic. Game content, artwork and trademarks are not licensed by the port's code license. See the [release review](docs/release-review.md) for outstanding provenance and redistribution checks.
