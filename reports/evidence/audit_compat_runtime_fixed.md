# Static compatibility audit

- Status: **warn**
- Tool: `tools/phase3/audit_compat.py` (stdlib-only; readelf/file/nm/objdump cross-checks when present)
- Targets: 1
- Warnings: /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed: debug/non-alloc host paths present (97); internal artifact only; /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed: debug sections present (8); not for distribution; /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed: unsealed runtime (expected for internal full-link reference)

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

## elf: `/home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed`

- Status: **warn** (internal)
- Warnings: debug/non-alloc host paths present (97); internal artifact only; debug sections present (8); not for distribution; unsealed runtime (expected for internal full-link reference)

| Check | Status | Detail |
|---|---|---|
| `elf_parse` | pass | ELF64 little-endian AArch64; 1659 sections |
| `elf64_aarch64` | pass | class=2 data=1 machine=183 |
| `elf_type_exec_or_dyn` | pass | type=EXEC |
| `entry_point_in_window` | pass | 0x20004000 |
| `interpreter` | pass | interp='/lib/ld-linux-aarch64.so.1' |
| `dynamic_section` | pass | PT_DYNAMIC/.dynamic present |
| `needed_allowlist` | pass | needed=['ld-linux-aarch64.so.1', 'libSDL2-2.0.so.0', 'libc.so.6', 'libm.so.6']; extra=[] |
| `needed_no_vulkan_or_device_libs` | pass | neededs=['ld-linux-aarch64.so.1', 'libSDL2-2.0.so.0', 'libc.so.6', 'libm.so.6'] |
| `needed_required_set` | pass | needed=['ld-linux-aarch64.so.1', 'libSDL2-2.0.so.0', 'libc.so.6', 'libm.so.6'] |
| `no_rpath_runpath` | pass | rpath=None runpath=None |
| `no_textrel` | pass | DT_TEXTREL absent |
| `bind_now_relro` | pass | bind_now=True gnu_relro=True |
| `cortex_a55_base_abi` | pass | AArch64 base ABI, e_flags=0; no higher-ISA attributes required |
| `compiler_bootlin_gcc14_3` | pass | GCC: (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0 |
| `no_allocated_host_paths` | pass | host paths only in debug/non-alloc sections (97) |
| `no_host_paths_internal_reference` | warn | debug/non-alloc host paths present (97); internal artifact only |
| `no_debug_sections_internal` | warn | debug sections present (8); not for distribution |
| `no_vulkan_references` | pass | libvulkan/vkCreate hits=0 |
| `boot_trust_internal_unsealed` | warn | unsealed runtime (expected for internal full-link reference) |
| `glibc_requirements_satisfied` | pass | required max=GLIBC_2.34 <= available GLIBC_2.41 (toolchain-sysroot, release 2.41) |
| `readelf_crosscheck` | pass | readelf needed=['libSDL2-2.0.so.0', 'libm.so.6', 'libc.so.6', 'ld-linux-aarch64.so.1'] interp='/lib/ld-linux-aarch64.so.1' |
| `objdump_recognizes_aarch64` | pass | /home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin/aarch64-buildroot-linux-gnu-objdump GNU objdump (GNU Binutils) 2.43.1: /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed:     file format elf64-littleaarch64 architect... |
| `sdl_symbols_exported_by_rootfs_libSDL2` | pass | imports=50 rootfs_exports=839 missing=[] |
| `strong_symbols_resolve_in_sdk` | pass | strong_undefined=149 missing=[] |
| `weak_symbols_optional` | pass | weak_missing(optional)=['_ITM_deregisterTMCloneTable', '_ITM_registerTMCloneTable', '__gmon_start__'] |
| `glibc_requirements_satisfied` | pass | required max=GLIBC_2.34 <= available GLIBC_2.41 (toolchain-sysroot) |

### ELF

- SHA-256: `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b`; bytes=58349312
- ELF64 little EXEC AArch64; entry=0x20004000; flags=0x0
- Interpreter: `/lib/ld-linux-aarch64.so.1`; NEEDED: `['ld-linux-aarch64.so.1', 'libSDL2-2.0.so.0', 'libc.so.6', 'libm.so.6']`
- RPATH/RUNPATH: `None` / `None`; bind_now=True relro=True
- Comment: `['GCC: (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0']`; debug sections: `['.debug_aranges', '.debug_info', '.debug_abbrev', '.debug_line', '.debug_str', '.debug_line_str', '.debug_loclists', '.debug_rnglists']`
- GLIBC required max: `GLIBC_2.34`; checked against `toolchain-sysroot` ok=True
- Dynamic symbols: exports=6 undefined=152 strong=149 SDL_imports=50; SDL missing=[]; strong missing=[]
- Host paths: total=97 alloc=0 debug=97 sections={'.debug_line_str': {'alloc': False, 'count': 97}}
- Cortex-A55 compatibility: True (base AArch64 ELF (no SVE/BTI/PAC property notes); baseline built with -march=armv8-a; Cortex-A55 is ARMv8.2-A)
- `file`: ELF 64-bit LSB executable, ARM aarch64, version 1 (SYSV), dynamically linked, interpreter /lib/ld-linux-aarch64.so.1, for GNU/Linux 3.7.0, with debug_info, not stripped
- `readelf`: GNU readelf (GNU Binutils) 2.47; needed cross-check ok
- `objdump`: GNU objdump (GNU Binutils) 2.43.1 -> True

