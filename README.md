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
| 20, 30 and 60 FPS presentation targets; Phase 3 SDL/KMS and shader/texture profiles; remappable buttons and audio settings. | First-launch preparation from your own USA 1.0 ROM; persistent cache and normal game saves. |

| **Diagnostics and benchmark** | **Experimental profiles** |
| --- | --- |
| Bounded diagnostic logs and an on-device 3-map × 6-preset replay benchmark harness. | Direct KMS, experimental GLES shaders and max combinations stay opt-in and separate from the recommended SDL profile. |

## Download and installation

> **Note (2026-12-29):** the v1.1.1 release has no installable package
> attached yet. The latest installable release is
> [v1.1](https://github.com/Luiz-Wendland/oot-rgds/releases/tag/v1.1);
> download `oot-rgds-prebuilt.zip` from there until a v1.1.1 package is
> published.

| Banana OS · RG DS Plus | |
| --- | --- |
| **[Download oot-rgds-prebuilt.zip](https://github.com/Luiz-Wendland/oot-rgds/releases/latest/download/oot-rgds-prebuilt.zip)** | Prebuilt ARM64 package |
| [SHA256SUMS](https://github.com/Luiz-Wendland/oot-rgds/releases/latest/download/SHA256SUMS) | Verify the ZIP checksum |
| [Release notes and older versions](https://github.com/Luiz-Wendland/oot-rgds/releases) | Changes and previous builds |

**Required:** your own legally obtained USA 1.0 N64 ROM of The Legend of Zelda: Ocarina of Time.

1. Download and extract the prebuilt ZIP into `/data/roms/ports/`, keeping the six `Ocarina of Time - *.sh` launchers together with the `oot-rgds-plus-1024-phase3/` folder.
2. Place your ROM at `/data/roms/ports/oot-rgds-plus-1024-phase3/baserom.z64`.
3. Launch **Ocarina of Time - Optimized 1024** (recommended: SDL, all experimental shader/texture/KMS flags off) or one of the other Phase 3 launchers from the Ports menu.

The first launch prepares game assets locally and reuses the generated cache on later launches. No compilation is required for the prebuilt package. No ROM download is provided. The separate `oot-rgds-plus-1024-phase3/` data tree keeps an older stable `oot-rgds-plus/` installation, saves and settings untouched.

For exact file paths and update instructions, see the [installation guide](docs/installation.md). Keep your existing ROM, settings and saves when updating.

## Compatibility and performance

The v1.1 experimental package was tested on the **RG DS Plus with Banana OS 0.8.1** (two stacked 1024×768 panels, Mali-G52/Panfrost). The original **RG DS** remains experimental and was not revalidated with this package. Performance figures apply only to the Plus.

The 60 FPS option is an interpolation target, not a locked frame rate. In the physical Phase 3 benchmark (host rates, not measured panel FPS), 320×240/60, 480×360/60, 640×480/30 and 1024×768/20 stayed near their targets. At 640×480/60, Zora's Domain reached 17.07 Hz logic / 51.06 host swaps; at 1024×768/60, the three maps reached 11.36–13.53 Hz logic and 26.91–39.77 host swaps, so 60 FPS is not sustained there. See the [physical benchmark report](reports/PHYSICAL_BENCHMARK_REPORT.md) and [historical performance results](docs/performance.md).

Phase 3 adds six launcher profiles: **Optimized 1024** (recommended evaluation profile), **Reference 1024**, **Experimental GLES**, **Direct KMS**, **Max Experimental** and **Diagnostic**. The experimental GLES/KMS profiles are opt-in; the recommended Optimized profile keeps `SHADER_EXACT=0`, `TEXTURE_CONST=0`, SDL and the exact GPU probe. It does not activate the experimental shader/texture approximations. F2 + Start opens settings; Start applies staged changes. F1 + Start opens an exit confirmation. See the [controls guide](docs/controls.md).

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
