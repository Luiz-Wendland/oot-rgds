# Revisão adversarial independente 2/10 — Correção matemática e numérica

Data: 2026-12-25. Revisor independente (não implementou o código). Escopo: branch integrada em
`/home/luiz/dev/oot-rgds-phase3/repo`, base `187bb92`, alvo pedido `a1928d8` (o checkout atual
avançou para `1f1ae81`, que contém `a1928d8` e o conserto de formatação `6a83f30`; os achados
abaixo citam o arquivo/linha atuais e anotam quando o defeito existia só em `a1928d8`).

Método: leitura estática de `port/rgds_shader_source.c`, `port/rgds_cc9_analysis.h`,
`port/rgds_texture_resources.[ch]`, `port/gfx_rgds_gles.[ch]`, `port/rgds_texture_key.h`,
`port/rgds_alpha_proof.h`, `tests/*`, `native-base.diff`, `donor/include/fid16_safety.h`,
`donor/src/code/z_kankyo.c`, `donor/src/code/z_lights.c`, `donor/src/buffers/zbuffer.c`, e dos
relatórios `SHADER_OPTIMIZATION_REPORT`, `BIFROST_ISA_COMPARISON`, `FID16_STATUS`,
`FIDELITY_REPORT`; comparação com a Fase 2 (`EXACT_SHADER_RESEARCH`,
`TEXTURE_FILTERING_RESEARCH`, `FIDELITY_CONTRACT`, `ADVERSARIAL_REVIEW`). Execução host
read-only: `shader_source_parity.py` (optimized/reference), fixtures `shader_exact` (default,
`BYTE_TEXTURES=0`, `CC9_SPECIALIZE=0`), `texture_constant_fixture`,
`phase3_fid05_fixture.py`, `phase3_fid16_fixture.py`, `tools/phase3/test_shaders.py`
(incluindo llvmpipe) e verificações numéricas próprias em `/tmp/opencode/r2` (modelo Python de
300.000 chaves aleatórias do CC9 e diferenciais GL llvmpipe com chaves aleatórias/NaN).
Sem aparelho, SSH, rede, ROM; nenhum arquivo do repo/donor/auditoria/sistema foi editado além
deste relatório.

---

## 0. Resumo dos achados

| ID | Severidade | Assunto | Veredito |
|---|---|---|---|
| R2-01 | **Alta (fidelidade) / 1 LSB** | FID-05: oráculo não pinado + duas expansões 5→8 incoerentes no mesmo renderer (CI replication × RGBA16/fill floor) | Condicionado / bloqueado |
| R2-02 | **Média** | FID-16: clamp de OOB não preserva a semântica N64 de leitura fora dos limites; relatório usa rótulo D1 de forma ampla | Aceito como correção de segurança; relatório a corrigir |
| R2-03 | **Média** | Clamp exato point/final com `cw=0`/NaN/Inf: premissa fora do domínio; fixture NaN não cobre textura/uv NaN e alegação de "mesmo comportamento" não é provada | Condicionado a validação Mali + correção de texto |
| R2-04 | **Baixa** | Oráculo do teste de 2048 chaves é o próprio `cc9_cycle_range`/`cc9_final_byte_safe` (circular); prova intervalar é correta, evidência menos forte que o texto | Corrigir teste |
| R2-05 | **Baixa** | Bypass de textura constante não tem teste GLES/replay/TMEM fim-a-fim; só heurística mockada e emitter | Corrigir teste/evidência |
| R2-06 | **Média (config/relatório)** | `RGDS_P3_TEXTURE_CONST` é inerte; perfis contradizem o relatório (`Reference`/`Optimized` com `SHADER_EXACT=1` ativam textura constante; `Experimental GLES` desliga tudo); `effects_exact` diverge do renderer | Corrigir flags/perfis/relatórios |
| R2-07 | **Baixa** | `BIFROST_ISA_COMPARISON` afirma redução de `FFLOOR`/`FROUND` mas as somas são 554 nos 4 perfis; em `a1928d8` os deltas saíram como `+d` (corrigido em `6a83f30`) | Corrigir texto/métricas |
| R2-08 | **Baixa** | Fixture FID-16 não reproduz o índice `^3` da captura 5551 real e só faz regex nos call sites de `z_kankyo/z_lights` | Reforçar fixture |
| R2-09 | **Baixa** | Cobertura (`phase3_coverage.*`) ainda marca FID-05/FID-16/R2-035/036/041 como pendentes/bloqueados contra relatórios que os declaram feitos; typo em `native-texture-key.c:74` | Sincronizar trilha de auditoria |
| R2-10 | **Baixa** | `shader_exact_gl_fixture` não liga o uniforme `tex1` à unidade 1 (sampler default 0); o teste de dois samplers B nunca amostra a unidade 1 de fato | Corrigir fixture |

Núcleo matemático novo **R2-035 (point clamp), R2-036 (final clamp CC9) e R2-041
(constante) está correto no domínio finito de bytes**, com as ressalvas de domínio NaN/Inf
(R2-03) e de evidência (R2-04/05/10). O maior bloqueio numérico/fidelidade é FID-05
(R2-01), que não fecha sem oráculo externo pinado e é internamente inconsistente entre
formatos 5-bit.

---

## 1. Achados detalhados

### R2-01 — FID-05: decisão de replicação sem oráculo pinado e expansão 5→8 divergente entre formatos

