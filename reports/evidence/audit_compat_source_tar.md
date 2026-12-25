# Static compatibility audit

- Status: **warn**
- Tool: `tools/phase3/audit_compat.py` (stdlib-only; readelf/file/nm/objdump cross-checks when present)
- Targets: 1
- Warnings: /home/luiz/dev/oot-rgds-phase3/reference/oot-rgds-baseline-187bb92.tar.gz: source snapshot contains 567 files including art/captures/private logs; not a public release artifact

## SDK / rootfs

- Path: `/home/luiz/dev/oot-rgds-phase3/sdk`
- Toolchain: `aarch64-buildroot-linux-gnu-gcc.br_real (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0`; target `aarch64-buildroot-linux-gnu`
- glibc available: `GLIBC_2.41` release `2.41` via **toolchain-sysroot**
- Rootfs metadata: `{'version': None, 'board': None, 'stage': None}`; libs=20
- Rootfs missing expected SONAMEs: `['libc.so.6', 'libm.so.6', 'ld-linux-aarch64.so.1', 'libgallium-25.0.7.so']`
- Rootfs needed resolution: missing=`['libgallium-25.0.7.so']`
- Versions: `{'sdl_headers': {'major': 2, 'minor': 32, 'patchlevel': 10}, 'libdrm_source': '2.4.131'}`

| Rootfs library | Type | SONAME | NEEDED | AArch64 |
|---|---|---|---|---|
| `libEGL.so` | DYN | `libEGL.so.1` | libgallium-25.0.7.so, libgbm.so.1, libdrm.so.2, libm.so.6, libc.so.6 | True |
| `libEGL.so.1` | DYN | `libEGL.so.1` | libgallium-25.0.7.so, libgbm.so.1, libdrm.so.2, libm.so.6, libc.so.6 | True |
| `libEGL.so.1.0.0` | DYN | `libEGL.so.1` | libgallium-25.0.7.so, libgbm.so.1, libdrm.so.2, libm.so.6, libc.so.6 | True |
| `libGLESv2.so` | DYN | `libGLESv2.so.2` | libgallium-25.0.7.so | True |
| `libGLESv2.so.2` | DYN | `libGLESv2.so.2` | libgallium-25.0.7.so | True |
| `libGLESv2.so.2.0.0` | DYN | `libGLESv2.so.2` | libgallium-25.0.7.so | True |
| `libSDL2-2.0.so.0` | DYN | `libSDL2-2.0.so.0` | libm.so.6, libc.so.6 | True |
| `libSDL2-2.0.so.0.3200.10` | DYN | `libSDL2-2.0.so.0` | libm.so.6, libc.so.6 | True |
| `libSDL2.so` | DYN | `libSDL2-2.0.so.0` | libm.so.6, libc.so.6 | True |
| `libasound.so` | DYN | `libasound.so.2` | libm.so.6, libc.so.6 | True |
| `libasound.so.2` | DYN | `libasound.so.2` | libm.so.6, libc.so.6 | True |
| `libasound.so.2.0.0` | DYN | `libasound.so.2` | libm.so.6, libc.so.6 | True |
| `libdrm.so` | DYN | `libdrm.so.2` | libc.so.6 | True |
| `libdrm.so.2` | DYN | `libdrm.so.2` | libc.so.6 | True |
| `libdrm.so.2.131.0` | DYN | `libdrm.so.2` | libc.so.6 | True |
| `libgbm.so` | DYN | `libgbm.so.1` | libdrm.so.2, libm.so.6, libc.so.6 | True |
| `libgbm.so.1` | DYN | `libgbm.so.1` | libdrm.so.2, libm.so.6, libc.so.6 | True |
| `libgbm.so.1.0.0` | DYN | `libgbm.so.1` | libdrm.so.2, libm.so.6, libc.so.6 | True |
| `libudev.so` | DYN | `libudev.so.1` | libc.so.6 | True |
| `libudev.so.1` | DYN | `libudev.so.1` | libc.so.6 | True |

## source_tar: `/home/luiz/dev/oot-rgds-phase3/reference/oot-rgds-baseline-187bb92.tar.gz`

- Status: **warn** (internal)
- Warnings: source snapshot contains 567 files including art/captures/private logs; not a public release artifact

| Check | Status | Detail |
|---|---|---|
| `tar_no_rom_saves_directories` | pass | dangerous_extensions=[] rom_hits=[] |
| `tar_images_and_logs_are_review_items` | pass | images/logs present for G6/privacy review: images=13, evidence/logs=6 |
| `tar_no_credentials` | pass | hits=[] |
| `tar_source_snapshot_only` | warn | source snapshot contains 567 files including art/captures/private logs; not a public release artifact |

### Archive

- sha256=7e24f6f56fbb2d41ff3f2532939d8240ac05dedc8244fec6c4b3b09bb9fd74ef bytes=6910677 members=588 files=None dirs=None
- paths with spaces: `None`; license_included=None
- safety: suspicious_extensions=['branding/icon.webp', 'branding/readme/controls.svg', 'branding/readme/device.svg', 'branding/readme/download.svg', 'branding/readme/install.svg', 'branding/readme/license.svg', 'branding/readme/platform.svg', 'branding/readme/screens.svg', 'contracts/romfree-declarations.json.gz', 'contracts/romfree-layout.json.gz', 'contracts/romfree-payload.json.gz', 'contracts/romfree-recipe.json.gz', 'docs/screenshots/first-launch.png', 'docs/screenshots/gameplay.png', 'docs/screenshots/map.png', 'docs/screenshots/presets.png', 'docs/screenshots/title.png', 'evidence/oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log', 'evidence/oot-p2-9c4ae40-gpu-probe-rgds-plus-logs.zip', 'evidence/oot-p21.1-rgds-plus-logs.zip'] rom_magic=[] credentials=[] art=None
- review warnings: ['LICENSE present (186 B, not a broad redistribution grant; LIC-01)', 'art/capture present: branding/icon.webp', 'art/capture present: branding/readme/controls.svg', 'art/capture present: branding/readme/device.svg', 'art/capture present: branding/readme/download.svg', 'art/capture present: branding/readme/install.svg', 'art/capture present: branding/readme/license.svg', 'art/capture present: branding/readme/platform.svg']

