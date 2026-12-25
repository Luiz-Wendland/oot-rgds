# GLES e Render Passes — Fase III (censo opt-in e higiene segura)

Data: 2026-12-25. Escopo: backend GLES/Panfrost do port nativo (`experimental/native-monolith-1024`,
base `91594e7`), sem ROM, sem donor, sem hardware físico, sem alterar ordem, clears,
comparadores DEC, targets, shaders, perfis, KMS ou o driver Mesa. Nenhum tempo de GPU/FPS
é inferido ou inventado. Classes de evidência: **C2** (código), **C3** (teste host/GLES
offline), **D3** (redução estática de chamadas de estado) e **D4** (bytes modelados);
**C6** continua sendo hipótese que exige aparelho. Rastreabilidade: R2-015..018,
R2-053..061, R2-066, RT-I-09, RT-C-05/16, OP-07/08/13/14, PASS-01..08.

## 1. Resultado curto

1. **Censo real de passes/tiles em GLES** implementado em novo módulo opt-in
   `port/p3_pass_census.c/.h`, com flag **`RGDS_P3_PASS_CENSUS=1`** (default OFF: um
   load/branch de um global fraco por hook; sem alocação, I/O, query GL, timer, fence,
   sync, readback ou chamada de driver quando desligado). Quando o módulo não está
   ligado (fixtures host antigos sem `p3_pass_census.c`), a declaração fraca e o fallback
   global 0 mantêm o link e o comportamento idênticos.
2. O censo registra **ordem de passes** em ring limitado (64 registros) e **contadores
  cumulativos** por contexto: alvos/FBOs (main/default, canônico, upper, preview, alias
   DEC, color-only DEC, scanout upper/lower, depth FBO), bindings reads/writes,
   transições e binds redundantes, clears vs invalidates (color/depth), DEC
   entradas/saídas, lazy canonical (deferred/materialized/unneeded), compose/scanout
   (passes, layers plain/effect, overlay), uploads do painel inferior, draws/batches/
   triângulos por alvo/classe, elisões e readbacks. Também exporta **bytes modelo D4**
   explicitamente marcados como **não medidos** (RGBA8/D24 não comprimidos, 4 B/texel,
   sem AFBC/CRC/compressão/`valid.data`).
3. Exportação: API `rgds_p3_pass_census_snapshot()`, escrita JSON/JSONL por API e
   `RGDS_P3_PASS_CENSUS_OUT=<arquivo>.json|.jsonl` no `rgds_gles_close()`. Com
   telemetria ligada (`RGDS_P3_TELEMETRY`), o resumo delta também sai em uma linha
   `[p3-pass-census]` no mesmo relógio de janelas de 100 updates já existente
   (`runtime_telemetry.c`); sem census a linha não existe.
4. **Higiene segura implementada (D3):** no compositor, `ActiveTexture(GL_TEXTURE0)` é
   instalado **uma vez por escopo de compose** (que é propriedade do renderer e não faz
   chamadas externas entre as camadas) em vez de uma vez por camada; camadas usam apenas
   `BindTexture`. Em compose empilhado de 2 camadas isso reduz 2 chamadas para 1; nos
   caminhos scanout de 1 camada a contagem permanece 1. Nenhum estado GL, pixel, ordem ou
   contador legado muda; fixtures mock e GLES reais passam.
5. **Clear vs invalidate, `preload.z`, FID-16, DEC e checks GL** foram analisados e
   **preservados/condicionados** (seção 4): não trocamos default de
   `RGDS_P2R_COMPOSE_CLEAR`, não removemos checks/`GetIntegerv` que são contrato de teste,
   não copiamos depth/DEC, não adicionamos sync e não aplicamos patch de driver.
6. Testes: novo `tests/phase3_pass_census_fixture.py` (mock determinístico + GLES real
   surfaceless + validação do tool) PASS; `bash tools/phase3/test_diag.sh` PASS;
   `python3 tests/phase3_pass_census_fixture.py` PASS; compilação cruzada AArch64 dos
   módulos alterados com `-Wall -Wextra -Werror` PASS. `make test` no worktree passou
   todos os fixtures até `phase3_fid16_fixture.py`, que para por ausência do checkout
   ignorado `donor/` nesse worktree novo (limitação de ambiente, não do patch).

## 2. Arquivos e API