- **Severidade:** Alta para fidelidade/decisão de contrato; impacto numérico máximo 1 LSB por canal em 15/32 níveis.
- **Arquivos/linhas/commit:** `port/rgds_texture_key.h:72-84` (`rgds_texture_decode_ci`, replication); `donor/port/src/gfx/gfx_pc.c:76,849-851,4975-4977` (`SCALE_5_8` floor em `import_texture_rgba16` e `rdp.fill_color`); `tests/donor_renderer_fixture.c:108-111,1523-1531`; `tests/phase3_fid05_ci_decode_fixture.c:19-45`; `reports/FIDELITY_REPORT.md:44-68,113-117`; `reports/phase3_coverage.csv:8,183,197`. Commits `9aa1f39`/`1d3df06` (formula do helper não foi alterada; só testes/oráculo do fixture).
- **Evidência/contraexemplo numérico:**
  - Replicação `r8=(r5<<3)|(r5>>2)` vs floor `(r5*255)/31` divergem em 15 dos 32 níveis (`4→33 vs 32`, `8→66 vs 65`, `12→99 vs 98`, `13→107 vs 106`, `16→132 vs 131`, `17→140 vs 139`, `20→165 vs 164`, `21→173 vs 172`, `22→181 vs 180`, `24→198 vs 197`, `25→206 vs 205`, `26→214 vs 213`, `28→231 vs 230`, `29→239 vs 238`, `30→247 vs 246`). O relatório acerta `15/32`.
  - O mesmo renderer usa **duas regras para o mesmo canal de 5 bits**: uma paleta CI RGBA5551 com `r=16` decodifica `132` via `rgds_texture_decode_ci`, enquanto uma textura RGBA16 com o mesmo `r=16` decodifica `131` via `SCALE_5_8`; `rdp.fill_color` também usa `SCALE_5_8` (131). Logo, a afirmação de que a replicação é "a expansão padrão de 5 bits do N64/RDP" (`FIDELITY_REPORT.md:50-52`) não é internamente coerente com o restante do donor neste checkout. Se a replicação é o oráculo correto, `import_texture_rgba16`/`SCALE_5_8` também está errado por 1 LSB nos mesmos 15 níveis; se floor é o correto, a decisão experimental está errada. As duas não podem estar certas simultaneamente para o mesmo pipeline de texel N64.
  - A Fase 2 (`FIDELITY_AND_EQUIVALENCE.md:75,121-128`; `FIDELITY_CONTRACT.md:54,171-172,471`) exige **pinar fonte externa independente (Miyoo/ParaLLEl/RDP) com licença/proveniência antes de decidir** e substituir a tolerância ≤3 por exatidão. O relatório reconhece a falta de pin em `Riscos` (linha 116), mas na decisão (linhas 50-56) afirma "justificativa aritmética/hardware" e "expansão padrão" sem fonte local; a cobertura ainda classifica `FID-05/EQ-03/R2-007` como `BLOCKED_EXTERNAL/PENDENTE`.
  - O fixture de colisão do renderer (`donor_renderer_fixture.c:108-111`) compara com tolerância global ±3; trocar `expand_collision5` de `(v*255+15)/31` para replicação produz diferença máxima 1 em 4 níveis (`3,7,24,28` contra round) e 15 contra floor, toda mascarada por ±3. O teste `phase3_fid05_fixture.py:42` só faz `require` de string no fonte; não executa a colisão contra o oráculo exato. A nova fixture `phase3_fid05_ci_decode_fixture.c` é exaustiva e exata para o helper (0..65535, confirmado PASS), mas valida o helper contra a própria fórmula de replicação, não contra o hardware.
- **Correção/teste:** (a) não declarar FID-05 decidido; manter a cobertura em `BLOCKED_EXTERNAL` até pin externo com licença/proveniência; (b) unificar a conversão 5→8 para todas as origens 5-bit (`rgds_texture_decode_ci`, `SCALE_5_8` de RGBA16/fill, e revisar `IA4` 3-bit `*0x24` vs replicação completa `(x<<5)|(x<<2)|(x>>1)`), ou marcar explicitamente a divergência como aberta; (c) adicionar teste exato de colisão/paleta sem tolerância ±3 (ou `pixel_exact`) comparando também RGBA16 e CI com o mesmo nível 5-bit; (d) remover a asserção "standard N64/RDP" do comentário/fixture até o pin.
- **Veredito:** **Reprovado como decisão fechada; condicionado.** A fixture exaustiva do helper em si está correta, mas não resolve o oráculo nem a inconsistência RGBA16/CI/fill.

### R2-02 — FID-16: clamp de OOB é correção de segurança, não equivalência N64; rótulo D1 amplo demais

