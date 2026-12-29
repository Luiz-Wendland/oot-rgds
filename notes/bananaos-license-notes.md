# Notas de trabalho — compatibilidade, SDK/ELF e licença (p3/docs)

**Data:** 2026-12-25 · Base `187bb92` · Worktree `/home/luiz/dev/oot-rgds-phase3/work/wt-docs` (branch `p3/docs`).
Notas operacionais da frente docs; os entregáveis formais estão em `reports/`.

## BananaOS ao vivo

- `git ls-remote https://github.com/Bananalinux/BananaLinux.git` → 119 refs de heads/tags (93 heads, 26 tags); sem mudança face à Fase 2.
- `gh release list -R Bananalinux/BananaLinux --limit 10`: Latest = `v0.8.1` (2026-12-18), depois `v0.8.0`, `v0.7.0`, `v0.6.0.1`, `v0.6.0`, `v0.5.3.6`…; sem release nova.
- Clone bare temporário de leitura em `/tmp/opencode/banana-live.git` (bare, `--filter=blob:none`; tags fetched) para `git show`/`diff` sem tocar no repositório de auditoria nem worktrees.
- SHAs: `v0.6.0.1=26cd684d`, `v0.7.0=e66e5234`, `v0.8.0=2c04ba1c`, `v0.8.1=c2d91a2c`, `main=4323ca9d`, `fix/0.8.2-rc2=df373a89`.
- `main` não contém `v0.8.1` (`rev-list --left-right --count v0.8.1...main` = `33 2`; merge-base `5aa0e8de`), `VERSION=0.7.0`.
- `fix/0.8.2-rc2`: 23 commits sobre `v0.8.1`, `VERSION=0.8.2-rc2`, sem tag; diff relevante só remove `sdl2/0004` (65 linhas); 25 patches de kernel = 25; Mesa 25.0.7 igual; `run-port` igual (2 linhas).
- Stack v0.6.0.1→v0.8.1: Linux `7.2.7-banana` (22→25 patches), Mesa 25.0.7 (0001 cast/pack, 0002 tiler hierarchy), SDL2 2.32.10 (0001/0002 → +0003/0004 em 0.8.0), libdrm 2.4.131; toolchain Bootlin 2025.08-1 GCC 14.3/glibc 2.41; `pending-patches/linux/0001-drm-rockchip-vop2-start-video-ports-in-step.patch` presente e **não aplicado** em 0.8.1/rc2.
- `run-port` em 0.8.1: `one_panel_dark top follow` (2 linhas), `HOME=/data/home`, `SDL_KMSDRM_FIRST=${BANANA_TOP:-DSI-2}`, `SDL_KMSDRM_REQUIRE_DRM_MASTER=0`; sem `MESA_SHADER_CACHE_DIR`; `systems.conf [ports] perf=performance`.
- `fix/0.8.2-rc2`: malloc tuning glibc só no `run-3ds` (não `run-port`); `clock_floor`; fix rumble atômico; touch wake; SDL 0004 removido.
- Outros remotos: `oot-rgds` sem mudanças (main `4c7f378`, exp `187bb92`, releases v1.0.0 Latest + rc.1–rc.3); doador `Andresac90/OOT-64-3DS-Port` HEAD `2e5f5864…`.

## SDK local e rootfs

- `/home/luiz/dev/oot-rgds-phase3/sdk`:
  - `toolchain/`: Bootlin `aarch64--glibc--stable-2025.08-1`; GCC 14.3.0 (`Buildroot 2021.11-18033-g83947c7bb6`), binutils 2.43.1, gdb 15.2, glibc 2.41-70-g1502…, linux headers 5.4.296; sysroot libc define até `GLIBC_2.41` (release 2.41).
  - `SDL2/include`: headers 2.32.10.
  - `libdrm/`: fonte 2.4.131.
  - `rootfs/usr/lib`: 7 arquivos regulares (+ symlinks): libasound 2.0.0, libdrm 2.131.0, libEGL 1.0.0, libgbm 1.0.0, libGLESv2 2.0.0, libSDL2 0.3200.10, libudev 0.1; mtime 2026-10-28.
- `sdk/rootfs` é subset da imagem v0.5.0: `libSDL2` tem o mesmo SHA `9f0342…` do extraído em `banana-native-ports/build/sdl-sdk/runtime` (imagem `banana-rgds-plus.img.gz` v0.5.0, SHA `9001776…`; `docs/PROVENANCE.md:5` cita BananaLinux v0.5.0 `0187b0fd…`). Strings `SDL_BANANA_PANELS/TOP/READBACK/TRACE` e `SDL-release-2.32.10`; Mesa 25.0.7 implícita em libEGL/libGLESv2 (`libgallium-25.0.7.so`).
- Nota: a Fase 1 dizia que o `libSDL2` do SDK antigo “não tem os patches Banana”; o binário local tem strings `SDL_BANANA_*`, mas continua sendo da imagem 0.5.0, não prova os patches 0003/0004 de 0.8.1. Tratar como evidência de ABI/SONAME, não de patch set 0.8.1.
- Faltam no subset: `libc.so.6`, `libm.so.6`, `ld-linux-aarch64.so.1`, `libgallium-25.0.7.so`; falta `/etc/banana/{version,board,stage}`. `audit_compat` usa sysroot do toolchain como fallback de glibc e registra o gap.

