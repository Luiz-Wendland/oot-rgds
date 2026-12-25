# Relatório de infraestrutura de testes — Fase III / equipe Testes/Fuzz/Golden/Mutação

Data: 2026-12-25. Branch `p3/tests`, worktree `/home/luiz/dev/oot-rgds-phase3/work/wt-tests`,
base `9966dee` (`experimental/native-monolith-1024`). Escopo: apenas infraestrutura de testes
offline; nenhum código de produção (`port/`, `donor/`, `Makefile`, `Makefile.native`,
`tools/phase3/run_fidelity_gate.sh`) foi editado. O donor foi lido em modo read-only para
os fixtures existentes e para o header `PR/gbi.h`; os testes de mutação rodaram em cópia
hardlink temporária sob `build/`, com verificação de hash dos originais antes/depois.

## 1. Entregas

| Arquivo | Função |
|---|---|
| `tools/phase3/fuzz_gbi.py` | Gerador dirigido determinístico (4 seeds fixas, 1.193 linhas de corpus), compila `tests/phase3_fuzz_fixture.c` com `-Wall -Wextra -Werror` + ASan/UBSan e valida invariantes C + oráculo escalar Python independente. |
| `tests/phase3_fuzz_fixture.c` | Harness host real: material plan/key/shader source, alpha proof/lab flags, decode CI/TEX, clip/fog/pose/outcode, replay record (mock GL, seal, ordem, merge, skip, upload). |
| `tests/phase3_fuzz_corpus.txt` | Corpus regressivo fixo (sha256 `014fab13041dafd2845f65e96517ab2bec13fd2603f19cbd2756b4b21e109ddb`). |
| `tests/phase3_fuzz_gbi_fixture.py` | Regressão do corpus/seeds; executa o harness ASan/UBSan duas vezes e exige digest idêntico. |
| `tools/phase3/golden_hashes.py` | Compila/executa `tests/phase3_golden_fixture.c` (12 vetores binários) + probe GLES/llvmpipe (5 vetores de pixels) e compara SHA-256 com `golden_expected.json`; nunca reescreve o expected; `--print` apenas imprime. |
| `tools/phase3/golden_expected.json` | Hashes de referência (12 core + 5 GL), metadados do renderer llvmpipe e `expected_gaps` em seção separada. |
| `tests/phase3_golden_fixture.c` | Vetores de estado/pixels: shaders, material plan/key, alpha proof (matriz 65.536×4 + fontes), decode CI (0..65535×2), clip/pose extremos, replay record, replay state (log GL), compositor, render targets, texturas/constante, settings/perfis/clock. |
| `tools/phase3/golden_gl_probe.py` | Probe EGL surfaceless forçado em Mesa llvmpipe (`__EGL_VENDOR_LIBRARY_FILENAMES=.../50_mesa.json`, `GALLIUM_DRIVER=llvmpipe`): renderiza casos sintéticos e grava RGBA8 cru. |
| `tests/phase3_golden_fixture.py` | Verifica expected, repetição determinística (`--print` 2×), igualdade byte-a-byte de todos os buffers core/GL em execuções novas, separação `expected_gaps` e testes negativos (hash errado estrito e hash errado de gap devem falhar). |
| `tools/phase3/mutation_check.py` | 13 mutantes representativos em cópias temporárias; baseline verde + mutante deve falhar; registra mortos/sobreviventes e justificativa; nunca altera os originais. |
| `tests/phase3_lifecycle_fixture.c` / `tests/phase3_lifecycle_fixture.py` | Reinit/discard/close/resume/teardown/context-loss simulado para `platform_identity`, `platform_lifecycle`, `frame_clock`, `p3_profile`, `rgds_settings`, `p3_diag`, `rgds_render_targets`, `rgds_compositor`, `rgds_texture_resources`, `rgds_replay_record`, com rastreamento de objetos GL vivos via mock; roda também fixtures host existentes (`platform_identity_fixture`, `clock_fixture`, `render_targets_fixture`, `compositor_fixture`, `phase3_fixture`, `p3_profiles_module_fixture.py`). |
| `tests/phase3_tests_fixture.py` | Meta-fixture de integração: sintaxe/shebang, corpus reproduzível, schema/separção de goldens, padrões de mutação válidos (ocorrência única), descoberta do gate. |