- **Severidade:** Média (documentação/contrato; código defensivo é correto).
- **Arquivos/linhas:** `donor/include/fid16_safety.h:12-36`; `native-base.diff` (blocos `src/code/z_kankyo.c:310-319`, `src/code/z_lights.c:345-366`, `src/buffers/zbuffer.c:8-15`); `reports/FID16_STATUS.md:4,30-36,42-43`; `reports/FIDELITY_REPORT.md:4,14,37-42`; `tests/phase3_fid16_gzbuffer_fixture.c:84-116`.
- **Evidência/contraexemplo numérico:**
  - Para coordenadas válidas `0≤x<320, 0≤y<240`, `rgds_fid16_read_zbuf` retorna exatamente `zbuf[y][x]`; isso está correto e coberto.
  - Fora da tela, o N64 original **não** faz clamp à borda: em layout row-major `gZBuffer[y][x]` com `x=400,y=0` lê o offset linear `0*320+400=400`, que é `gZBuffer[1][80]`; o helper lê `gZBuffer[0][319]`. Com `x=-1,y=0` o original lê memória anterior ao array (comportamento UB/aliasing), o helper lê `[0][0]`. Portanto o clamp é uma **mudança deliberada de semântica para OOB**, não equivalência D1 com o N64; o texto reconhece só "coords válidas idênticas", mas `FID16_STATUS.md:4`/`FIDELITY_REPORT.md:4` rotulam o pacote como "C3/D1 (host)" sem separar essa mudança.
  - O clamp é realmente necessário no call site de glow: com `wX = nextafterf(1.0f,0)` (`0.9999999403953552`), `(wX*160.0f)+160.0f` arredonda para exatamente `320.0f` em fp32 (verificado em Python/struct), e com `wY=-0.9999999403953552`, `(wY*(-120.0f))+120.0f` arredonda para `240.0f`; o cast `(s32)` produz 320/240, fora do array, mesmo com `fabsf(wX)<1`. O helper evita o OOB aqui (clamp→319/239). Isso confirma o valor do fix, mas também mostra que o intervalo "válido" do N64 original não coincide com a borda para esses casos.
  - `z_kankyo.c:316-318` e `z_lights.c:360-366` usam a ordem correta `(x,y)` e tipos `s32`/`u16` sem overflow (a promoção de `u16` a `int` e `<<2` máximo 262140 < `INT_MAX` está OK; o fixture testa `INT_MIN/INT_MAX` e varredura de borda). O ramo `__3DS__` segue em `PortZBuf_Read`.
  - `sSunDepthTestX/Y` são `s16`; o cast de `screenPos.x/y` (float) para `s16` antes do clamp é preexistente e pode ser UB/truncar para valores enormes; o clamp só recebe o `s16` já convertido. Não é regressão, mas limita a afirmação "bounds de qualquer coordenada".
- **Correção/teste:** rotular FID-16(F) como correção de segurança/contractdelta com domínio afirmado apenas para `0..319/0..239`; documentar explicitamente que OOB difere de leitura N64/UB; adicionar teste que exercite o arredondamento fp32 `320/240` (ou um modelo) e, se possível, compile/chame as funções reais `Environment_GetPixelDepth`/`Lights_GlowCheck` com stubs em vez de só regex.
- **Veredito:** **Aceito o código como safety fix; relatório/classificação D1 a corrigir.** Não é um bug numérico no helper.

### R2-03 — Clamp exato e domínio não finito (`cw=0`/NaN/Inf): premissa excluída, teste insuficiente e comentário superestimado

- **Severidade:** Média (risco de comportamento em hardware não medido; opt-in hoje, mas perfis põem `SHADER_EXACT=1`).
- **Arquivos/linhas:** `port/rgds_shader_source.c:57-66,171-212,238-263`; `tests/shader_exact_gl_fixture.c:19-24,124-147`; `tools/phase3/test_shaders.py:112-113`; `reports/SHADER_OPTIMIZATION_REPORT.md:29-31,100-106,123`; `reports/SHADER_OPTIMIZATION_REPORT.md` comentário no código `shader_source.c:202-206`.
- **Evidência/contraexemplo numérico:**
  - A prova de remoção do clamp point é válida apenas se `fetch_n64` retornar finito em `[0,1]` (RGBA8 normalizado/NEAREST). Para `uv = tcw/cw` com `cw=0`, `0/0` gera NaN/Inf; a premissa falha. A prova do clamp final é válida para inteiros de bytes finitos; com `shade=colw/cw` NaN/Inf, `bs=floor(clamp(shade,0,1)*255+0.5)` e o clamp externo `clamp(vec4(...),0,255)` têm semântica indefinida em GLSL/SPIR-V (`clamp(NaN)` não é contrato); remover o clamp externo muda o código e não está provado equivalente.
  - O teste `shade_final` (`key=6066606660666066`, `flags=00120001`) tem **sem TEX0/TEX1 e sem AFFINE_UV**: o VS `VS_NAN` zera `tc=0,tcw=0,colw=0,cw=0`, mas `uv=tc=0` é finito; só `shade=0/0` fica NaN. A chave `A_point` (`e000e00010002000`, `flags=000a0008`) tem `TEX0` + `AFFINE_UV` (0x80000): nela `uv=tcw/cw=NaN`. Ao rodar localmente o próprio `shader_exact_gl_fixture` com `nan=1` para `A_point base vs point/final/all`, o llvmpipe **segfaultou (SIGSEGV, rc=139)** em `textureLod` com UV NaN, tanto baseline quanto variante. O gate existente nunca exercita esse caso. Não estou afirmando que o crash seja causado pelo emissor (é o driver/llvmpipe), mas mostra que (a) o fixture NaN não cobre o caminho texturizado/AFFINE, (b) "comportamento pré-existente igual" não é demonstrado, e (c) o domínio NaN/Inf pode gerar comportamento indefinido/crash no host, muito longe de "equivalente".
  - `shader_source.c:205-206` afirma "NaN/Inf from cw=0 ... remains the same pre-existing behavior", enquanto `SHADER_OPTIMIZATION_REPORT.md:31,123` admite que `clamp(NaN)` é indefinido e que o teste é só llvmpipe. Há contradição de redação. Além disso, os perfis `optimized`/`reference`/`direct_kms`/`diagnostic` exportam `RGDS_P3_SHADER_EXACT=1` (ver R2-06), então o perfil recomendado usa o caminho sem clamp, não só um A/B opt-in raro.
