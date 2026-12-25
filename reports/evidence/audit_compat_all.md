# Static compatibility audit

- Status: **warn**
- Tool: `tools/phase3/audit_compat.py` (stdlib-only; readelf/file/nm/objdump cross-checks when present)
- Targets: 4
- Warnings: /home/luiz/dev/oot-rgds-phase3/dist/oot-rgds-plus-phase3-reference.zip: package has THIRD_PARTY_NOTICES.md but no LICENSE file; current LICENSE is not a broad grant (G6); /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed: debug/non-alloc host paths present (97); internal artifact only; /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed: debug sections present (8); not for distribution; /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed: unsealed runtime (expected for internal full-link reference); /home/luiz/dev/oot-rgds-phase3/reference/oot-rgds-baseline-187bb92.tar.gz: source snapshot contains 567 files including art/captures/private logs; not a public release artifact; /home/luiz/dev/oot-rgds-phase3/sdk/rootfs: metadata={'version': None, 'board': None, 'stage': None}; /home/luiz/dev/oot-rgds-phase3/sdk/rootfs: missing=['libc.so.6', 'libm.so.6', 'ld-linux-aarch64.so.1', 'libgallium-25.0.7.so'] needed_missing=['libgallium-25.0.7.so']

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

## package_zip: `/home/luiz/dev/oot-rgds-phase3/dist/oot-rgds-plus-phase3-reference.zip`

- Status: **warn** (distributable)
- Warnings: package has THIRD_PARTY_NOTICES.md but no LICENSE file; current LICENSE is not a broad grant (G6)

| Check | Status | Detail |
|---|---|---|
| `zip_crc` | pass | all CRCs valid |
| `zip_exact_closure` | pass |  |
| `paths_with_spaces_expected` | pass | paths=['Ocarina of Time.sh'] |
| `elf_parse` | pass | ELF64 little-endian AArch64; 1651 sections |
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
| `no_host_paths` | pass | total=0 alloc=0 debug=0; sections={} |
| `no_debug_sections` | pass | debug_sections=[] |
| `no_vulkan_references` | pass | libvulkan/vkCreate hits=0 |
| `boot_trust_sealed` | pass | sealed trust present |
| `overlay_restore_table_valid` | pass | size=4104 expected=4104 |
| `overlay_table_sealed` | pass | restore table populated |
| `glibc_requirements_satisfied` | pass | required max=GLIBC_2.34 <= available GLIBC_2.41 (toolchain-sysroot, release 2.41) |
| `readelf_crosscheck` | pass | readelf needed=['libSDL2-2.0.so.0', 'libm.so.6', 'libc.so.6', 'ld-linux-aarch64.so.1'] interp='/lib/ld-linux-aarch64.so.1' |
| `objdump_recognizes_aarch64` | pass | /home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin/aarch64-buildroot-linux-gnu-objdump GNU objdump (GNU Binutils) 2.43.1: /tmp/rgds-compat-audit-2nax6btv/oot-rgds-plus/game.elf:     file format elf64-littleaarch64 architecture: aarch64, fl... |
| `sdl_symbols_exported_by_rootfs_libSDL2` | pass | imports=50 rootfs_exports=839 missing=[] |
| `strong_symbols_resolve_in_sdk` | pass | strong_undefined=149 missing=[] |
| `weak_symbols_optional` | pass | weak_missing(optional)=['_ITM_deregisterTMCloneTable', '_ITM_registerTMCloneTable', '__gmon_start__'] |
| `recipe_envelope` | pass | keys=['format', 'ranges', 'reference_contract_sha256', 'runtime_sha256', 'unresolved'] |
| `recipe_format_v2` | pass | format=2 |
| `recipe_unresolved_empty` | pass | unresolved=[] |
| `recipe_runtime_sha256_matches_elf` | pass | recipe=23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553 elf=23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553 |
| `payload_section_count_1006` | pass | found=1006 |
| `payload_sections_nobits` | pass | non-NOBITS=[] (count=0) |
| `boot_trust_present` | pass | section present |
| `boot_trust_section_shape` | pass | type=1 flags=2 size=68 |
| `boot_trust_romfree_flag` | pass | page_field=0x80001000 |
| `boot_trust_page_size` | pass | page_size=4096 |
| `boot_trust_manifest_digest` | pass | expected=82bf4e108d71def1f69c42ac0169fbf061094d673c691b6e33947d6484ae1617 manifest=82bf4e108d71def1f69c42ac0169fbf061094d673c691b6e33947d6484ae1617 |
| `boot_trust_code_identity` | pass | identity=6d3b6c7066cd7062ad163c65be2b36be2a4d788e078d5c91230852b059b64d22 code=6d3b6c7066cd7062ad163c65be2b36be2a4d788e078d5c91230852b059b64d22 |
| `payload_reservations_layout` | pass | 1006 NOBITS payload reservations, 1006 distinct page windows |
| `overlay_table_shape` | pass | size=4104 count=173 |
| `overlay_restore_spans` | pass | 173 zero-filled restore spans in writable overlay data |
| `recipe_ranges_closure` | pass | recipe=1179 expected=1179 |
| `overlay_identity_digest` | pass | elf=da2f5227199091014cc4ca36081d228db047ad2d23c13c09286d9f2620d81473 computed=da2f5227199091014cc4ca36081d228db047ad2d23c13c09286d9f2620d81473 |
| `overlay_recipe_digest` | pass | elf=82bf4e108d71def1f69c42ac0169fbf061094d673c691b6e33947d6484ae1617 manifest=82bf4e108d71def1f69c42ac0169fbf061094d673c691b6e33947d6484ae1617 |
| `loader_table_closure` | pass | count=1006 table_rows=1006 sections=1006 |
| `reference_contract_sha256` | pass | recipe=95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d contract=95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d |
| `provenance_release_flag` | pass | public_release_approved is false (internal review only; G6/LIC-04 open) |
| `notices_included` | pass | THIRD_PARTY_NOTICES.md bytes=15828 |
| `notices_have_license_sections` | pass | core notice sections present |
| `launcher_handles_path_with_spaces` | pass | uses quoted dirname of $0 |
| `license_file_included` | warn | package has THIRD_PARTY_NOTICES.md but no LICENSE file; current LICENSE is not a broad grant (G6) |
| `no_rom_or_retail_payload_members` | pass | suspicious_extensions=[] rom_magic=[] |
| `no_saves_cache_or_credentials` | pass | names=[] creds=[] |
| `no_art_or_captures_in_package` | pass | images=[] |