Novos:
- `port/p3_pass_census.h`: schema 1, enums de alvo/pass/eventos, `struct RgdsP3PassCensus`,
  `struct RgdsP3PassRecord` (ring), `struct RgdsP3PoseCensus`, API e disclaimers D4.
- `port/p3_pass_census.c`: estado global único (contexto owner), hooks, reset/init/shutdown,
  exportação JSON/JSONL.
- `tests/p3_pass_census_fixture.c`: fixture host com mock GL (compositor real) cobrindo
  contagem exata, ordem, reset, off=noop, JSON/JSONL e higiene `ActiveTexture`.
- `tests/phase3_pass_census_fixture.py`: compila/roda o fixture mock (ASan+UBSan), compila
  um fixture GLES real temporário com `p3_pass_census.c` e valida JSON/JSONL e o tool;
  inclui controle negativo do tool (hardware_timers=1 rejeitado).
- `tools/phase3/pass_census_report.py`: valida schema/invariantes/disclaimers e produz
  resumo JSON ou Markdown; não mede GPU nem inventa FPS.
- `reports/GLES_AND_RENDER_PASSES.md`: este relatório.

Hooks mínimos (declarações fracas, sem novos includes em módulos extraídos):
- `port/gfx_rgds_gles.c`: `init` no open, `shutdown` no close; `note_pass_begin` para
  pose 1/2/3 (canônico, upper eager, upper lazy), hidden canonical, preview, lazy
  canonical materializado, immediate; `note_pose`; `note_pass_end`/`note_frame_finished`
  no `finish_top`; `note_clear`; `note_draw` (replay/imediato, alvo, classe, triângulos);
  `note_elide` (scissor vazio/alpha constante/KEEP sem efeito); `note_record_sealed`;
  `note_lazy` (deferred/unneeded em `forget_pending_canonical`, materialized em
  `ensure_canonical`).
- `port/rgds_render_targets.h/.c`: `note_bind` dentro de `rgds_target_bind` (todas as
  chamadas de FBO, incluindo restaurações/leituras), registro de canônico/depth/upper/
  preview/scanout, `note_decal_request/enter/exit`, `note_depth_discard`, `note_read`,
  `note_preview_capture`.
- `port/rgds_compositor.c`: hooks de compose empilhado/scanout (begin/clear/invalidate/
  layer/overlay/end), `note_bind` do FBO alvo, uploads bottom (full/partial/unchanged) e
  a redução de `ActiveTexture` do item 4.
- `port/runtime_telemetry.c`: linha delta `[p3-pass-census]` somente quando o censo está
  ligado e a telemetria legada está ativa; nenhuma linha/overhead quando desligado.

Nota de arquitetura: o gate `native_architecture_gate.py` já falha na base deste branch
em `port/platform_display.c -> p3_kms.h` (fora do nosso escopo); não adicionamos nenhum
`include` novo nos módulos extraídos por essa política (`render_targets`, `compositor`,
`replay_state`).

## 3. Censo: contadores e ordem

Flags e ambiente:
- `RGDS_P3_PASS_CENSUS=1`: ativa somente com valor exato `"1"`; default OFF.
- `RGDS_P3_PASS_CENSUS_OUT`: caminho de saída escrito no close. Sufixo `.jsonl` seleciona
  JSONL por passe; caso contrário escreve o resumo JSON. Sem essa variável nada é escrito
  em arquivo; a API de snapshot continua disponível.
- `rgds_p3_pass_census_reset()`: zera contadores/ring/alvos/bindings, mantém o módulo
  habilitado e o caminho configurado.

Contadores cumulativos (`struct RgdsP3PassCensus`):
- **Passes/targets:** `passes_total`, `completed_passes`, `top_frames_finished`,
  `pose_calls[3]`, `hidden_pose_calls`, `canonical_passes`, `upper_passes`,
  `upper_eager_passes`, `upper_lazy_passes`, `preview_passes`,
  `lazy_canonical_passes`, `hidden_canonical_passes`, `immediate_passes`,
  `compose_passes`, `compose_scanout_upper_passes`, `compose_scanout_lower_passes`;
  `pose[3]`/`hidden` com calls/passes/draws/batches/triangles/clears/depth_discards/
  decal_entries/decal_exits/lazy/fbo_transitions/fbo_redundant_binds.
