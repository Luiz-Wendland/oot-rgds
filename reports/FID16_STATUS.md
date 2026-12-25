# FID-16 — status da entrega offline (E + F)

Data: 2026-12-25. Worktree: `work/wt-donor`, branch local `p3/donor`, base `187bb92`.
Natureza: evidência offline C3/D1 (host), sem ROM, sem aparelho, sem Panfrost/Mali e sem
execução do jogo. O `donor/` é uma cópia descartável materializada; o contrato de donor
foi atualizado para reproduzir as mudanças numa build limpa.

Nota de contrato (revisão adversarial 2): **E** preserva D1 no contrato de saída (captura
5551 não altera `gZBuffer`). **F** é correção de segurança/bounds para coordenadas fora de
0..319/0..239; para coordenadas válidas a fórmula N64 é preservada, mas OOB no N64
original não era clamp à borda (era leitura/UB/aliasing, p.ex. `[y][400]` → `[y+1][80]`),
então F não é equivalência D1 ampla com o N64. Clamp é aprovado como correção defensiva
do port; o `gZBuffer` nativo continua sem depth real do renderer e C/C6 permanecem abertos.

## Concluído

### E — buffer de pausa/transição separado de `gZBuffer`

- Criado `gPauseBgFrameBuffer[SCREEN_HEIGHT][SCREEN_WIDTH]` (`u16`, 320×240 = **153.600 B**,
  alinhado a 64 B) em `donor/src/buffers/zbuffer.c`, com declaração em
  `donor/include/buffers.h` e no ABI nativo `port/abi/buffers.h`.
- `donor/src/code/z_play.c` passou a usar esse storage para:
  - `this->pauseBgPreRender.fbufSave` (captura de pausa);
  - `gTransitionTile.zBuffer` (fonte das tiles de transição).
- O ABI existente foi preservado: `PortRgds_RequestFrame5551(void*)`,
  `Port3ds_CaptureFrame5551(void*)`, `PreRender_RestoreFramebuffer` e o fluxo
  `R_PAUSE_BG_PRERENDER_*`/`TRANS_TILE_*` não mudaram de assinatura nem de ordem.
- `PreRender_SetValues(..., gZBuffer)` continua passando `gZBuffer` apenas no campo
  `zbuf` (semântica de profundidade, não de captura); não há mais alias de captura com
  `gZBuffer`.
- Efeito determinístico: uma captura RGBA5551 pós-pausa/transição não altera mais
  `gZBuffer`; os bits de cor não são lidos como profundidade. O `gZBuffer` nativo continua
  sem receber depth do renderer (limitação C6/C do jogo real, não resolvida por E).

### F — bounds antes de leitura nativa de `gZBuffer` e `gSunDL` 4-bit

- Novo helper compartilhado `donor/include/fid16_safety.h` com
  `rgds_fid16_clamp_x/y` (0..319 / 0..239) e `rgds_fid16_read_zbuf`.
- `Environment_GetPixelDepth` (`donor/src/code/z_kankyo.c`) e o caminho nativo de
  `Lights_GlowCheck` (`donor/src/code/z_lights.c`) leem `gZBuffer` através do helper.
  Para coordenadas válidas o índice e a fórmula N64 são idênticos aos originais; somente
  coordenadas fora da tela são clampadas para a borda. O ramo `__3DS__` continua usando
  `PortZBuf_Read` (que já retorna far para fora) e não foi alterado.
- Inicialização/validade explícita onde antes se dependia de BSS:
  - `gZBuffer` e `gPauseBgFrameBuffer` têm inicialização zero explícita (sem mudar o
    estado BSS de boot);
  - `sSunDepthTestX = 0` e `sSunDepthTestY = 0` (primeiro callback lê `(0,0)`, como antes);
  - `sSunScreenDepth` já era inicializado com o sentinela far.
  A semântica observável de boot/glows foi preservada: `gZBuffer` zero → depth 0 →
  glows falsos e sol offscreen; nenhuma fórmula de glow/lens flare foi alterada.