## 2. Comandos executados e resultados brutos

Todos offline, sem ROM, sem rede, sem SSH, sem hardware. Logs brutos em `/tmp/opencode/`.

```bash
cd /home/luiz/dev/oot-rgds-phase3/work/wt-tests
make test                                      # baseline e pós-mudança
python3 tests/phase3_fuzz_gbi_fixture.py
python3 tests/phase3_golden_fixture.py
python3 tests/phase3_lifecycle_fixture.py
python3 tests/phase3_tests_fixture.py
python3 tools/phase3/golden_hashes.py --check
python3 tools/phase3/mutation_check.py --json-out /tmp/opencode/mutation-results.json
bash tools/phase3/run_fidelity_gate.sh --worktree "$PWD" --skip-make-test \
  --no-coverage --skip-donor-tests --log /tmp/opencode/fidelity-gate-p3tests.log
```

### Contagem antes/depois

| Execução | Antes (base `9966dee`) | Depois |
|---|---|---|
| `make test` | rc=0; **174** linhas `^PASS` | rc=0; **174** linhas `^PASS` (inalterado; novos testes não são auto-descobertos pelo `make test`) |
| `tools/phase3/golden_hashes.py --check` | não existia | rc=0; `SUMMARY golden_hashes: PASS=18 FAIL=0 SKIP=0` (12 core + 5 GL + 1 gap com hash; 3 gaps documentais) |
| `tests/phase3_golden_fixture.py` | não existia | rc=0; `core_vectors=12 gl_vectors=5 expected_gaps=4`, byte-a-byte core/GL |
| `tests/phase3_fuzz_gbi_fixture.py` | não existia | rc=0; 1.193 linhas, 6 registros de replay (93 batches), ASan/UBSan 2 execuções idênticas |
| `tests/phase3_lifecycle_fixture.py` | não existia | rc=0; ASan/UBSan sem diagnóstico; 7 módulos + context loss simulado |
| `tests/phase3_tests_fixture.py` | não existia | rc=0; 12 arquivos, 13 mutantes, corpus reproduzível |
| `tools/phase3/mutation_check.py` | não existia | rc=0; `total=13 killed=13 survived=0` |
| `run_fidelity_gate.sh` (sem make/coverage/donor) | 21 PASS/0 FAIL/4 SKIP (log da tooling em `logs/`) | rc=0; **25 PASS / 0 FAIL / 6 SKIP**; novos `phase3_*` descobertos e PASS; skips explícitos: make-test/coverage desligados + 4 donor-dependentes |

Logs: `/tmp/opencode/p3-tests-make-test-before.log`,
`/tmp/opencode/p3-tests-make-test-after.log`, `p3-tests-fuzz.log`,
`p3-tests-golden-check.log`, `p3-tests-golden-fixture.log`, `p3-tests-lifecycle.log`,
`p3-tests-meta.log`, `mutation-results.log`/`.json`,
`fidelity-gate-p3tests.log` (resumo em
`/home/luiz/dev/oot-rgds-phase3/logs/fidelity-gate-20261225-140105.json`).

### 2.1 Fuzzing/property-based

- Seeds fixas: `0x5EED0123, 0xC0FFEE42, 0x0BADC0DE, 0x91DD24FA`; PRNG `random.Random` determinístico.
- Corpus: `SH=132`, `PLAN=160`, `ALPHA=420`, `TEX=148`, `CLIP=220`, `PROG=8`,
  `RBEGIN=6`, `RB=93` (batches por registro `[12,15,18,21,12,15]`), `REND=6`.
