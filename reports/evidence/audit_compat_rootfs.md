# Static compatibility audit

- Status: **warn**
- Tool: `tools/phase3/audit_compat.py` (stdlib-only; readelf/file/nm/objdump cross-checks when present)
- Targets: 1
- Warnings: /home/luiz/dev/oot-rgds-phase3/sdk/rootfs: metadata={'version': None, 'board': None, 'stage': None}; /home/luiz/dev/oot-rgds-phase3/sdk/rootfs: missing=['libc.so.6', 'libm.so.6', 'ld-linux-aarch64.so.1', 'libgallium-25.0.7.so'] needed_missing=['libgallium-25.0.7.so']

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

## rootfs_dir: `/home/luiz/dev/oot-rgds-phase3/sdk/rootfs`

- Status: **warn** (internal)
- Warnings: metadata={'version': None, 'board': None, 'stage': None}; missing=['libc.so.6', 'libm.so.6', 'ld-linux-aarch64.so.1', 'libgallium-25.0.7.so'] needed_missing=['libgallium-25.0.7.so']

| Check | Status | Detail |
|---|---|---|
| `rootfs_has_versions` | warn | metadata={'version': None, 'board': None, 'stage': None} |
| `dso_aarch64:libEGL.so` | pass | soname=libEGL.so.1 needed=['libgallium-25.0.7.so', 'libgbm.so.1', 'libdrm.so.2', 'libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libEGL.so.1` | pass | soname=libEGL.so.1 needed=['libgallium-25.0.7.so', 'libgbm.so.1', 'libdrm.so.2', 'libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libEGL.so.1.0.0` | pass | soname=libEGL.so.1 needed=['libgallium-25.0.7.so', 'libgbm.so.1', 'libdrm.so.2', 'libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libGLESv2.so` | pass | soname=libGLESv2.so.2 needed=['libgallium-25.0.7.so'] |
| `dso_aarch64:libGLESv2.so.2` | pass | soname=libGLESv2.so.2 needed=['libgallium-25.0.7.so'] |
| `dso_aarch64:libGLESv2.so.2.0.0` | pass | soname=libGLESv2.so.2 needed=['libgallium-25.0.7.so'] |
| `dso_aarch64:libSDL2-2.0.so.0` | pass | soname=libSDL2-2.0.so.0 needed=['libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libSDL2-2.0.so.0.3200.10` | pass | soname=libSDL2-2.0.so.0 needed=['libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libSDL2.so` | pass | soname=libSDL2-2.0.so.0 needed=['libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libasound.so` | pass | soname=libasound.so.2 needed=['libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libasound.so.2` | pass | soname=libasound.so.2 needed=['libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libasound.so.2.0.0` | pass | soname=libasound.so.2 needed=['libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libdrm.so` | pass | soname=libdrm.so.2 needed=['libc.so.6'] |
| `dso_aarch64:libdrm.so.2` | pass | soname=libdrm.so.2 needed=['libc.so.6'] |
| `dso_aarch64:libdrm.so.2.131.0` | pass | soname=libdrm.so.2 needed=['libc.so.6'] |
| `dso_aarch64:libgbm.so` | pass | soname=libgbm.so.1 needed=['libdrm.so.2', 'libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libgbm.so.1` | pass | soname=libgbm.so.1 needed=['libdrm.so.2', 'libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libgbm.so.1.0.0` | pass | soname=libgbm.so.1 needed=['libdrm.so.2', 'libm.so.6', 'libc.so.6'] |
| `dso_aarch64:libudev.so` | pass | soname=libudev.so.1 needed=['libc.so.6'] |
| `dso_aarch64:libudev.so.1` | pass | soname=libudev.so.1 needed=['libc.so.6'] |
| `rootfs_subset_complete` | warn | missing=['libc.so.6', 'libm.so.6', 'ld-linux-aarch64.so.1', 'libgallium-25.0.7.so'] needed_missing=['libgallium-25.0.7.so'] |

