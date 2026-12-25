# TEXTURE_OPTIMIZATION_REPORT — filtragem, identidade e shaders exatos

Data: 2026-12-25 · base `187bb92` · dados de código e testes da Fase III local; pesquisa matemática reutilizada da Fase 2. Sem ROM/cena protegida e sem aparelho.

## Resultado

O caminho de fidelidade permanece RGBA8 normalizado, sampler NEAREST, LOD 0 e filtro N64 manual. A filtragem triangular de 3 taps usa fração quantizada a 5 bits; `mid` acrescenta quarto tap no centro exato, e 1×N/N×1 usa strip de 2 taps. Não é bilinear convencional: a Fase 2 observou 23,90% dos componentes divergentes em 2.000 UVs aleatórias (filtro triangular vs bilinear exato), diferença máxima 206; no exemplo de canto 128 vs 96. Substituir por GL_LINEAR/VOP2 é **C7/NO-GO** (`audit/TEXTURE_FILTERING_RESEARCH.md:102-149`).

Classes C1–C7 e D1–D7 seguem `audit/FIDELITY_CONTRACT.md:17-29`: C1 histórico, C2 código, C3 offline, C4 documentação, C5 inferência, C6 aparelho, C7 descartado; D1 prova em domínio finito, D2 diferencial parcial, D3 redução estática, D4 modelo, D5 compilador, D6 driver, D7 hardware. **D1 de domínio, D2 de host e D3/D5 não equivalem a D6/D7 nem FPS.**

## Implementado e testado

| Item | Implementação/condição | Evidência | Classificação e limite |
|---|---|---|---|
| R2-035 — clamp do point sampler | `RGDS_P3_SHADER_EXACT=1`; remove `clamp(fetch,0,1)` só em CC9 byte, sampler vivo, formato normalizado RGBA8 + NEAREST/LOD0. OFF preserva emissão de referência. | `port/rgds_shader_source.c`, `gfx_rgds_gles.c`; `tests/shader_exact_fixture.c`, `tests/shader_exact_gl_fixture.c`; fonte baseline/paridade + llvmpipe. Bifrost fixture 34 shaders: soma FS inst 3594→3554 (−40), clauses 457→453, QW 2282→2257, bin 36512→36112 B; spills/fills 0, regs 32. | D1 sob premissa RGBA8/NEAREST; D2 host, D3/D5. ganho físico/driver C6/D6/D7 não medidos. `reports/SHADER_OPTIMIZATION_REPORT.md:19,23-27,52-67`; `reports/BIFROST_ISA_COMPARISON.md:14-24` |
| R2-036 — clamp final CC9 | Mesmo gate; omite clamp somente se **RGB e alpha** provados em [0,255]. Out-of-range/CC8/specialization OFF retêm clamp. | Oráculo intervalar em `port/rgds_cc9_analysis.h`; fixture percorre 2.048 chaves e testa ambos: fora da faixa mantém clamp. GLES llvmpipe diffs 0 nas amostras declaradas. Bifrost: inst 3594→3522 (−72), clauses 457→453, QW 2282→2254, bin 36512→36064 B. | D1 finito/byte-domain + D2 host parcial, D3/D5. NaN/Inf/w=0 fora do domínio provado; llvmpipe não prova Mali. |
| R2-041 — textura constante | `RGDS_P3_TEXTURE_CONST=1`; detecta conteúdo RGBA8 constante no upload, marca `Tex`/geração pinada, força filtro point apenas no caminho CC9 byte elegível. Default OFF. Reupload, subimage e rename recalculam constância. | `port/rgds_texture_resources.*`, `gfx_rgds_gles.c`; `tests/texture_constant_fixture.c` cobre mutação, subimage, rename, gating e bypass CC9; `tests/shader_exact*` cobre shader/paridade. | D1 da invariância de constante (Fase 2: 256 valores × 1024 frações × mid/no-mid sem violação), D2 host; trabalho estrutural 3/4 taps→1 em cada caso elegível. Frequência real de texturas constantes C6 **não medida**; não estimar ganho global. |
| FID-05 — CI5→8 | Escolhida expansão bit-replication `(v<<3)|(v>>2)` no donor experimental; mantém alpha do bit e IA16. Collision oracle alinhado. | `reports/FIDELITY_REPORT.md:44-71`; `tests/phase3_fid05_fixture.py` enumera CI e todos 65.536 códigos RGBA16/IA16. | C3/D1 em algoritmo/fixture, mas escolha visual requer referência independente licenciada; sem cena física/pin externo, não afirmar fidelidade visual final. `FIDELITY_REPORT.md:53-60,115-120` |

**Não somar** os deltas ISA point/final/all: `all` é compilação combinada e as mudanças atuam em subconjuntos/chaves que podem se sobrepor. A agregação do perfil `all` é −112 instruções, −8 clauses, −848 B no fixture, não “−40−72+−112”. Não converter instruções em tempo ou FPS (`BIFROST_ISA_COMPARISON.md:21-24,64-68`).

## Filtragem e decisões negativas/condicionais