- `gSunDL`/4 bits verificado estaticamente:
  - `donor/assets/xml/objects/gameplay_keep.xml` e os headers `sun_textures.h`/
    `sun_evening_textures.h` declaram os seis strip textures como `i4` (64×31, 64×16,
    64×16);
  - no ramo `#ifdef __3DS__`, `sPortSunDL` usa `gsDPLoadTextureBlock_4b`/`Multi_4b`
    (4 bits);
  - o build nativo (`Makefile.native`) **não** define `__3DS__` para `z_kankyo.c` e usa o
    `gSunDL` extraído da ROM; o `gSunDL.inc.c` correspondente é gerado apenas no build
    privado e não existe neste checkout offline.
  Portanto o formato/comando efetivo do `gSunDL` nativo e a coerência dos quatro sóis em
  cena continuam **C6 / build privado + cena real**; nenhuma mudança foi feita nas
  commands/formulas do sol.

### C (consulta pontual de depth) — não implementada por padrão

- Nenhum readback full-frame, `ensure_canonical`, `capture_depth`, `Port3ds_GetDepth` ou
  replay canônico por frame foi adicionado ao caminho nativo/glows. O contador/ABI de depth
  do renderer e o lazy canonical não foram tocados.
- A opção C continua experimental/não implementada por padrão, condicionada a fixture
  GLES + campanha física (RT-C-17/25).

## Testes executados

Fixtures novos (falham na baseline sem o helper/buffer/atribuições e passam nesta correção):

```text
$ python3 tests/phase3_fid16_fixture.py
PASS: FID-16 host fixture: 153600-byte pause buffer separated from gZBuffer, 5551 capture leaves depth intact, bounds clamp without changing valid coordinates
PASS: FID-16 E+F offline checks (separate 153600-byte pause buffer, bounded gZBuffer reads, no full readback/replay)

$ python3 tools/native_workspace.py verify
PASS: editable baseline unchanged: d39a497172a977b08415267a320190f54729fa52
```

`make test` completo no worktree: **rc=0** (log bruto em
`/tmp/opencode/p3-donor-make-test.log`), incluindo as duas linhas novas
`phase3_fid16_fixture.py` e `phase3_fid05_fixture.py` e todos os fixtures antigos.
`git -C donor write-tree` = `d39a497172a977b08415267a320190f54729fa52`.
`native-base.diff` regenerado com `git -C donor diff HEAD`, SHA-256
`18a0fa95772f648ed31af9466539fc9641fed4b2b7bdf872beea7819ed359178`; receipt ignorado
`build/native-workspace.json` atualizado para o novo tree/hash. `REVIEWED_PATHS` em
`tools/native_workspace.py` foi ampliado com os caminhos revisados novos
(`include/fid16_safety.h`, `src/buffers/zbuffer.c`, `src/code/z_kankyo.c`,
`src/code/z_lights.c`) para manter o replay opcional `--compare-legacy` consistente.

## Commits locais

- `0901993` — `p3-donor: separate FID-16 pause capture and bound native z-buffer reads`
- `9aa1f39` — `p3-donor: add exhaustive FID-05 CI decode fixture and align collision oracle`
- commit de relatório desta branch (`reports/FID16_STATUS.md`, `reports/FIDELITY_REPORT.md`).

## O que permanece aberto / C6

- Glows de luz pontual e lens flare em cenas reais continuam sem depth real do renderer:
  E remove o envenenamento por cor 5551, mas não fornece o z da cena; C não foi adotada.
- `gSunDL` 4-bit no build privado (`gSunDL.inc.c`) e aparência dos quatro sóis em cena real.
- Custo/sync/readback Panfrost/Mali e campanha física (Kokiri com tochas/Navi, sol, Gerudo,
  pausa/transição, 320/480/640/1024, 0.8.1/0.6.0.1) não foram executados.
- Nenhuma declaração de equivalência física/Mali é feita por este relatório.

## Rollback

- Reverter o commit `0901993` (inclui `native-base.diff`, `BASE_TREE`, declaração ABI e
  fixtures FID-16) ou, no donor descartável, restaurar os arquivos para o tree anterior
  `97f23445d370e9279d7ff03d760adc7039143870` via `native-base.diff`/receipt antigos.
- Reverter `9aa1f39` desfaz o oracle de colisão e o fixture FID-05; a fórmula de decode
  experimental (`port/rgds_texture_key.h`) não foi alterada por este trabalho.