- **Correção/teste:** declarar inequivocamente que o perfil exato **não tem prova para entradas não finitas** e que `clamp(NaN)` é UB/indefinido (não "mesmo comportamento"); antes de qualquer default/hardware, adicionar teste GLES com chaves texturizadas+AFFINE e `w=0/w<0/NaN/Inf`, com expectativa de segurança (não crash/NaN determinístico) e validar em Mali; se necessário, manter `SHADER_EXACT=0` em perfis chamados "reference" ou restringir a remoção a chaves sem `shade`/`uv` (fontes provadamente finitas) ou gates cw>0 no VS. Corrigir comentário do código e relatório.
- **Veredito:** **Condicionado / risco residual.** A prova finita está certa; o caso não finito não está coberto nem provado.

### R2-04 — Teste de 2048 chaves do clamp final é circular (usa o mesmo analisador do emissor)

- **Severidade:** Baixa (teste/evidência; não encontrei contraexemplo numérico).
- **Arquivos/linhas:** `tests/shader_exact_fixture.c:26-31,174-207`; `port/rgds_cc9_analysis.h:48-71`; `reports/SHADER_OPTIMIZATION_REPORT.md:29-30`.
- **Evidência:** `ranges()` chama `cc9_cycle_range` e `expected=cc9_final_byte_safe(prev)`, exatamente as funções que o emissor `cc9_fast_cycles` usa para decidir remover o clamp. Se `cc9_cycle_range`/`cc9_fast_operand` tivesse erro de intervalo, o teste continuaria passando; ele só verifica coerência textual entre emissor e helper. A alegação "compara com o oráculo intervalar" (`SHADER_OPTIMIZATION_REPORT.md:30`) não é um oráculo independente. O diferencial GL llvmpipe cobre apenas 6 casos de chaves (`tools/phase3/test_shaders.py:57-70,106-113`).
- **Verificação independente nesta revisão:** implementei um modelo Python independente do CC9 de referência (`cc9_abd/cc9_c/cc9_eq`), do emissor rápido e das ranges, e rodei 300.000 chaves aleatórias com bytes aleatórios por fonte: `bad_range=0`, `bad_fast=0`, `bad_safe=0`. Também rodei o `shader_exact_gl_fixture` em 16 chaves aleatórias (3 trials cada, base vs all) com 7 perfis de flags: `0/921600` bytes de diferença em todos, `glerr=0`, rc=0. Assim, a prova **parece correta** (produto máximo 511×255=130.816 < 2^24; `cc9_floor_product` confere com `floor((n+128)/256)` inclusive negativos; `cc9_range_in_byte` exige as duas lanes), mas a evidência versionada deveria ser independente.
- **Correção/teste:** adicionar ao fixture um oráculo independente (reimplementação da aritmética de referência e cálculo de range separado do helper do emissor) e/ou enumeração de valores aleatórios de operandos verificando `safe ⇒ saída inteira ∈[0,255]` e `fast == reference`; manter também o teste de mutação `KEY_A` (clamp mantido) e `DRGDS_P2_CC9_SPECIALIZE=0`.
- **Veredito:** **Código/prova aceitos; teste a reforçar.**

### R2-05 — Bypass de textura constante: heurística e emitter testados, integração GLES/replay/TMEM não

- **Severidade:** Baixa.
- **Arquivos/linhas:** `port/rgds_texture_resources.c:35-40,98-153`; `port/rgds_texture_resources.h:58-75`; `port/gfx_rgds_gles.c:465-480,611,1227-1232`; `tests/texture_constant_fixture.c:51-114`; `tests/shader_exact_gl_fixture.c:117-123`; `reports/SHADER_OPTIMIZATION_REPORT.md:21,33-37,110`.
- **Evidência/observação:** o fixture `texture_constant_fixture` usa um mock GL e verifica bem: detecção de 4 canais, mutação de alpha, `TexSubImage2D`, rename pinado/geração antiga mantendo `constant`, strip 1×N e gate do perfil. A inspeção do código confirma que a constância é recomputada a cada upload, não é publicada em falha de `check`, entra no snapshot `rgds_textures_pin`, e o merge compara `id/w/h/filter/cms/cmt` (o campo `constant` é derivado da mesma geração/filtro efetivo já em `b->tex.filter`; não há inconsistência aí). Porém **não existe teste que passe por `effective_filter` → `common_uniforms`/`record_batch` → replay** com textura constante: o `shader_exact_gl_fixture` só usa texturas constantes no emitter base vs exact com `filter` aleatório, sem chamar `effective_filter`; `gles_fixture` existente não verifica `textures.constant_filter_bypasses`/uniforme `filterN` zero no record/replay. Também não há teste de que os caminhos de compactação/mirror+clamp/TMEM do donor cheguem ao mesmo `upload` com bytes constantes (o código mostra que sim: `gfx_upload_texture` compacta/expande antes de chamar `rgds_textures_upload`, e todo upload de material usa o mesmo callback; mas é evidência estática).
  - Matematicamente a invariância está correta: para todo byte `k`, point=`floor(k/255*255+0.5)=k`; 3-tap `k+floor((w·0+16)/32)=k`; strip `k+floor(16/32)=k`; mid `floor((4k+2)/4)=k`; e o limite de texto do relatório de legado (`b/255` vs `b*(1/255)` 1 ULP) é uma razão válida para excluir shaders normalizados (confirmo que a diferença pode existir em fp32; o caminho CC9 byte não tem esse problema).
