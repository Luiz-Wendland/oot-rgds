# Relatório de fidelidade — Fase III / time Fidelidade-Donor

Data: 2026-12-25. Escopo restrito ao worktree `work/wt-donor` (branch `p3/donor`,
base `187bb92`). Nenhuma alteração no repo principal, noutros worktrees, audits originais
ou sistema. Evidência offline C3/D1 de host; sem ROM, sem aparelho, sem GPU Panfrost/Mali.

Classificação de equivalência: **E** (separação do buffer de pausa) é determinístico e
preserva o contrato de saída; **F** (bounds de `gZBuffer`) é uma **correção de segurança**
para coordenadas fora de 0..319/0..239 — para coordenadas válidas a fórmula N64 é exata,
mas OOB no N64 original era leitura/UB/aliasing (p.ex. `gZBuffer[y][400]`), não o clamp à
borda; portanto F não é rotulado como equivalência D1 ampla. **FID-05** permanece decisão
condicionada a oráculo externo pinado (LIC/proveniência), mesmo com a fixture exaustiva
interna: o renderer ainda usa replicação no CI e `SCALE_5_8` floor em RGBA16/fill; essa
divergência de 1 LSB em 15/32 níveis fica explicitamente aberta até o pin externo.

## 1. FID-16 — E + F (concluído offline; C não implementada)

### Corrigido

| Item | Arquivos | Resultado |
|---|---|---|
| **E**: separar captura 5551 de `gZBuffer` | `donor/src/buffers/zbuffer.c`, `donor/include/buffers.h`, `port/abi/buffers.h`, `donor/src/code/z_play.c` | `gPauseBgFrameBuffer[240][320]` (`u16`, 153.600 B, 64 B-aligned) é o único destino de `pauseBgPreRender.fbufSave` e `gTransitionTile.zBuffer`; `gZBuffer` não recebe mais cor RGBA5551 em pausa/transição. ABI e restauração preservados. |
| **F**: bounds de `gZBuffer` | `donor/include/fid16_safety.h`, `donor/src/code/z_kankyo.c`, `donor/src/code/z_lights.c` | Clamp 0..319/0..239 antes da leitura nativa (sol e glows); coordenadas válidas mantêm a fórmula N64 exata. Ramo `__3DS__` continua `PortZBuf_Read`. |
| Inicialização explícita | `donor/src/buffers/zbuffer.c`, `donor/src/code/z_kankyo.c` | `gZBuffer`/`gPauseBgFrameBuffer` zero explícito; `sSunDepthTestX/Y = 0`; semântica de boot preservada (depth 0, glows falsos, sol offscreen). |
| `gSunDL` 4 bits | verificação estática | XML/headers: seis strips `i4` 64×31/16/16; 3DS usa `gsDPLoadTextureBlock_4b`; nativo usa `gSunDL` extraído de ROM (`.inc.c` não existe offline). **Permanece C6/privado + cena real.** |

### Não alterado / limites

- Nenhum readback full-frame, replay canônico forçado, mutação de `Port3ds_GetDepth` ou
  alteração de fórmula de glow/lens flare. Opção **C** (consulta pontual depth-only) segue
  experimental/não implementada por padrão (RT-C-17/25).
- E corrige o poison por 5551, mas o `gZBuffer` nativo continua zero/estanque porque o
  renderer não escreve depth nele; glows/lens flare reais continuam dependentes de C/cena
  física. O lens flare não muda com a cor capturada (sentinela `0xFFFC` não é produzido
  pela captura, que faz OR com alpha=1); a variação documentada era dos glows.
- Custo/sync/readback Panfrost/Mali e campanha física permanecem C6/D6/D7 não medidos.

### Testes FID-16

```text
$ python3 tests/phase3_fid16_fixture.py
PASS: FID-16 host fixture: 153600-byte pause buffer separated from gZBuffer, 5551 capture leaves depth intact, bounds clamp without changing valid coordinates
PASS: FID-16 E+F offline checks (separate 153600-byte pause buffer, bounded gZBuffer reads, no full readback/replay)
```

O fixture compila o real `donor/src/buffers/zbuffer.c` e o real
`donor/include/fid16_safety.h` (com ASan/UBSan) e verifica: tamanhos de 153.600 B,
endereços disjuntos, escrita 5551 no buffer de pausa sem mudar `gZBuffer`, escrita de
depth em `gZBuffer` sem mudar a captura, leitura exata em todos os 320×240 pixels válidos
e clamp de OOB extremo (`INT_MIN`/`INT_MAX`, bordas e vizinhanças), além de checagens
estáticas das atribuições e do caminho sem readback/replay.

## 2. FID-05 — decode CI 5→8

- Fórmula experimental atual confirmada em `port/rgds_texture_key.h:72-83`:
  **bit replication** `(r<<3)|(r>>2)`, `(g<<3)|(g>>2)`, `(b<<3)|(b>>2)`, alpha
  `(value & 1) ? 255 : 0`; IA16 high byte/alpha low byte.
- `main` usava `(v*255)/31` (floor) em `decode_ci_color`; há divergência de 1 LSB em
  **15 dos 32 níveis** (`0..31`), enquanto a replicação mapeia 0→0, 31→255, é monotônica
  e é a expansão padrão de 5 bits do N64/RDP (mesma convenção de `(q<<3)|(q>>2)` já usada
  no contrato para quantização/dither 5-bit).