- Digest da saída do harness (duas execuções idênticas, ASan/UBSan):
  `e7b66d9999d4772978ab828e91fedadb9272965cfaf32cbefef38ba3a2a45fdc`.
- Propriedades independentes verificadas em Python + asserções C:
  - normalização/idempotência de chave de material e `late_tex_mask` exatos (oráculo Python
    reimplementa intervalos CC9 9-bit, elisão de produto, fontes de textura e máscara tardia);
  - fonte de shader determinística chave×normalizada×repetição, buffer pequeno falha fechado
    sem sobrescrever sentinela;
  - alpha proof conservadora: `reject`/`proven`/`lab_flags` comparados com oráculo escalar
    independente (domínio `direct D`, cycle0, coverage32, flags excluídas, depthtest/preview);
  - decode CI4/CI8 e IA16 5→8 exaustivo no oráculo Python vs C para valores de fronteira/aleatórios;
  - clip/outcode (sem near F3DZEX2), fog saturado 0..255, `w<=1e-6→255`, `depth_ok` com w<=1e-3/NaN/Inf;
  - replay record: `nv==soma counts`, `first` contíguo, `nb+merged==linhas`, skip reasons
    válidos, censo/bytes de descritor e upload consistentes, GL log/bytes determinísticos;
    ASan/UBSan detecta OOB/UB.

### 2.2 Golden hashes (core, sem GL)

Cor (todos `PASS` em `--check` e repetição byte-a-byte):

| Vetor | Conteúdo principal | SHA-256 |
|---|---|---|
| `shader_sources` | geração GLSL (default/exact), 12 perfis, 48 chaves seed | `04ed58237d4f4b20c654782d9738c66d40db23751ca24723a83eb2fa9dc18731` |
| `material_plan` | 640 estados GBI high/low → flags/blend/fog/alpha/test_first/usage | `f85d42cc9342aca427a8ca93e864482fd22f3405b254775b34a615585fe4ed76` |
| `material_key` | 256 chaves × 12 perfis: normalização/idempotência/late mask | `aab391bc845b30586c56c7bb1bcc185dbb84540f37ac833451220d2b810e8d90` |
| `alpha_proof` | matriz alpha 0..255 × ref 0..255 × 4 modos + 13 fontes × 256 refs + excluídos | `c0fe62bfe4cbf4cf9fbc35ea96fc061751c14b71fd1695157f4a8a49f316ec19` |
| `texture_key` | decode CI/IA16 0..65535×2 + extent/range/wrap/mirror/mask/compact | `d60b8b8eebeaed279eb559f8c580be8ffebd69d2d8239afe9b081d695e12d568` |
| `clip_pose` | negativos, w=0/NaN/Inf, limites de clip/fog/depth, pose emit/project/intersect, scaled_edge, cloud | `d50fd1868d50736e4c336acf6c783c5098b8b6f68c834e11ffbd4da4c24f5517` |
| `replay_record` | ordem/merge/logo/preview/scissor negativo/limites/const-alpha/upload/seal/abort | `f2cbb44ba934861d57d54d504e6daf4ef005676d692c9f928a7f2572db76d846` |
| `replay_state` | log GL de uniforms/estado/decals/DEC/poses/targets/wrap | `fafde031a927d6b77321a3980b846b01e3d4fe173c85be920087dac624652e5c` |
| `compositor` | uploads parciais/dirty rows, falha de publicação, filtros, overlay, 640×960/1024×1536/1000×960 | `b5d779e9e9b4f0e4f07e18abda72935df624589324b81fd82795f9b6def47a2d` |
| `render_targets` | preparação transacional de upper, decals/aliases, discard depth keep, read/restore, close | `53d3a27d6d75560a082a32db59fb4c685a89c560ec271b77ce536efa68d9c324` |
| `texture_resources` | constância pós-decode/mutação/subimage/rename/pin/filtro bypass + ids/wrap | `c50ea0cfd2d7540678bc3690e29b3a9d758353b485e67ebd570738695d8511e9` |
| `settings_profiles_clock` | defaults legacy/P3 native, effective, tabela perfis, resolve/fallback, clock 20/30/60 + resume | `fc78b2502e37495d94af85d1af785eaee2fedbacdccf1affcaff555d1449e1e7` |