- **FBO/alvos:** `fbo_binds`, `fbo_read_binds`, `fbo_redundant_binds`,
  `fbo_transitions`, `fbo_read_transitions`; `target_binds[11]`, `target_entries[11]`,
  `transition_matrix[11][11]` para DEFAULT_FBO/CANONICAL/UPPER/PREVIEW/DECAL_ALIAS/
  DECAL_COLOR_ONLY/SCANOUT_UPPER/SCANOUT_LOWER/DEPTH_FBO/OTHER.
- **Clears/invalidates:** `geometry_clears` (color+depth por passe geométrico),
  `canonical_clears`, `upper_clears`, `preview_clears`, `lazy_canonical_clears`,
  `immediate_clears`, `compose_clears`, `compose_full_overwrites`,
  `compose_stacked_invalidates`, `scanout_invalidates`, `invalidate_color_calls`,
  `invalidate_depth_calls`, `depth_discards`.
- **DEC:** `decal_requests`, `decal_entries`, `decal_exits`, `decal_alias_entries`,
  `decal_noalias_entries`. Entradas/saídas contam transições reais de FBO (não apenas
  chamadas de draw DEC).
- **Lazy canonical:** `lazy_deferred`, `lazy_materialized`, `lazy_unneeded`.
- **Draws/batches/elisões/record:** `draws`, `batches` (replay), `immediate_draws`,
  `triangles`; por alvo (canônico/upper/preview) e por classe material (OPAQUE/CUTOUT/
  BLEND/DECAL/KEEP); `elided_empty_scissor`, `elided_const_alpha`,
  `elided_no_effect` (com triângulos); `record_seals`, `record_batches`,
  `record_vertices`.
- **Compose:** `compose_layers`, `compose_plain_layers`, `compose_effect_layers`,
  `compose_overlay_draws`; passes/scanout e clears/invalidates acima.
- **Uploads/leitura:** `bottom_uploads`, `bottom_partial_uploads`, `bottom_unchanged`,
  `bottom_upload_bytes`; `upper_targets_prepared`, `canonical_targets_opened`,
  `preview_targets_opened`, `scanout_upper_targets_opened`,
  `scanout_lower_targets_opened`; `read_calls`, `read_bytes`, `preview_captures`.
  Não há upload CPU do upper no caminho SDL (o upper é renderizado em FBO e lido pelo
  compose); no caminho KMS scanout o upper/lower são FBOs sobre EGLImage e entram como
  passes scanout/layers, não como upload de textura.
- **Bytes modelo D4 (NÃO medidos):** `model_pass_color_attachment_bytes_d4`,
  `model_pass_depth_attachment_bytes_d4`, `model_geometry_clear_bytes_d4`,
  `model_depth_discard_avoided_bytes_d4`, `model_compose_layer_write_bytes_d4`,
  `model_compose_clear_bytes_d4`, `model_upper_target_prepare_bytes_d4`. Fórmulas:
  pass geométrico canônico/upper/preview = `w*h*4` cor + `w*h*4` depth; clear geométrico
  = `w*h*8`; discard depth = `w*h*4` evitados no modelo; layer de compose = `w*h*4` sobre
  o retângulo da layer; clear de compose = `w*h*4`; preparo de upper = `w*h*8`. Esses
  números **não** são tráfego de hardware: tripulação RGBA8/D24 não comprimida, 4 B/texel,
  sem AFBC/CRC/compressão, sem `valid.data`/reciclagem de tiles, sem custo de clear no
  tilebuffer. O JSON traz `evidence` com esse disclaimer.
- **Ordem:** `ring[64]` mantém os últimos 64 passes cronológicos com seq/kind/pose/hidden/
  role/lazy/width/height e contadores do passe (draws, batches, triangles, elisões,
  clears, depth_discards, decal, binds/transições/redundantes, layers, reads e bytes
  modelo). Contadores cumulativos não são limitados pelo ring. O ring é limitado para
  permanecer sem alocação no hot path; `last_passes` no JSON e o JSONL contêm esses 64
  últimos registros.

Eventos do mock determinístico (fixture C) verificam: 10 passes, ordem
`pose_1, pose_2, pose_3_upper_lazy, hidden_canonical, preview, lazy_canonical,
compose_stacked, compose_stacked, compose_scanout_upper, compose_scanout_lower`,
13 binds / 9 transições / 4 binds redundantes, 6 clears geométricos, 1 discard de depth,
1 entrada/1 saída DEC alias, lazy 1/1/1, compose 2 passes/6 layers (5 plain/1 effect) +
1 overlay, clears 1 / full_overwrites 3, bottom 2 uploads + 1 unchanged, draws 7 /
triangles 17, read 28672 B, e os 7 modelos D4 exatos (`10.358.784` cor, `10.358.784`
depth, `20.717.568` clear geométrico, `3.145.728` discard evitado, `15.040.512` write
de compose, `2.457.600` clear de compose, `6.291.456` preparo upper).