- Decisão interna (não fecha FID-05): **manter a fórmula experimental de replicação** no
  CI (nenhuma mudança no decode de runtime), mas **não** declarar o oráculo decidido; a
  reivindicação de “expansão padrão N64/RDP” exige pin externo independente
  (Miyoo/ParaLLEl/RDP) com licença/proveniência registrada. O mesmo renderer ainda usa
  `SCALE_5_8` floor para RGBA16 e `rdp.fill_color`; unificar ou justificar essa diferença
  de 1 LSB em 15/32 níveis é condição aberta antes de qualquer promoção.
- `expand_collision5` no fixture de renderer foi alinhado ao mesmo oracle de replicação
  (antes usava `(v*255+15)/31`). A checagem de pixels do fixture GL continua com sua
  tolerância histórica de ±3 para outros efeitos; o novo teste exaustivo é exato no
  decoder.
- Novo teste exaustivo (0..31 por componente RGB e ambos alpha; todos os 65.536 códigos
  RGBA5551 e 65.536 IA16):

```text
$ python3 tests/phase3_fid05_fixture.py
PASS: FID-05 exhaustive CI decode 0..31/component + alpha and 65536 RGBA16/IA16 codes (floor-divergent levels=15/32)
PASS: FID-05 offline exhaustive CI decode and collision oracle parity
```

`tests/native-texture-key.c` também recebeu o loop exaustivo (usado pelo teste ABI
AArch64, não alterado de infraestrutura).

## 3. Contrato de donor (reprodutibilidade)

- `native-base.diff` regenerado com `git -C donor diff HEAD` (22 arquivos: os 17 do
  baseline + `include/fid16_safety.h`, `include/buffers.h`, `src/buffers/zbuffer.c`,
  `src/code/z_kankyo.c`, `src/code/z_lights.c`; `z_play.c` já pertencia ao baseline).
  SHA-256: `18a0fa95772f648ed31af9466539fc9641fed4b2b7bdf872beea7819ed359178`.
- `tools/native_workspace.py`: `BASE_TREE` atualizado de
  `97f23445d370e9279d7ff03d760adc7039143870` para
  `d39a497172a977b08415267a320190f54729fa52` (bate com `git -C donor write-tree`);
  `REVIEWED_PATHS` recebeu os novos caminhos revisados (`include/fid16_safety.h`,
  `src/buffers/zbuffer.c`, `src/code/z_kankyo.c`, `src/code/z_lights.c`) para manter
  `--compare-legacy` coerente.
- Receipt ignorado `build/native-workspace.json` atualizado (`baseline_tree`/`base_sha256`).
  `python3 tools/native_workspace.py verify` → PASS. Uma build limpa que materialize
  `native-base.diff` reproduz o tree novo.

## 4. `make test` e regressões

`make test` no worktree terminou com **rc=0** (log bruto
`/tmp/opencode/p3-donor-make-test.log`). Os fixtures novos rodaram dentro do `make test`
(`phase3_fid16_fixture.py` e `phase3_fid05_fixture.py`); `tests/tool_fixtures.py`
continuou PASS com o novo `BASE_TREE`/`native-base.diff`. Nenhum teste antigo foi
afrouxado ou ajustado para mascarar regressão.

## 5. Áudio — investigação secundária (sem mudança)

- `refresh_ranges` não está em `donor/port/src/audio_microcode.c`: o código real está em
  `port/banana_game_loop.c` (`refresh_ranges` + `PortRgds_AudioRangeOk`), enquanto o
  microcódigo chama `PortRgds_AudioRangeOk` sob `PORT_RGDS_NATIVE`. O protótipo
  `P2/experiments/audio2/ranges_cache.c` faz cache ordenado + busca binária + fast-path de
  heap, com teste de paridade de 200k entradas.
- **Recomendação:** não integrar o cache nesta fase. `refresh_ranges` é chamado por tarefa
  de áudio síncrona e precisa refletir mudanças dinâmicas de `/proc/self/maps`
  (`mmap`/`mprotect`/realocação/baixa de heap); o protótipo não define invalidação nem
  fallback equivalentes ao parse completo, e o fallback atual (falha fechada ao não
  conseguir parsear) deve ser preservado. Antes de qualquer adoção: extrair o mecanismo
  para helper testável, exigir invalidação em cada mudança de mapa/heap e manter o teste
  host exaustivo/200k + fallback comprovado; depois medir custo em A55. Nenhuma mudança de
  áudio foi feita.

## 6. Riscos, limitações e rollback

- Limitações: sem ROM/cenas retais; `gSunDL.inc.c` privado ausente; sem validação física
  de glows/lens flare/sol/pausa; sem Panfrost/Mali; FID-05 sem pin externo de licença
  registrado localmente (decisão de replicação permanece condicionada a validação visual).
- Riscos: `gPauseBgFrameBuffer` adiciona 153.600 B de BSS (esperado e orçado por E);
  `gZBuffer` não recebe depth real, portanto a fidelidade de glows só será completa com C
  ou outra fonte de depth (não adotada aqui).
- Rollback: commits `0901993` (FID-16/contrato) e `9aa1f39` (FID-05/fixtures) são
  reversíveis com `git revert`; o donor descartável pode voltar ao tree
  `97f23445d370e9279d7ff03d760adc7039143870` com o `native-base.diff`/receipt anteriores.
  Nada foi instalado ou alterado fora do worktree.