### 2.3 Golden GL (Mesa llvmpipe forçado; C3 host)

Renderer: `llvmpipe (LLVM 23.1.7, 256 bits)`; versão `OpenGL ES 3.2 Mesa 26.3.3-arch3.1`
(EGL surfaceless, pbuffer 320×240).

| Vetor | Conteúdo | SHA-256 |
|---|---|---|
| `gl_alpha_depth` | alpha 0/255/0.5, thresholds 127/128/1.0, blend SRC_ALPHA/1-SRC_ALPHA, depth z=-1/0/1 LEQUAL | `20034889b1053dfc7ea910eb58f603f972f96acd9459701da9db15b9a556e59e` |
| `gl_clip_negative` | coordenadas negativas/fora, scissor negativo/vazio/grande, clip z | `15143db1f200c4c88f04a2a432e7a98ca4080d7d9f58f6179abec2a4c67f7293` |
| `gl_texture_wrap` | 7 renders: 4×4 com cores de fronteira de paleta (0x0000..0xFFFF) em REPEAT/CLAMP/MIRROR × REPEAT/CLAMP + textura 1×1 constante | `023880ba71573031ecc1268e333afe24761285106edc6ca33bbed200c890e65b` |
| `gl_fog` | fórmula RDP5 fog em bytes para fa=0,1,8,16,31,32 | `9121ed0297c5bbe770b5161288cfaf378c0bec04e058fdd0b83f91573b4ab6eb` |
| `gl_culling` | winding CW/CCW com CULL_FACE BACK e front-face inverso | `0d118c237217bf249648fa3efefbd4be0c5effe568e578fb9505f86624cc8c4d` |

Casos extremos não-GL (decals, transparência de estado, mudança de material/framebuffer,
scissor/viewport, elisão, const-alpha) ficam nos vetores `replay_state`, `replay_record`,
`render_targets`, `compositor` e `material_*`; decals/transparência em pixels GL também são
cobertos pelo `gles_fixture.so` existente executado pelo `make test`.

### 2.4 `expected_gaps` (separados; nunca mascarados)

`expected_gaps` são categoria separada de `vectors`; qualquer drift do witness com hash
falha com `FAIL expected_gap ...`, e os testes negativos em `tests/phase3_golden_fixture.py`
provam tanto drift estrito quanto drift de gap.

- `FID-06_gles_blend_rounding` (witness GL `gl_gap_blend_rounding`, hash
  `f0da10135b25928f79dddf5ae2f8eee4dbe3830a6f5058661242ea2e151d1d26`): GLES arredonda blend
  em vez de truncar RDP; hash captura a aproximação atual, não paridade RDP.
- `FID-03_decal_d24_slope` (documental): DEC por D24 + `decal_slope` aproximado; sem oráculo
  RDP DZ/coverage offline.
- `FID-07_coverage32_single_sample` (documental): coverage32 single-sample e Bayer ordenado
  determinístico em vez de cobertura subpixel real.
- `FID-06_memory_alpha_prim_dz_rgb555_postblend` (documental): memory-alpha/VISCVG/DZ e
  RGB555 pós-blend fora do subset implementado.

## 3. Mutação — 13/13 mortos, 0 sobreviventes

Ferramenta: `python3 tools/phase3/mutation_check.py` (cópias hardlink em `build/`, hash dos
originais verificado antes/depois; baseline de cada teste verde antes de mutar). Log bruto:
`/tmp/opencode/mutation-results.log` e `.json`.