## 4. Higiene: implementado × preservado/condicionado

### 4.1 Implementado (reversível, testado)
- **`ActiveTexture` dedup no compositor (D3):** `rgds_compositor_draw`,
  `rgds_compositor_upper_to_fbo` e `rgds_compositor_lower_to_fbo` instalam
  `GL_TEXTURE0` uma vez no escopo; `compose_layer` usa `bind_active0` (apenas
  `BindTexture`). Não há chamada externa entre as camadas que mude unidade ativa; o
  overlay, se ativo, também fixa `GL_TEXTURE0`. O `bind()` antigo (ActiveTexture+Bind)
  permanece no upload do painel inferior, que pode ocorrer fora do escopo de compose.
  Testes: `compositor_fixture` e `p3_present_scanout_fixture` continuam iguais; o novo
  fixture mock conta exatamente 1 `ActiveTexture` por compose empilhado e por scanout.
  É redução estática de chamadas de estado; **não** é ganho de FPS/GPU medido.

### 4.2 Preservado ou condicionado (sem mudança de default)
- **`glGetError`/`check()` e `GetIntegerv(GL_COLOR_WRITEMASK)` por compose (OP-13/R2-066):**
  preservados como default porque fazem parte do contrato de teste/robustez: o
  `gles_fixture` injeta erros GL e falha se `check()` não os observar; o
  `compositor_fixture`/`gles_fixture` testam máscara de cor parcial exigindo clear em vez
  de invalidate. Remover/condicionar atrás de flag exigiria coordenar o contrato de
  testes (ex.: `RGDS_GL_ERROR_CHECKS=1` em debug) e A/B no aparelho; `GetError` é
  chamada de API, não ALU/tempo de GPU. `PixelStorei` por upload também é afirmado por
  `texture_resources_fixture`; fica fora deste ownership e inalterado.
- **Binds duplicados:** o censo os observa (`fbo_redundant_binds`) para medir prevalência
  real; não introduzimos cache global de FBO porque o contrato atual proíbe assumir
  bindings GL entre escopos externos (compose/readback/verify/immediate). Em operação
  normal o fixture GLES real mostrou 0 binds redundantes; o mock mostrou 4 apenas porque
  exercita binds repetidos deliberadamente. Qualquer supressão futura exige prova de
  contrato + fixture imediato/pixels (OP-14).
- **Clear vs invalidate / `RGDS_P2R_COMPOSE_CLEAR`:** default inalterado (invalidate em
  cobertura total; clear em layout parcial). Evidência existente (C2/C3):
  `compose_full_overwrite` só aceita cobertura total sem barras/máscara parcial; no
  Mesa/Panfrost 25.0.7 `InvalidateFramebuffer(GL_COLOR)` antes do draw é limpo de
  `resolve` e o draw re-adiciona `resolve`/`preload` dependendo de `valid.data`; `glClear`
  antes de qualquer draw do batch (`draw_count==0`) marca `clear` e evita preload de cor
  no modelo; depois de draw vira quad do blitter. **A/B futuro (não executado aqui):**
  no aparelho, cobertura total 1024×1536/640×960 e parciais, rodar
  `RGDS_P2R_COMPOSE_CLEAR=0/1` com `PAN_MESA_DEBUG=perf`, contadores de pixels/engine e
  verificação visual de pixels/FBO default; só promover clear se não piorar. O ganho é
  hipótese C6; o census fornece `compose_full_overwrites`/`compose_clears` por janela
  para parear com os logs, sem declarar que invalidate "mede" load.
- **Depth discard do upper / `preload.z`:** `InvalidateFramebuffer(GL_DEPTH_ATTACHMENT)`
  continua no fim do passe upper (economiza writeback no Mesa); segundo a auditoria
  Mesa 25.0.7, `preload.z` **não** é desligado por esse invalidate após draws e só um
  patch de driver (`batch->invalidated`, laboratório) resolveria. Não aplicamos patch de
  driver nem alteramos o discard/`RGDS_P2R_KEEP_UPPER_DEPTH`; A/B físico
  `keep_upper_depth=0/1` com `PAN_MESA_DEBUG=perf`/pixels continua pendente (C6). O censo
  registra `depth_discards`/`invalidate_depth_calls` e o modelo D4 de bytes evitados
  apenas como envelope.