- **Correção/teste:** adicionar fixture GLES que suba textura constante (inclusive 1×N/N×M e após rename/TexSubImage/TMEM/compact) com shader CC9 byte e `filter=1` e valide uniforme `filter0/1=0`, contador `constant_filter_bypasses`, e igualdade de bytes com o mesmo shader em `filter=0` e com o caminho não-constante; incluir um teste no replay selado com geração pinada antiga/nova.
- **Veredito:** **Implementação aceita na inspeção; evidência/teste incompletos.**

### R2-06 — Flags/perfis de perfil contradizem o relatório e o renderer (`RGDS_P3_TEXTURE_CONST` inerte; `Reference/Optimized` com exact ON)

- **Severidade:** Média (config/contrato; pode ativar a otimização em perfil errado e desligar no experimental).
- **Arquivos/linhas:** `port/gfx_rgds_gles.c:1227-1232` (só lê `RGDS_P3_SHADER_EXACT`; `constant_bypass_enabled=!!s.shader_exact`); `port/rgds_settings.c:150-157` (`effects_exact` considera `!shader` como exato e `texture=1` como não exato); `tools/phase3/profile_table.py:20-55,68-78,142-150`; `tools/phase3/launchers/*.sh:8-9`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:48-50,66,209`; `reports/SHADER_OPTIMIZATION_REPORT.md:12-14,21`; `tools/phase3/README_PHASE3.md:41-42`.
- **Evidência:** o renderer lê **somente** `RGDS_P3_SHADER_EXACT`; `RGDS_P3_TEXTURE_CONST` não é lido em nenhum lugar de runtime (`grep` só acha settings/profile/launcher). Consequências:
  - Perfil `optimized` (recomendado), `reference`, `direct_kms` e `diagnostic` exportam `RGDS_P3_SHADER_EXACT=1` e `RGDS_P3_TEXTURE_CONST=0`: ativam **tanto** os clamps exatos **quanto** a detecção/bypass de textura constante, apesar de `TEXTURE_CONST=0` e de o relatório de perfil dizer que a flag é "planejada/inerte até integração".
  - Perfil `experimental_gles`/`max_experimental` exportam `SHADER_EXACT=0` e `TEXTURE_CONST=1`: o renderer fica todo em referência (`constant_bypass_enabled=0`), ou seja, o perfil "experimental shader/texture path" não ativa nem shader exato nem textura constante.
  - `rgds_settings_effective()` classifica `effects_exact=1` quando `RGDS_P3_SHADER_EXACT` está ausente (default do renderer é `s.shader_exact=0`, referência), e `effects_exact=0` quando `SHADER_EXACT=1, TEXTURE_CONST=0` (quando o renderer está com tudo ativo). O log `[settings]` pode contradizer o log `[p3-shader-exact]`.
  - `SHADER_OPTIMIZATION_REPORT` diz "default OFF ... sem a variável o caminho é referência" (verdade no renderer), mas os launchers chamados `Reference 1024 (exact)` usam `SHADER_EXACT=1`; o nome/claim de referência fica ambíguo.
- **Correção/teste:** decidir se `RGDS_P3_TEXTURE_CONST` deve ser lido (ex.: `constant_bypass_enabled = shader_exact && texture_const` ou independente), alinhar a tabela de perfis/launchers/README ao comportamento real, e corrigir `rgds_settings_effective` para refletir o default `shader_exact=0` e a composição real. Adicionar teste que abra contexto com cada combinação de env e verifique `s.shader_exact`/`constant_bypass_enabled` e log de settings.
- **Veredito:** **Relatórios/perfis reprovados; corrigir antes de promoção.**

### R2-07 — BIFROST: afirmação de menos `FFLOOR`/`FROUND` não bate com as somas da tabela; `a1928d8` tinha placeholders `+d`

- **Severidade:** Baixa (relatório/modelo estático, não afeta execução).
- **Arquivos/linhas/commit:** `reports/BIFROST_ISA_COMPARISON.md:51-62` (tabela e frase), `:22-24`; `tools/phase3/shader_isa.py:414-423,591-594`; commit `a1928d8` (placeholders) → `6a83f30` (fix de `format(v, fmt)`).
- **Evidência numérica:** a tabela NIR final mostra `ffloor=554` em **baseline, point, final e all** (`533/554/557/554/89`, etc.), e a coluna ISA mostra `FROUND=554` em **todos os quatro**; a frase "aparece como menos `FClamp`/`FFLOOR` em SPIR-V e menos `FROUND`/`FADD`/`FMIN`-clamp ... no Bifrost" é imprecisa/contraditória para `FFLOOR`/`FROUND` (o que de fato cai é `FClamp`/`OpExtInst` no SPIR-V e `FADD`/`FMA` no ISA: FADD 691→651, FMA 1090→1091 em `all`, etc.). Em `a1928d8`, os bullets de §2 e §5 continham literalmente `+d`/`+.3f` porque o script usava `fmt.format(v)` (sem campo `{}` em `"{:+d}"`); isso foi corrigido em `6a83f30`, que já está no HEAD atual (`1f1ae81`), mas quem revisar exatamente `a1928d8` vê números inválidos no texto. A frase de §4 continua imprecisa no HEAD.
- **Correção/teste:** reescrever a frase para dizer que a remoção de `FClamp` de SPIR-V se reflete em menos `FADD`/`FMA`/clamp fundido no Bifrost, sem afirmar queda de `FFLOOR`/`FROUND` (as somas são constantes); verificar com parser que os placeholders não voltem (teste de string no relatório gerado ou assert de tipos).
- **Veredito:** **Baixa; corrigir redação e registrar que o defeito de formatação de `a1928d8` foi sanado em `6a83f30`.**

### R2-08 — Fixture FID-16 não reproduz o `^3` da captura 5551 real e não compila os call sites de `z_kankyo/z_lights`

- **Severidade:** Baixa (teste).
- **Arquivos/linhas:** `tests/phase3_fid16_gzbuffer_fixture.c:45-65` (`pack5551` escreve `gPauseBgFrameBuffer[y][x]`, comentário "same packing as rgds_gles_capture_top5551"); `port/gfx_rgds_gles.c:996-1005` (captura real escreve `out[(y*RGDS_W+x)^3u]`); `tests/phase3_fid16_fixture.py:72-90` (só regex em `z_kankyo/z_lights`).
- **Evidência:** o tempo real `rgds_gles_capture_top5551` grava em ordem de palavras de 64 bits (`^3`), como o donor espera; o fixture grava linearmente. O teste de separação de buffers não depende disso (verifica só que o buffer de pausa e `gZBuffer` não se sobrepõem), mas a linha "same packing" é falsa e não há verificação de que a captura real preserva a orientação/topologia esperada por `PreRender_RestoreFramebuffer`/`TransitionTile_Draw`. Além disso, `Environment_GetPixelDepth` e o cálculo de coordenadas/ordem `(x,y)` de `Lights_GlowCheck` não são compilados no fixture (só `zbuffer.c` + header + regex); um erro de troca de argumentos ou de cast `s32` nos call sites passaria pelas checagens atuais (a inspeção manual aqui confirma que hoje a ordem está correta).
- **Correção/teste:** fazer o fixture replicar `out[(idx)^3]`/comparar os bytes resultantes com o layout esperado; adicionar um fixture C que compile as funções (ou helpers extraídos) de `z_kankyo/z_lights` com stubs mínimos, exercitando `Environment_GetPixelDepth` e a expressão de coordenadas de glow, incluindo os casos fp32 que arredondam para 320/240 (`w=nextafterf(1,0)`), e verificar a injeção do clamp.
- **Veredito:** **Código correto; teste a reforçar (baixa severidade).**

### R2-09 — Trilha de cobertura contraditória e erro bobo em `native-texture-key.c`

- **Severidade:** Baixa (auditoria/teste).
- **Arquivos/linhas:** `reports/phase3_coverage.csv:8,36,37,42,183,194,196,197` e `reports/phase3_coverage.json` (FID-05/EQ-03/R2-007 como `BLOCKED_EXTERNAL/PENDENTE`; R2-035/036/R2-041 como `PREEXISTING/NEEDS_HARDWARE/PENDENTE`; FID-16/EQ-02 como `NEEDS_HARDWARE/PREEXISTING` e "E/F pendentes"); versus `reports/SHADER_OPTIMIZATION_REPORT.md`, `reports/FID16_STATUS.md`, `reports/FIDELITY_REPORT.md` que descrevem R2-035/036/041 e E/F FID-16 como implementados e testados; `tests/native-texture-key.c:74` (`c[1] != 0x00 || c[1] != 0x00` duplicado, sem checar o outro `c[1]`/`c[0]` que pretendia; o loop exaustivo posterior cobre, mas a linha é enganosa).
- **Evidência:** o relatório de shader afirma "R2-041 ... detecta ...", FID16_STATUS afirma E/F concluídos, mas a planilha/JSON de cobertura (fonte do gate de rastreamento) continua dizendo não ativado/pendente; a cobertura de FID-05 diz bloqueado por pin enquanto FIDELITY_REPORT afirma "decisão: manter replicação". Fica impossível saber pelo tracker qual estado vale sem cruzar quatro documentos.
- **Correção/teste:** atualizar `phase3_coverage.*` com status/evidência reais (separar "implementado opt-in host" de "promovido hardware"), corrigir a condição duplicada em `native-texture-key.c` e adicionar um teste de consistência que compare status de relatórios e cobertura para os IDs principais.
- **Veredito:** **Baixa; corrigir trilha.**

### R2-10 — `shader_exact_gl_fixture` não atribui `tex1=1`; o caso de dois samplers não testa a unidade 1

- **Severidade:** Baixa (teste).
- **Arquivos/linhas:** `tests/shader_exact_gl_fixture.c:48,50-53,148-177`.
- **Evidência:** `unames[16]` termina em `...,"decal_depth","tex0"` e não tem `"tex1"`; em `setup_prog`, só `u[15]` (`tex0`) recebe `glUniform1i(...,0)`. O uniforme `tex1` nunca é setado, e em GLES o valor inicial de um sampler uniforme é 0, ou seja, `tex1` amostra a unidade 0 (textura 0), não a unidade 1. Em `B_point` (flags `00da0019`, dois samplers), o fixture faz `upload_tex(1,...imgs[1],wrap1,wrap0)` mas o shader lê `tex1` da unidade 0; o teste compara base vs point com o **mesmo** erro, então ainda valida a igualdade das fórmulas sobre os dados da unidade 0, mas não valida filtro/wrap/conteúdo da unidade 1 nem o `tex1` real. O `gles_fixture` cobre dois tile samplers via API completo, mas o fixture específico do perfil exato não.
- **Correção/teste:** incluir `"tex1"` em `unames` (aumentar array para 17), localizar e fazer `glUniform1i(u_tex1,1)`; adicionar caso com texturas de conteúdo/wrap diferentes e, se possível, verificar que ambos os samplers são realmente lidos (ex.: canal/alpha que diferem).
- **Veredito:** **Fixture a corrigir; código do emissor não afetado.**

---

## 2. Pontos que conferi e não geraram achado

- **Point clamp (R2-035):** condição correta (`byte_tex && CC9 && TEX declarado`), e para todo `b∈0..255` `floor((b/255)*255+0.5)=b` em fp32; `clamp` de valor em `[0,1]` é identidade; fallback preservado para legado/CC8/sem TEX/`BYTE_TEXTURES=0`/`CC9_SPECIALIZE=0`. Testes default/off e paridade de fonte passam. A premissa `[0,1]` é a única sensível a NaN/Inf (R2-03).
- **Final clamp CC9 (R2-036):** `cc9_abd`/`cc9_c` têm imagens `[-128,383]`/`[-256,255]` corretas; `cc9_inside` usa esses intervalos; `cc9_cycle_range` faz diferença de intervalos + 4 cantos de produto + `cc9_floor_product` monotônico (testei implementação contra `floor((n+128)/256)` para negativos); `cc9_product_elided` (`A==B` ou `C=range 0`) é exato no domínio finito; `a==b`/`C==CCS_1` emissões `ds`/`(bs-as)+ds` conferem com `cc9_eq` (inclusive `CCS_1=256` em A/B/D e `-256` em C via `cc9_c(256)=-256`). `cc9_final_byte_safe` exige ambas as lanes em `[0,255]` e mantém clamp caso contrário (ex.: `KEY_A`). Simulação independente de 300.000 chaves: 0 divergências e 0 casos `safe` fora de faixa. A única ressalva é o domínio não finito (R2-03) e o oráculo circular do teste (R2-04).
- **Filtro 3-tap/mid/strip e bounds:** para `f.x,f.y∈0..31`, pesos são não negativos e `w.x+w.y≤32` (`upper` usa `32-f.y,32-f.x` com `f.x+f.y≥32`), logo `c+floor((w.x*(x-c)+w.y*(y-c)+16)/32)` é convexo arredondado em `[0,255]`; `mid` `floor((z+x+y+c+2)*0.25)` também fica em `[0,255]` e coincide com média round-half-up; `strip` (1×N/N×1) reduz exatamente ao mesmo interpolado 1D e ao mesmo resultado em `f=16` (inclusive o caso mid, pois os taps duplicam extremos); todas as multiplicações/somas (`≤255*32+16=8176`) são inteiras exatas em fp32. `effective_filter` escolhe eixo 2/3 corretamente para strip e prioriza 1×1/constante. O limite de UV REPEAT gigante (>~2^24/sz) já é documentado e fora do contrato.
- **Constante/ULP:** detecção pós-decode em RGBA8 (4 canais), recompute em todo upload, `TexSubImage2D` full-rect, rename pinado no pool e geração antiga preservada; falha de `check` não publica `w/h/constant`; `constant` entra no snapshot pinado e em `b->tex` (merge compara id/w/h/filter/wrap; constante é derivada da mesma geração). A exclusão de legado normalizado por 1 ULP (`b/255` vs `b*(1/255)`) é justificada e confere com a Fase 2; o caminho CC9 byte é exato em bytes. O único gap é teste fim-a-fim (R2-05).
- **Dither/fog/alpha/combiner:** constantes `magic/bayer` empacotadas em 3 bits conferem exatamente com os arrays (verificado por decodificação); `q=min((v>>3)+((v&7)>t),31)` e expansão `(q<<3)|(q>>2)` mantêm `q=31→255` e `q=0→0`; coordenadas canônicas `p.y=239-y` e `rdp_width` escalam corretamente para 480/640/1024 (4:3); geometria do dither igual entre base/exact. Alpha threshold usa a equivalência exata `byte < ref` vs `byte/255 < (ref-0.5)/255`; coverage32 `31.5` equivalente a byte `≤31`; `first_alpha` do ciclo 0 reconstrói o wrap `cc9_abd` antes do clamp; `alpha_ref`/`rgds_effective_alpha_ref` mantém limiar; `byte_color`/`byte_alpha` escalam RGB/A uma única vez e preservam os testes/dithers. Fog RDP5 byte usa `fa∈0..31`, somas `≤8160` exatas e `floor/32`; peso `fog.a` via `c[3]>>3` ou `floor(bs.a/8)`. Nada disso mudou de forma suspeita em Fase III; os testes `gles_fixture` existentes passam no perfil OFF e o relatório registra PASS com perfil ON.
- **CC9 `late_tex_mask`/early cycle0:** `cc9_lane_sources` espelha `cc9_fast_expr` (incluindo elisão `A==B`/`C=[0,0]` e canal de `CCS_COMBA`), `first` cobre apenas o ciclo 0 alpha e `later` cobre rgb/cycle1; a elegibilidade exige LOD explícito, CC9, `ALPHA_CYCLE0`, threshold e ausência de pattern/COPY, então não move derivadas através de `discard`; a ordem emitida (`bs`, `first_alpha/discard`, amostras tardias, cycles) é coerente.
- **FID-16 E:** `gPauseBgFrameBuffer[240][320]` = 153.600 B, `ALIGNED(64)`, separado de `gZBuffer` (endereços/teste de sobreposição passam); `PreRender_SetValues(..., gZBuffer)` só grava `zbuf`, não `fbufSave`; `z_play` atribui `fbufSave` e `gTransitionTile.zBuffer` ao novo buffer; o caminho JPEG nativo é interposto por `port/native_room.c` (`PortJpeg_DecodeRoomImageInPlace`) e não usa `gZBuffer`; o branch `__3DS__` continua em `PortZBuf_Read`.
- **ABI/estruturas:** `struct Tex` cresce com `uint8_t constant` e `struct ReplayBatch` acompanha; todos os consumidores compilam juntos e os serializadores/testes usam campos explícitos (`golden`, `fuzz`), não `memcmp` bruto; `RgdsRenderStats`/ABI pública não recebeu campos (contadores ficaram em `RgdsTextureResources`); `gPauseBgFrameBuffer` foi adicionado tanto em `donor/include/buffers.h` quanto em `port/abi/buffers.h`; `native_workspace.py verify` PASS (`d39a497…`), SHA-256 de `native-base.diff` `18a0fa…` confere. Nenhum overflow de `size_t`/`uint16` nos caminhos `w,h≤4096`.
- **Alegações de equivalência:** em geral os relatórios qualificam D1-domain/D2 host, D3 estático e D5 compilador corretamente e negam Mali/FPS. As exceções de rótulo estão em R2-01 (D1/hardware FID-05), R2-02 (D1 de FID-16 OOB) e R2-03 (NaN "mesmo comportamento"); BIFROST é explicitamente proxy D3/D5/D6-host, sem promessa de ciclo real.

---

## 3. Parecer final

**CONDICIONADO (aprovado com ressalvas).**

O código novo de R2-035/R2-036/R2-041 é matematicamente sólido no domínio finito declarado (bytes/RGBA8/highp), e as fixtures/paridade de fonte passam; não encontrei contraexemplo numérico no domínio provado (0 falhas em 300.000 chaves modeladas; 16 chaves aleatórias em GL llvmpipe com 0 diff; FID-05/FID-16 PASS). Porém:

1. **FID-05 não pode ser declarado resolvido** (R2-01): falta pin externo com licença; a escolha de replicação contradiz `SCALE_5_8` usado em RGBA16/fill (1 LSB em 15/32 níveis), e o fixture de colisão continua com tolerância ±3 que mascara a diferença.
2. **FID-16(F) é correção de safety, não equivalência N64 para OOB** (R2-02); o relatório deve separar o domínio válido e registrar o contractdelta; o fixture deve exercitar os call sites/índice `^3`.
3. **NaN/Inf/`cw=0` não é coberto para chaves texturizadas/AFFINE** (R2-03); o comentário "same pre-existing behavior" é falso como prova e o teste só cobre uma chave sem textura no llvmpipe (tentei a chave `A_point` com `nan=1`: crash SIGSEGV no driver llvmpipe, mostrando que o caminho não é exercitado).
4. **Configuração de perfis contradiz os relatórios** (R2-06): `RGDS_P3_TEXTURE_CONST` é inerte; `Reference`/`Optimized`/`KMS` ativam também a textura constante via `SHADER_EXACT=1`, e `Experimental GLES` desliga tudo; `rgds_settings_effective()` reporta `effects_exact` invertido em relação ao renderer.
5. **Evidência/testes/relatórios secundários** (R2-04/05/07/08/09/10) precisam de correções antes de fechar: oráculo intervalar independente, teste GLES/replay da textura constante, texto do BIFROST, fixture FID-16, sincronização da cobertura e `tex1=1` no fixture GL.

**Riscos remanescentes:** comportamento não finito em geometria degenerada `w=0` em Mali não medido; divergência visual de 1 LSB entre texturas CI e RGBA16/fill (HUD/fontes/cartas/menus); ativação implícita de otimização em perfil recomendado por causa da flag `RGDS_P3_SHADER_EXACT=1`; OOB/clamp altera leituras de sol/glow fora da tela em relação ao N64 (intencional, mas documentar); e prevalência real de texturas constantes/chaves com clamp removível continua desconhecida (sem ROM/cenas). Nada aqui autoriza equivalência física Panfrost/Mali nem FPS.

*Arquivos temporários desta revisão ficaram em `/tmp/opencode/r2`; nenhuma fonte foi alterada.*