- **R2-035 / R2-036:** transformações de clamp são implementadas atrás de flag, sem alterar precisão, ordem, filtro ou cache identity de programa. A identidade de 96 bits permanece original pois o perfil é fixado uma vez por contexto e pool é por contexto (`SHADER_OPTIMIZATION_REPORT.md:12-21,28-31`).
- **R2-041:** escaneamento O(bytes) acontece só em upload com flag ligada; cache hit/replay não faz scan. Bypass aplica apenas a CC9 byte; caminho legado é excluído devido diferença potencial de 1 ULP entre conversões `b/255` e `b*(1/255)`. Contadores internos existem, mas não há censo de cena/prevalência (`SHADER_OPTIMIZATION_REPORT.md:33-37,124`).
- **R2-038 (filtro compile-time):** não implementado. Filtro não está na chave atual de 96 bits e há custo de variantes/compilação síncrona; branch uniforme já escolhe só um caminho. Habilitar sem ampliar/validar identidade poderia reutilizar shader errado (`audit/EXACT_SHADER_RESEARCH.md:214-234,279-286`).
- **`GL_RGBA8UI`/`usampler2D`:** não promovido nem integrado como default. No experimento da Fase 2, SPIR-V `%main` somado −209 em 16 shaders, com 0 diff llvmpipe em 2.457.600 bytes. É evidência host; fetches não caem, legado compartilhado tem diferenças de 1 ULP em 126/256 bytes para `/255` vs `*1/255`, e formato UINT não está na lista AFBC Panfrost. Dual-format e A/B com driver são pré-requisitos, não fatos consumados (`audit/TEXTURE_FILTERING_RESEARCH.md:191-226`; `EXACT_SHADER_RESEARCH.md:236-277`).
- **Bounds/clamps já existentes:** `RGDS_P2_FILTER_BOUNDS=1` é prova de convexidade e permanece; não reivindicar como ganho novo. Testes Fase 2 enumeraram pesos 5-bit/domínio byte sem violação (`audit/TEXTURE_FILTERING_RESEARCH.md:182-185,288-292`).
- **`mediump`/FP16, bilinear/bicubic, VOP2 scaling, mipmaps, LUT de peso/paleta, pré-filtragem, dual-UV, fetch skip condicional e scalarização genérica:** rejeitados ou sem mecanismo/evidência suficiente. `uv_batches=0` nos quatro logs históricos; UV igual isoladamente também não prova equivalência (`audit/TEXTURE_FILTERING_RESEARCH.md:228-270,317-348`; `audit/EXACT_SHADER_RESEARCH.md:296-323`).
- **`glTexStorage2D`, mipmaps, GL_LINEAR e alteração de formato:** não adotados; uso atual é `TexImage2D`/`TexSubImage2D`, sem mip chain; qualquer variação requer nova prova de formato/cache/consumidores (`audit/TEXTURE_FILTERING_RESEARCH.md:27-44`).

## Frequência, FID-05 e lacunas

A constância de uma textura não pode ser inferida do tamanho pequeno, taxa de cache hit ou logs de upload: prevalência de conteúdo constante é **não medida**. Texture cache com 95–99% hit é um dado histórico de cache e não mede oportunidade de bypass de sampling (`audit/TEXTURE_FILTERING_RESEARCH.md:92-99,174-181,251-270`). FID-05 eliminou inconsistência de fórmula nos arquivos de teste/port desta branch, mas ainda falta pin externo adequado para declarar que a escolha bit-replication é oráculo visual incontestável (`reports/FIDELITY_REPORT.md:44-71,113-123`).

## Testes, rollback e estado físico

O relatório de shader registra parity 4.096 keys + 512 buffers curtos, fixtures exatos C/UBSan, GLSL validation e GLES llvmpipe com zero diffs nas tentativas enumeradas; `make test` e caminho `RGDS_P3_SHADER_EXACT=1` também passam no worktree da equipe shader (`reports/SHADER_OPTIMIZATION_REPORT.md:52-110`). Censo real de materiais/cenas, compilação/executação no Mali-G52, AFBC efetivo e ciclos não foram medidos. O harness Mesa Bifrost 25.0.7 é compilador offline real, mas omite lowering `wpos_ytransform`/`res_indices` e não executa hardware (`BIFROST_ISA_COMPARISON.md:4-10,60-68`).

Rollback: desligar `RGDS_P3_SHADER_EXACT` e `RGDS_P3_TEXTURE_CONST` (valores ausentes/≠`1` usam referência); reverter commits da frente `f859e5d`, `e7f7e22`, `3fb4f87` com `git revert` se necessário. Não tocar no checkout donor ou nas auditorias da Fase 2.

## Fontes

Fase 2: `audit/TEXTURE_FILTERING_RESEARCH.md:27-74,102-185,191-270,275-348`; `audit/EXACT_SHADER_RESEARCH.md:118-151,155-193,214-286,319-324`; contrato `audit/FIDELITY_CONTRACT.md:159-180,273-304,308-325`.

Fase III: `reports/SHADER_OPTIMIZATION_REPORT.md:10-42,52-70,110-125`; `reports/BIFROST_ISA_COMPARISON.md:14-24,49-68`; `reports/FIDELITY_REPORT.md:44-71,113-123`; tracker de contexto `IMPLEMENTATION_TRACKER.md` (IDs R2-035/036/038/041, FID-05). O tracker deste snapshot é anterior à incorporação final de algumas frentes e deve ser lido junto aos commits e relatórios, não como prova isolada de status.