| Mutante | Arquivo | Teste que matou | Evidência |
|---|---|---|---|
| `byte_textures_off` (`RGDS_P2_BYTE_TEXTURES=0`) | `port/gfx_rgds_gles.h` | `texture_constant_fixture.c` | assert bypass CC9 falha |
| `fid16_clamp_x_removed` | `donor/include/fid16_safety.h` | `tests/phase3_fid16_fixture.py` | fixture C retorna 1 no clamp OOB |
| `alpha_proof_lt_to_le` | `port/rgds_alpha_proof.h` | `alpha_proof_fixture.c` | assert `proven_reject==!pass` falha |
| `alpha_proof_drop_pattern_exclusion` | `port/rgds_alpha_proof.h` | `alpha_proof_fixture.c` | assert `PASS_EXCLUDED` para ALPHA_PATTERN falha |
| `material_key_no_normalize` | `port/rgds_material_key_lab.h` | `material_key_fixture.c` | assert `changed>0` falha (compila) |
| `replay_elide_empty_scissor_off` | `port/rgds_replay_record.c` | `replay_record_fixture.c` | assert `skip_reason==SKIP_EMPTY_SCISSOR` falha |
| `replay_elide_const_alpha_off` | `port/rgds_replay_record.c` | `golden_hashes.py --check` | `replay_record` hash muda; FAIL=1 |
| `texture_const_rescan_broken` | `port/rgds_texture_resources.c` | `texture_constant_fixture.c` | constância stale após mutação de alpha falha |
| `settings_default_volume_changed` | `port/rgds_settings.c` | `rgds_settings_store_fixture.c` | assert default `VOL_MASTER==100` falha |
| `settings_p3_native_default_off` | `port/rgds_settings.c` | `golden_hashes.py --check` | `settings_profiles_clock` hash muda; FAIL=1 |
| `fid05_decode_floor` | `port/rgds_texture_key.h` | `tests/phase3_fid05_fixture.py` | `FAIL FID-05: decode não é bit replication` |
| `compositor_dirty_span_full_upload` | `port/rgds_compositor.c` | `compositor_fixture.c` | assert upload parcial/unchanged falha |
| `clock_resume_no_reset` | `port/frame_clock.c` | `clock_fixture.c` | assert histórico/lead reset no resume falha |

Observação: `material_key_no_normalize` foi ajustado durante a validação para mutar a
condição de elisão (compila e falha por asserção), evitando um “kill” apenas por warning de
parâmetro não usado; todos os 13 mutantes acima compilam e falham em teste/asserção/fixture.

## 4. Lifecycle/reinit/teardown/context loss

`tests/phase3_lifecycle_fixture.py` compila `tests/phase3_lifecycle_fixture.c` com ASan+UBSan
e executa em diretório temporário:

- `platform_identity`: 128 ciclos de precedência/valores, override `BANANA_BOARD`, repeats,
  firmware aceito/rejeitado e callbacks nulos.
- `platform_lifecycle`: 8 ciclos init/close (inclusive close idempotente), lid close/open,
  `take_resumed`, `resume_event` com jump/SIGCONT, `rebase`.
- `frame_clock`: 6 ciclos `memset(0xA5)` + `init`, config 20/30/60, taxa inválida ignorada,
  reinit de mesmo rate sem bump de epoch, resume com jump de 5 s, sem catch-up (`late_updates`
  inalterado; `resume_at_ns` consumido), resolution_changed.
- `p3_profile`: 128 rodadas × 9 entradas, tabela/parse/lookup/fallback/format, buffers
  pequenos/nulos falham fechado; `rgds_settings_effective` com `optimized`.
- `rgds_settings`: load/save/reload em 4 ciclos, reset para defaults quando arquivo some,
  defaults NATIVE 1024 com `RGDS_P3_PROFILE=optimized` e volta ao legacy sem env.
- `p3_diag`: default desligado não cria diretório; start/stop/flush, start reentrante
  no-op, stop duplo/API após stop segura, reinício cria `session-0002`, `profile=diagnostic`
  em root separado; `.active` removido e `summary.json` presente.