- **FID-16:** é `gZBuffer` CPU (buffer de pausa E + bounds F já determinísticos no
  donor; consulta GPU C experimental), **não** o anexo de depth do compose. Não foi
  tocado; nenhum readback full-frame/canonical por frame foi adicionado. O censo mantém
  `lazy_deferred/materialized/unneeded` e `read_calls/read_bytes` para verificar que
  gameplay não materializa canônico nem lê full-frame.
- **DEC alias:** preservado (alias color-only, alternância de FBO, comparador/decal slope,
  ordem) sem cópia de depth nem reordenação (PASS-02/06, RT-C-15). O censo mede entradas/
  saídas/transições e `depth_discards` para dimensionar o custo; nenhum PASS-06 foi
  implementado.
- **Outros:** sem MSAA/PLS/framebuffer fetch/MRT/change de resolução; sem remoção de
  clears dos alvos de jogo (PASS-05 NO-GO); sem `glFinish`/fence/`GLsync`; sem timer query
  por passe; `RGDS_P2_REPLAY_FBO`, `RGDS_P2_COMPOSE_PLAIN`, `RGDS_P2_PANEL_DIRTY` e
  demais flags P2 mantidas.

## 5. Testes e resultados

1. `python3 tests/phase3_pass_census_fixture.py` — **PASS**:
   - fixture C mock com ASan+UBSan (`port/p3_pass_census.c`, `rgds_compositor.c`,
     `dobra_frame.c`): off=no-op com todos os hooks chamados e snapshot=0; contadores/
     ordem/reset exatos; bytes D4 exatos; JSON, JSONL e `shutdown` via
     `RGDS_P3_PASS_CENSUS_OUT`; compositor mock confirma 1 `ActiveTexture` por escopo.
   - fixture GLES real (Mesa surfaceless, contexto pbuffer 320×480): grava 1 triângulo,
     faz poses 1/2/3 com preset 1024×768 (pose 3 lazy upper), materializa canônico uma
     vez por captura explícita, compõe 3 vezes em 1024×1536 e faz hidden canonical;
     confere JSON final: 8 passes, `upper=3`/`upper_lazy=1`, `canonical=2`,
     `lazy_canonical=1`, `hidden_canonical=1`, `compose=3`, `depth_discards=3`,
     `geometry_clears=5`, `draws=5`, `compose_layers=6`, `reads=307200 B`,
     `hardware_timers=0`, `added_sync_queries_readbacks=0`, disclaimer D4 presente.
   - `tools/phase3/pass_census_report.py` valida summary/JSONL/GL, gera Markdown e
     rejeita controle negativo com `hardware_timers=1` (rc=2).
2. `bash tools/phase3/test_diag.sh` — **PASS** (p3_diag, telemetria legada, gate
   `RGDS_P3_TELEMETRY=0`, áudio, tools offline; `runtime_telemetry.c` compila/linka sem
   `p3_pass_census.c` via fallback fraco).
3. `make test` no worktree — todos os fixtures baseline/host/GLES até `phase5_saves`,
   `logic_trace_timing`, `phase3_fid16_fixture.py` passaram (148 linhas `PASS:` no log),
   incluindo `run_gles.py` com `build/gles_fixture.so` (caminho sem o módulo do censo) e
   `compositor_fixture`/`render_targets_fixture`/`replay_state_fixture`. O alvo para em
   `tests/phase3_fid16_fixture.py` porque o worktree novo não possui o checkout ignorado
   `donor/` (`donor/src/code/z_play.c` ausente); é uma dependência de ambiente da base,
   não uma regressão deste patch. Não foi feito workaround nem tocado o donor.
4. Compilação cruzada AArch64 com
   `/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin/aarch64-buildroot-linux-gnu-gcc`
   (GCC 14.3.0), `-std=c11 -O2 -Wall -Wextra -Werror`, para `p3_pass_census.c`,
   `gfx_rgds_gles.c`, `rgds_render_targets.c`, `rgds_compositor.c`,
   `rgds_replay_state.c` e `runtime_telemetry.c`: **PASS** (objetos AArch64 ELF64
   relocatable gerados; sem link final do jogo por não haver donor/headers completos).