### ELF

- SHA-256: `23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553`; bytes=10999200
- ELF64 little EXEC AArch64; entry=0x20004000; flags=0x0
- Interpreter: `/lib/ld-linux-aarch64.so.1`; NEEDED: `['ld-linux-aarch64.so.1', 'libSDL2-2.0.so.0', 'libc.so.6', 'libm.so.6']`
- RPATH/RUNPATH: `None` / `None`; bind_now=True relro=True
- Comment: `['GCC: (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0']`; debug sections: `[]`
- GLIBC required max: `GLIBC_2.34`; checked against `{'source': 'toolchain-sysroot', 'release': '2.41', 'max_glibc': 'GLIBC_2.41', 'path': '/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/aarch64-buildroot-linux-gnu/sysroot/lib/libc.so.6'}` ok=True
- Dynamic symbols: exports=6 undefined=152 strong=149 SDL_imports=50; SDL missing=[]; strong missing=[]
- Host paths: total=0 alloc=0 debug=0 sections={}
- Cortex-A55 compatibility: True (base AArch64 ELF (no SVE/BTI/PAC property notes); baseline built with -march=armv8-a; Cortex-A55 is ARMv8.2-A)
- `file`: ELF 64-bit LSB executable, ARM aarch64, version 1 (SYSV), dynamically linked, interpreter /lib/ld-linux-aarch64.so.1, for GNU/Linux 3.7.0, not stripped
- `readelf`: GNU readelf (GNU Binutils) 2.47; needed cross-check ok
- `objdump`: GNU objdump (GNU Binutils) 2.43.1 -> True

### Recipe / sealed layout

- format=2 unresolved=[] ranges=1179 overlay_spans=173 runtime_sha256=23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553
- reference_contract_sha256=95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d public_release_approved=False

### Archive

- sha256=acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4 bytes=16873512 members=33 files=31 dirs=2
- paths with spaces: `['Ocarina of Time.sh']`; license_included=False
- closure: expected=31 prep_modules=26 missing=[] unexpected=[]
- safety: suspicious_extensions=[] rom_magic=[] credentials=[] art=[]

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