## ELFs e ZIP

- `reference/baseline-player/runtime.fixed`: SHA `0ffc4f60…`, 58.349.312 B, ELF64 AArch64 ET_EXEC, interp `/lib/ld-linux-aarch64.so.1`, NEEDED 4 permitidos, sem RPATH/RUNPATH/TEXTREL/Vulkan, BIND_NOW/RELRO, glibc máx 2.34, 50 imports SDL todos exportados pelo libSDL2 do subset, 149 fortes resolvidos (3 fracos opcionais ausentes), GCC 14.3 `.comment`; 8 seções debug + 97 host paths `/home/luiz/dev/oot-rgds-phase3/...` em `.debug_line_str`; trust/restore table zeradas (unsealed). `link-report.json`: `source_only_full_link_verified_unsealed`, `runtime_reconstruction_verified:false`, `package_approved:false`, `physical_test:false`. **Interno, não distribuir.**
- `dist/oot-rgds-plus-phase3-reference.zip`: SHA `acfa94e5…`, 16.873.512 B, 33 entradas (31 arquivos + 2 dirs), CRC OK; closure 31/31, 26 módulos prep com bytes revisados; permissões 0755 launcher/game.elf, 0644 demais; único path com espaço `Ocarina of Time.sh` (dirname citado); sem ROM/saves/cache/creds/arte; `THIRD_PARTY_NOTICES.md` presente, `LICENSE` ausente; `game.elf` SHA `23e3520b…`, 10.999.200 B, NOBITS 1006 payload, 173 spans zero, 1651 seções, sem debug/host paths; trust selada (page 4096|ROMFREE 0x80000000, identity `6d3b6c70…`, manifest `82bf4e10…`); recipe `format=2`, `unresolved=[]`, 1179 ranges (1006+173), runtime_sha256 OK, reference_contract `95ee1f7a…` = gzip de `contracts/romfree-recipe.json.gz`, provenance `public_release_approved:false`; audit_digest `da2f5227…`; loader table OK. `audit_package.py` exit 0 com os mesmos números. **Candidato interno de revisão.**
- `reference/oot-rgds-baseline-187bb92.tar.gz`: SHA `7e24f6f5…`, 588 membros (567 arquivos), sem ROM/saves/creds; contém arte/screenshots/branding/evidence/contratos; snapshot interno.
- Ferramentas: `readelf 2.47`, `file 5.48`, `nm 2.47`, `objdump` SDK 2.43.1; saídas em `reports/evidence/elf_tools_readelf_file_nm_objdump.txt`.

## Licença/proveniência

- `LICENSE` (186 B) não é licença ampla; remete a `THIRD_PARTY_NOTICES.md`.
- 4 funções do doador “not cleared for redistribution” (`docs/development/native-monolith.md:788-822`) e presentes em `game.elf`/`runtime.fixed`: `Camera_Normal1`, `Camera_Unique1`, `Minimap_Draw`, `EnEncount1_SpawnStalchildOrWolfos`.
- Contratos: `contracts/romfree-{declarations,layout,payload,tables}.provenance.json` status `*_no_release_approval`; `romfree-recipe.provenance.json` `structural_reconstruction_metadata_private_review_only` + `public_release_approved:false`.
- `THIRD_PARTY_NOTICES.md` sem texto completo de stb/MIT; sem menção/licença da Dobra (código `dobra.h`/`dobra_frame.c` idêntico a `dobra-rgds` main `8dc8194`, cf. `docs/UNIFICATION-LEDGER.md:205-210`); SDL2 zlib citada na tabela, lib não redistribuída no ZIP.
- Arte no repo: `branding/icon.webp`, SVGs README, `docs/screenshots/*.png` (não no ZIP); logs/evidências em `evidence/` e `docs/development/history/` (não auditados por privacidade; não no ZIP).
- Nada de `LICENSE`/`THIRD_PARTY_NOTICES` foi editado.
- **Atualização 2026-12-29:** o item da Dobra foi resolvido. `port/dobra.h`/`port/dobra_frame.c`/`port/dobra_frame.h` viraram o módulo próprio `port/panel_frame.c`/`port/panel_frame.h` (mesmo titular, comportamento igual, API de backend não usada removida) e a atribuição entrou em `THIRD_PARTY_NOTICES.md`. O texto completo de stb/MIT e a licença zlib da SDL2 foram adicionados ao `THIRD_PARTY_NOTICES.md` em 2026-12-29.

## Decisões/gates

- G0–G5: apenas offline/parcial na base; G6 bloqueado; G7 não executado (física futura, sem pedido de teste). C6 = hipóteses de aparelho (ver `reports/GATES_G0_G7_STATUS.md`).
- Evidências brutas em `reports/evidence/`; relatórios em `reports/`.