- `rgds_render_targets`, `rgds_compositor`, `rgds_texture_resources`, `rgds_replay_record`:
  3 ciclos completos de open/select/upload/draw/close com mock GL rastreando nomes vivos;
  `mock_live_count()==0` e `generated==deleted` em cada ciclo; close idempotente em struct
  zerado; perda de contexto simulada (nomes abandonados sem delete, structs zerados e
  reconstruídos) e teardown sem vazamento ou erro de GL.
- Roda os fixtures host existentes `platform_identity_fixture`, `clock_fixture`,
  `render_targets_fixture`, `compositor_fixture`, `phase3_fixture` (SDL offscreen/dummy +
  GLES) e `tests/p3_profiles_module_fixture.py`; todos PASS.

## 5. Achados, observações e limites

- **Nenhum bug funcional novo de produção** foi revelado pelos fuzzers/goldens/mutações
  dentro do subset coberto; os achados de execução foram corrigidos no próprio código de
  teste (tamanho de buffers de replay 6 vértices no golden, contagem de vértices no probe GL,
  uniform `cutoff` persistente no probe GL, casts `uint32_t` em `GBL_c1/c2` no fixture para
  evitar UB de shift assinado do macro do donor, skip de id 0 em DeleteFramebuffers(5) do
  mock).
- **Observação pré-existente:** `port/p3_diag.c` emite `-Wformat-truncation` com GCC 16.2.1
  (`-Wall -Wextra -Werror`); não é código desta ownership e não foi alterado. O lifecycle
  compila apenas esse objeto com `-Wno-format-truncation`, mantendo `-Werror` nos demais
  arquivos/fixture.
- **Donor:** `donor/` é ignorado pelo git e não veio no worktree novo; validei com um link
  simbólico read-only temporário para `repo/donor` (removido antes dos commits para deixar
  `git status` limpo). No repo integrado o donor já existe; `make test` já exige donor para
  FID-05/FID-16, e os novos testes que usam `PR/gbi.h`/FID também falham claramente se ele
  faltar (sem mascarar SKIP).
- **Limitações C3/C6:** tudo é C3 (host/mock/llvmpipe). Não há ROM, cenas retail, Mali/Panfrost,
  scanout físico, suspend físico, medição de FPS nem validação D5/D6/D7. Os hashes GL são
  válidos para Mesa llvmpipe 26.3.3/LLVM 23.1.7; em renderer/versão diferente
  `golden_hashes.py` registra `SKIP` explícito para GL (não PASS) e nunca aceita hash
  divergente no mesmo renderer. `expected_gaps` FID-03/06/07 continuam abertos.
- **Tempo:** `phase3_golden_fixture.py` ~39 s (repetições/negativos/byte-compare);
  `phase3_lifecycle_fixture.py` ~6 s; `fuzz_gbi` ~2 s; `mutation_check.py` ~1 minuto.

## 6. Integração para o lead

`tools/phase3/run_fidelity_gate.sh` **não foi editado**; ele já descobre e executa
`tests/phase3_*.py`, como confirmado no gate: `PASS=25 FAIL=0 SKIP=6` com
`phase3_fuzz_gbi_fixture.py`, `phase3_golden_fixture.py`, `phase3_lifecycle_fixture.py` e
`phase3_tests_fixture.py` PASS. Nada a mudar no wrapper para os fixtures Python.

Sugestão para `make test-all`/CI (aditivo; fora desta ownership):
- incluir `tests/phase3_fuzz_gbi_fixture.py`, `tests/phase3_golden_fixture.py`,
  `tests/phase3_lifecycle_fixture.py` e `tests/phase3_tests_fixture.py` em um alvo
  `test-phase3-infra` (ou chamar via gate; o gate já cobre por glob);
- rodar `python3 tools/phase3/mutation_check.py` como job/etapa opcional (mais lento; exige
  donor e compilador host; não roda em `make test` rápido);
- `make test` original permanece intocado e continua com 174 PASS; não há alteração de
  produção, Makefile, donor ou tooling para integrar além de copiar os arquivos deste branch
  e opcionalmente expor os alvos acima.
