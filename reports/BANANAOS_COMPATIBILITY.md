# Compatibilidade BananaOS — Fase III (docs)

**Data da verificação ao vivo:** 2026-12-25 (UTC) · **Base do port:** `187bb92e49466f5586a6da11594ab156d599702b`
**Escopo:** releitura dos remotos/arquivos locais, comparação de `v0.8.1`, `fix/0.8.2-rc2`, `main`, `v0.6.0.1` e implicações para o port Phase 3. Nenhum SSH, teste físico, build ou alteração de sistema foi executado nesta frente. Classes: C2 (código/config), C4 (release/docs), C6 (hipótese que exige aparelho).

## 1. Sumário executivo

1. **Última release estável real: `v0.8.1`** — commit `c2d91a2ccc60c0635d1de1171a0ef874fece658b` (2026-12-18), `Latest`, não-prerelease, `VERSION=0.8.1`. É hotfix de imagem/GPT (#582) que reempacota o `v0.8.0`; o rootfs ainda se declara `stage = Beta` (`system/rootfs/etc/banana/stage`). O `version`/`board` do rootfs são gerados no post-build a partir de `VERSION` (`buildroot/board/rgds/post-build.sh:10-18`), não versionados no source tree.
2. **Nada mudou nos remotos desde a Fase 2 (mesmo dia):** releitura de `Bananalinux/BananaLinux` (119 refs de heads/tags, 26 tags, 93 heads; releases inalteradas), `Luiz-Wendland/oot-rgds` e `Andresac90/OOT-64-3DS-Port` (HEAD `2e5f5864…`) confirma os mesmos commits. `v0.8.1` continua Latest; `fix/0.8.2-rc2` continua sem tag/release.
3. **`fix/0.8.2-rc2` = `df373a89487c6ba420628d9a6ad2abc9542f99af`** (2026-12-22), `VERSION=0.8.2-rc2`, 23 commits após `v0.8.1`, **não lançado**. Remove o patch SDL `0004` (#605), adiciona malloc tuning glibc só no `run-3ds`, `clock_floor` no `rcS`, fix de rumble atômico (#471), toque que acorda painel inferior (#519), entre outros; **não altera Mesa/kernel/patches de GPU/VOP2/DTS/run-port/systems.conf**.
4. **`main` = `4323ca9d7caeda0cf92d28e6c52359a2d1a19ada`** (2026-12-18), `VERSION=0.7.0`, **não contém `v0.8.1`**: divergiu (33 atrás / 2 à frente; merge-base `5aa0e8de`), e mantém apenas SDL 0001/0002. Não usar `main` como alvo de compatibilidade do 0.8.1.
5. **Stack gráfica inalterada de `v0.6.0.1` a `v0.8.1`:** Linux **7.2.7-banana**, Mesa/Panfrost **25.0.7** (mesmos patches 0001/0002), SDL2 **2.32.10** (0001/0002 em 0.6.0.1; +0003/0004 em 0.8.0/0.8.1), libdrm **2.4.131**, Buildroot **2026.02.3** / Bootlin GCC **14.3.0** / glibc **2.41**. Atualizar firmware de 0.6.0.1 para 0.8.1 **não traz GPU/Mesa/kernel mais novos**; nenhum ganho de FPS/GPU é afirmado (C2/C6).
6. **Patch VOP2 de alinhamento dos painéis continua pendente e não aplicado** em `v0.8.1` e `fix/0.8.2-rc2`: `buildroot/pending-patches/linux/0001-drm-rockchip-vop2-start-video-ports-in-step.patch`. Sincronia de início entre os dois VPs não é garantida pelo stock (C6).
7. **Regressões 0.8.x que afetam o port:** `run-port` da linha 0.8.x chama `one_panel_dark top follow` (marcador `/run/banana/panel-off` com 2 linhas); o patch SDL 0004 em 0.8.1 dá foco de mouse mas não de teclado à janela offscreen (joystick pode ser ignorado sem `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1`). O `exp@187bb92` já tem as proteções port-side; `main`/v1.0.0 não. `fix/0.8.2-rc2` remove 0004, mas mantém `run-port` com 2 linhas.

## 2. Referências e versões verificadas ao vivo

| Ref | Commit | Data (commit) | `VERSION` / estado |
|---|---|---|---|
| `v0.6.0.1` | `26cd684dece12c90ddc5c71165a98c95085d9d6b` | 2026-12-04 | `0.6.0.1`; Pre-release; ambiente histórico |
| `v0.7.0` | `e66e52342ad42cb8346a5534403ef1ba4be55ea3` | 2026-12-09 | `0.7.0`; Pre-release |
| `v0.8.0` | `2c04ba1c61a88284f231a6fd1ca883e0034dac33` | 2026-12-16 | `0.8.0`; linha `release/0.8.0` |
| **`v0.8.1`** | **`c2d91a2ccc60c0635d1de1171a0ef874fece658b`** | 2026-12-18 | **`0.8.1`; Latest, não-prerelease; `stage=Beta`**; repack do 0.8.0 |
| `main` | `4323ca9d7caeda0cf92d28e6c52359a2d1a19ada` | 2026-12-18 | `0.7.0`; default branch; 33 atrás/2 à frente de `v0.8.1` |
| `fix/0.8.2-rc2` | `df373a89487c6ba420628d9a6ad2abc9542f99af` | 2026-12-22 | `0.8.2-rc2`; branch/dev, **sem tag/release** |

## 3. Comparativo por componente

| Subsistema | `v0.6.0.1` | `v0.8.0` / `v0.8.1` | `main` (`4323ca9d`) | `fix/0.8.2-rc2` (`df373a89`) |
|---|---|---|---|---|
| Kernel | Linux `7.2.7` (tarball `gregkh/linux` tag `v7.2.7`) + `CONFIG_LOCALVERSION="-banana"`; 22 patches | Mesmo `7.2.7-banana`; **25** patches (board/DTS/áudio/suspend etc.) | Mesmo `7.2.7-banana` + 25 patches | `7.2.7-banana` + 25 patches; única mudança de driver é fix de rumble no `rocknix-singleadc-joypad.c`; VOP2 alignment continua só em `pending-patches` (não aplicado) |
| Mesa / Panfrost | `25.0.7` (`mesa3d-panfrost`), Panfrost-only, sem Vulkan/LLVM; patches 0001 (cast/pack) e 0002 (tiler hierarchy) | Idêntico | Idêntico | Idêntico |
| EGL / GBM / libdrm | Buildroot 2026.02.3; libdrm `2.4.131`; EGL/GBM via Mesa; SDL zero-copy | Idêntico | Idêntico | Idêntico |
| SDL2 | `2.32.10`; patches `0001-banana-panels` e `0002-banana-zero-copy-panels` | `2.32.10`; **0001/0002/0003(touch)/0004(offscreen mouse focus)** | `2.32.10`; só **0001/0002** (não herdou 0003/0004) | `2.32.10`; **0001/0002/0003**; `0004` **removido** (`ba3907ed`, #605) |
| VOP2 / KMS | 2 CRTCs; scaler VOP2 BIC/BIL; sem writeback/syncobj/async; RGA desligado; patch alinhamento pendente | Mesmo; + `GAMMA_LUT`/retry/log no `banana-ui`/KMS | Mesmo | Mesmo; sem mudança de DRM/VOP2 |
| Painéis / `run-port` | `run-port` chama `one_panel_dark top` (1 linha); `HOME=/data/home`, `XDG_*`, `SDL_KMSDRM_FIRST=${BANANA_TOP:-DSI-2}`, `SDL_KMSDRM_REQUIRE_DRM_MASTER=0` | `run-port` chama `one_panel_dark top follow` (2 linhas); `bananad` `panel_follow`; `systems.conf [ports] perf=performance` | `main` ainda usa 1 linha; port `exp` aceita 1/2 linhas; não tem 0003/0004 | Igual a 0.8.1 em `run-port` (2 linhas) e `systems.conf`; remove só SDL 0004 |
| Cache / env | Mesa shader cache default-on via `HOME=/data/home`; `run-port` não define `MESA_SHADER_CACHE_DIR` | Idêntico | Idêntico | Idêntico; malloc tuning (`MALLOC_ARENA_MAX=2`, `MMAP/TRIM_THRESHOLD_=131072`) só em `run-3ds`, **não** em `run-port` |
| DTS / áudio / suspensão | 2 DTS; áudio base | 0.7.0: ramoops + calibração joypad; 0.8.0/0.8.1: IMU ICM42607, OTG dual-role, `rockchip_suspend`/BL31 no Plus, `audio-graph-card2` refcount/amp start/mic | Herda base 0.8.0 (mas `VERSION=0.7.0`; sem 0003/0004 SDL) | Sem mudança de DTS/áudio/ALSA no rc2 |
| Toolchain / ABI | Bootlin `aarch64--glibc--stable-2025.08-1` (GCC 14.3.0, binutils 2.43.1), glibc 2.41; SONAMEs estáveis (`libSDL2-2.0.so.0`, libc/libm/ld aarch64) | Idêntico | Idêntico | Idêntico |
| APIs Expo para o port | SDL `SDL_BANANA_PANELS/TOP`, `SDL_BANANA_READBACK`, offscreen/GBM, zero-copy via patches 0001/0002 | + evdev touch focus (0003); regressão de foco de teclado com 0004 | Só 0001/0002; `main` falha `run-port` 0.8.x de 2 linhas se não tratar | 0004 removido; `run-port` 2 linhas continua |

**Diff relevante `v0.6.0.1..v0.8.1`:** +3 patches de kernel (inclui refcount `audio-graph-card2`, BL31 suspend, SoC/BSP) e +2 patches SDL (0003/0004); Mesa/`run-port` não mudaram em substância de GPU. **Diff `v0.8.1..fix/0.8.2-rc2` nos caminhos gráficos/plataforma:** apenas remoção de `buildroot/patches/sdl2/0004-offscreen-panels-mouse-focus.patch` (65 linhas); nenhum diff em Mesa, kernel-patches (contagem 25=25), DTS, `run-port` ou `systems.conf`.

## 4. Oficial × patch × colaboração (implicações para o Phase 3)

- **Oficial `v0.8.1` (usável sem alterar firmware):** SDL2 patchado do firmware com `SDL_BANANA_PANELS=stack`/`SDL_VIDEODRIVER=offscreen`/`SDL_KMSDRM_*`; zero-copy GBM/2 page flips via SDL 0002; `one_panel_dark top follow`/`bananad panel_follow`; cache Mesa default-on; GLES 3.1 Panfrost 25.0.7; profiling/devfreq stock; governor/perfis stock; `banana-panel-tune` (~60 Hz no Plus).
- **Patch/colaboração (não stock, não assumir):** alinhamento VOP2 (`pending-patches`, não aplicado); KMS/DRM direto do port com BOs/CRTCs independentes e lower dirty (o `run-port` não recebe lease; `SDL_BANANA_PANELS=stack` é o caminho stock); AFBC forçado/controlável; remoção do 0004 (só em `fix/0.8.2-rc2` não lançado; workaround port-side é `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1`); malloc tuning no `run-port` (não existe); Mesa > 25.0.7 (não é caminho oficial; Mesa 25.0.7 é a última série sem LLVM/OpenCL C para Panfrost).
- **Implicações diretas para o port Phase 3:**
  1. Fixar a compatibilidade em **BananaOS `v0.8.1`** (mesma stack de 0.6.0.1), sem depender de `fix/0.8.2-rc2` nem de `main`.
  2. Manter o ELF com `DT_NEEDED` apenas `libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1`; **sem Vulkan**, sem RPATH/RUNPATH, sem bibliotecas EGL/GBM/GLES/drm/ALSA no `DT_NEEDED` (entram via SDL do firmware). Validado estaticamente em `reports/SDK_AND_ELF_VALIDATION.md`.
  3. No arranque handheld: limpar `SDL_BANANA_READBACK` (qualquer valor força readback), definir `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1` antes do SDL_Init em 0.8.1 e aceitar marcador `panel-off` de 1 ou 2 linhas (`top` ou `top follow`); código base `187bb92` já contém essas proteções e fixtures.
  4. Não usar lógica que presuma `fix/0.8.2-rc2` (0004 removido) ou patch VOP2 aplicado. Não modificar firmware/kernel/governador para obter ganho. KMS direto/lower independente permanece hipótese opt-in de laboratório (C6), não caminho oficial do `run-port`.
  5. Não reivindicar ganho de GPU/FPS por atualizar 0.6.0.1→0.8.1. A única alavanca gráfica adicional de 0.8.x é o patch SDL 0003 (touch→janela) e `panel_follow`; nenhum é ganho de fill/fragmento.
  6. Validar o candidato Phase 3 no rootfs real 0.8.1 (ou stack equivalente) antes de promoção; o SDK local é apenas toolchain/ABI porque seu subset de rootfs é antigo/incompleto (ver `SDK_AND_ELF_VALIDATION.md`).
  7. Requisitos físicos (C6) só em campanha futura autorizada: abertura/foco/joystick, marcador de 2 linhas, zero-copy ativo, touch 0003, suspend/resume, cache, sincronia/timings de flip por CRTC e térmica.

## 5. O que mudou desde a Fase 2

- **Nada nos remotos/releases:** `git ls-remote` do BananaLinux (heads/tags) confere com `references/audit-phase2`/Fase 2; `gh release list` mantém `v0.8.1` como Latest; `main`/`fix/0.8.2-rc2`/tags com os mesmos SHAs; `oot-rgds` mesmas refs/releases (Latest `v1.0.0`, pre-releases rc.1–rc.3); doador HEAD `2e5f5864…`.
- **Nenhum commit novo** em `fix/0.8.2-rc2` (segue `df373a89`, 2026-12-22) nem em `v0.8.1`. O estado é o mesmo documentado em `BANANAOS_LATEST_RESEARCH.md`/`SOURCE_AND_VERSION_INVENTORY.md` da Fase 2.

## 6. Evidências e comandos

- `reports/evidence/bananaos_live_heads_tags.txt` — `git ls-remote https://github.com/Bananalinux/BananaLinux.git` (heads/tags; 119 linhas).
- `reports/evidence/bananaos_releases.txt` — `gh release list -R Bananalinux/BananaLinux --limit 10`.
- `reports/evidence/bananaos_live_checks.txt` — leitura do clone bare local (`/tmp/opencode/banana-live.git`, filtrado de `Bananalinux/BananaLinux`) com `git show`/`ls-tree`/`diff`/`rev-list`: SHAs, datas, `VERSION`, `stage`, contagem de patches, Mesa, pending VOP2, `main` vs `v0.8.1`, `run-port`, `systems.conf`, config de kernel.
- `reports/evidence/repos_live_checks.txt` — refs/releases de `oot-rgds` e HEAD do doador.
- Comandos-base: `git ls-remote <repo>`; `gh release list -R <repo>`; `git show <ref>:<path>`; `git ls-tree`; `git diff --stat`; `git rev-list --left-right --count`.

**Limitações:** tudo é C2/C4; nenhum teste físico, SSH ou benchmark foi executado. A ausência de mudança de comportamento no aparelho, sincronia VOP2 e ganhos de performance permanecem C6.


## 7. Estado do candidato Phase 3 final

O ELF final selado passa validação estrutural: AArch64 `ET_EXEC`, interpretador
`/lib/ld-linux-aarch64.so.1`, `e_flags=0`, GLIBC máximo 2.34 e `DT_NEEDED` limitado
a SDL2, libm, libc e loader. ZIP Phase 3 SHA-256
`d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`; auditoria
final sem erros. Isso não muda o limite central: o SDK rootfs é subset v0.5.0
incompleto, não rootfs 0.8.1; nenhum teste de execução/first boot no aparelho foi
feito. G0/G5 são apenas parcialmente sustentados por evidência estática/offline,
G6 está bloqueado e G7 não executado. Não afirmar compatibilidade runtime oficial
confirmada ao vivo nem 60 FPS.