Comandos de reprodução:
```bash
cd /home/luiz/dev/oot-rgds-phase3/work/wt-passes
python3 tests/phase3_pass_census_fixture.py
bash tools/phase3/test_diag.sh
make test   # para em phase3_fid16_fixture.py se donor/ não existir neste worktree
```

## 6. Integração necessária pelo lead (`Makefile.native` e afins)

- Adicionar `p3_pass_census` em `NATIVE_MODULES` no `Makefile.native` (a lista já
  tem `p3_profile p3_diag p3_present p3_kms`; inserir `p3_pass_census` junto). Sem
  `p3_pass_census.c` no link final, os hooks usam o fallback fraco 0 e o censo fica
  inerte mesmo com a env ligada (o fixture GLES real do teste compila o módulo
  explicitamente).
- Opcionalmente adicionar `p3_pass_census` ao archive host `MODULES` do `Makefile`
  raiz se o census for desejado em `phase3_fixture`/`sdl_fixture`/`gles_fixture.so`;
  nesse caso incluir `port/p3_pass_census.c` também nas linhas de link de
  `build/gles_fixture.so` (e variantes reference/vertex-pack, se mantiver paridade).
  Os testes `render_targets_fixture`, `compositor_fixture`, `replay_state_fixture` não
  precisam do módulo (passam por fallback fraco).
- `tests/phase3_pass_census_fixture.py` é autocontido (compila em diretório temporário,
  não depende de alvo Makefile); pode ser chamado em `test-renderer`/`test-all` ou em um
  alvo `test-passes` dedicado, sem editar `make test` original se o lead preferir.
- `runtime_telemetry.c` já contém o hook de janela `[p3-pass-census]`; não requer flag
  extra no `HOST_FLAGS`. Se o lead usar o build contract que enumera módulos
  `NATIVE_ONLY`, verifique se `p3_pass_census` deve entrar na lista esperada (é um
  módulo port/host-capable, não donor).
- Flags de runtime: `RGDS_P3_PASS_CENSUS=1` (opt-in) e opcionalmente
  `RGDS_P3_PASS_CENSUS_OUT=<path .json|.jsonl>`. Nenhuma flag existente muda de default.

## 7. Limitações

- **Sem hardware físico:** nenhum tempo de GPU, FPS, contador de fragmentos/overdraw,
  preload/preload.z, AFBC/CRC ou custo de clear foi medido. `drm-engine-fragment` não é
  ALU; este censo não cria timer query por passe nem atribuição de tempo.
- **Bytes D4 são modelo:** todos os `*_model_bytes_d4` usam 4 B/texel não comprimidos e
  `valid.data=true` implícito não modelado; não incluem AFBC/CRC/compressão, banda de
  barramento, contenção, cache, clear de tile, blit de clear ou reciclagem de BO. Não
  devem ser citados como tráfego observado nem multiplicados para alegar FPS.
- **Ring de 64 passes:** o JSONL/`last_passes` cobre os últimos 64 passes; contadores
  cumulativos cobrem todo o contexto. O snapshot é por contexto GLES (um `rgds_gles_open`
  até `close`); um fixture que abre/fecha vários contextos sobrescreve o arquivo de saída
  no close de cada um (no runtime há um contexto owner).
- **Binds de setup:** `fbo_binds`/`fbo_transitions` do snapshot acumulado incluem binds
  de criação/preparo de alvos feitos no open/prepare (uma vez por contexto); para janelas
  de gameplay use deltas de telemetria ou reset após setup. O `fbo_binds` continua sendo
  contagem de chamadas GL, não submits/jobs Mesa.
- **Modelo de passos raros:** em previews intercaladas no mesmo record, o retorno ao
  FBO principal após preview pode não abrir um novo registro de passe; contadores
  globais de binds/draws continuam corretos, e o cenário fica documentado para futura
  revisão se preview deixar de ser raro.
- **`make test` completo** depende do checkout ignorado `donor/` para
  `phase3_fid16_fixture.py`/`phase3_fid05_fixture.py` e não foi possível concluir esses
  dois nesse worktree novo sem tocar no donor; os fixtures de renderer/compositor/GLES e
  o restante até `logic_trace_timing` passaram.
- **A/B de clear/invalidate e `preload.z`** continuam condicionados a execução física
  autorizada; nada neste trabalho promove ganho de desempenho.
