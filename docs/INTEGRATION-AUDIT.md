# Pinned upstream and platform audit

Upstream: https://github.com/Andresac90/OOT-64-3DS-Port/tree/2e5f586466b95fd64eb82914a1fc5e83e3de3f94

**Historical audit:** this describes the initial source review and proposed
boundaries. Subsequent native-ABI patches implement the real interpreter,
replay, DMA/asset ABI, pause/preview, S2DEX, lens, and floor panel; consult
[VALIDATION.md](VALIDATION.md) for current evidence and remaining gates.
Do not treat initial "not integrated" descriptions as the current status.

## Renderer boundary (initial source review)

The donor already has a general `GfxRenderingAPI` in `port/src/gfx/`, and the
portable triangle stream is 13 floats/vertex (clip position, two UVs, shade,
stereo). Its 64-bit combiner key carries both RGB/alpha cycles. The GLES module
implements that interface and a native 320x240 target. The donor's faster paths
have direct Citro3D dependencies inside `gfx_pc.c`; simply assigning this API
would not connect them. The following groups were identified in the pinned file:

| Direct calls | Required Linux integration |
|---|---|
| `gfx_citro3d_draw_indexed`, `gfx_citro3d_idx_push`, `gfx_citro3d_vtx_reserve`, `gfx_citro3d_vtx_write`, `gfx_citro3d_vbo_info` | Feed native GLES batches, with stable geometry and explicit draw lifetime. |
| `gfx_citro3d_gpu_palette`, `gfx_citro3d_gpu_vbo`, `gfx_citro3d_gpu_params`, `gfx_citro3d_gpu_cull`, `gfx_citro3d_raw_mode`, `gfx_citro3d_raw_ready`, `gfx_citro3d_raw_params`, `gfx_citro3d_raw_vbo` | Connect donor palette/raw vertex data to native shader inputs. The new raw GLES route is tested independently, not connected to these calls. |
| `gfx_citro3d_rec_begin`, `gfx_citro3d_rec_direct`, `gfx_citro3d_rec_end`, `gfx_citro3d_rec_abort`, `gfx_citro3d_replay`, `gfx_citro3d_replay_variant` | Record an immutable native render sequence once per logic update; replay real geometry with donor-interpolated matrices/animation data. No copying PICA commands. |
| `gfx_citro3d_set_draw_id`, `gfx_citro3d_set_stereo_mode`, `Port3ds_SetDrawTarget` | Separate diagnostics, remove 3DS stereoscopy from the RG DS path, implement target changes/ownership and depth access. |
| `svcGetSystemTick`, `svcQueryMemory`, `Port3ds_MaybePumpAudio` and other `Port3ds_*` helpers | Use Linux clock, memory, and audio scheduling. Do not assume 3DS kernel APIs. |

The 3DS matrix rows include portrait rotation and PICA depth conversion; use
native GLES clip-space matrices, not those rows unchanged. The new backend's
raw vertex route accepts the donor-compatible 16-byte layout, up to 18 matrices,
model-space directional lights, fog and UVs; it does not yet handle donor
processed 56-byte vertices, skinned deltas, camera-space lighting, texgen or
near-eye fallbacks. Full command-record lifetime, dynamic state, framebuffer
textures, depth reads, coverage/blending, S2DEX and equivalence with real
scenes are not established. Do not advertise N64-accurate pixels based on
simple GLES fixtures. The combiner uses float evaluation and decal handling
is approximate.

## Lower screen and platform

The actual donor game-side hooks are documented in `docs/3ds-touch-panel.md`:
`src/code/z_map_exp.c`, `z_map_mark.c`, `z_parameter.c`, `z_kaleido_setup.c`,
`src/overlays/actors/ovl_player_actor/z_player.c`, and `port/src/ultra_shims.c`.
The module reads `PortMinimap`, `PortHudInfo`, equipped item icon data and sends
`gPortTouchOcarina`, `gPortTouchBoots`, `gPortTouchPage` and controller bits.
It must run with valid donor data lifetime on the owning thread. The donor's
conditional guards, input pumping and pause/cutscene logic must be retained
when connecting it to the real game. Dungeon floor selection and exact donor
panel artwork/layout are not implemented. The fixtures provide mock values,
not actual game state. No gameplay inventory change has been confirmed.

`port/src/3ds_main.c` owns the actual gameplay loop, pacing and input;
`audio_3ds.c` owns the mixer/task and platform PCM plumbing. The SDL module
implements the platform PCM sink and controller interface, not the donor
mixer/task execution. Linux paths must isolate new saves and settings;
no donor hardcoded `sdmc:` path or existing port path is used for release.

Do not globally set `__3DS__` on Linux: it guards not just libctru calls but
asset swizzling, game HUD exports, matrix and replay semantics. The portable
semantics must be explicitly separated from platform code.

## ABI decision

BananaOS v0.6.0 source uses `BR2_aarch64=y` and the AArch64 Bootlin glibc
external toolchain, while the kernel config has `CONFIG_COMPAT=y`.
The Mesa build is 25.0.7 with the tiler backport, not a complete Mesa 25.2
upgrade. The two SDL panel patches implement the stacked offscreen driver,
GBM scanout and bottom-touch remapping. Those patches are not emulated here.

ARM32 execution in the kernel does not establish ARM32 EGL/GLES/Panfrost, GBM,
SDL and audio compatibility. `tools/audit_sdk.py` inspects the actual extracted
rootfs when supplied. The actual release binaries, target SDK and device
were not available for this development round. AArch64 is a provisional
choice for the stock graphics stack, not a completed ARM64 game port. The
original donor has explicit 32-bit assumptions in `Makefile.3ds` and
`ultra_shims.c`; its pointer/asset/segment and libultra ABI must be audited
before any full native build. There is no graphical IPC fallback.

Firmware source references:
- https://github.com/JorreFog/BananaLinux/blob/v0.6.0/buildroot/configs/banana_rgds_plus_defconfig
- https://github.com/JorreFog/BananaLinux/blob/v0.6.0/buildroot/board/rgds/linux-rocknix.config
- https://github.com/JorreFog/BananaLinux/blob/v0.6.0/buildroot/patches/sdl2/0001-banana-panels.patch
- https://github.com/JorreFog/BananaLinux/blob/v0.6.0/buildroot/patches/sdl2/0002-banana-zero-copy-panels.patch
