# SHADER_OPTIMIZATION_REPORT — Fase III (Shaders Exatos)

Data: 2026-12-25 · Branch local `p3/shaders` · base `187bb92` · worktree `/home/luiz/dev/oot-rgds-phase3/work/wt-shaders`.

**Escopo e evidência:** tudo aqui é host/offline (**C2/C3**, equivalência **D1-domain/D2 host/D3 estático/D5 compilador**).
Não há execução em Mali-G52, contadores físicos, tempo de frame ou FPS. O harness Bifrost é o compilador real
Mesa 25.0.7 offline (`gpu_id=0x7402`), mas não executa `st_nir_lower_wpos_ytransform` nem
`panfrost_nir_lower_res_indices` e não mede hardware; todos os números de ISA são proxies estáticos (ver `BIFROST_ISA_COMPARISON.md`).

## 1. Decisões de implementação (flags experimentais, default OFF)

Perfil único: variável de ambiente `RGDS_P3_SHADER_EXACT=1`, lida **uma vez** em `rgds_gles_open` antes de criar
qualquer shader/programa. Sem a variável (ou com valor diferente de `1`), o caminho é a referência: fonte byte-idêntica
ao baseline, `filter` original preservado e nenhum scan de constância. Fixo por lifetime do contexto; não faz parte da
chave de 96 bits (o pool é por contexto) e não altera `rgds_shader_late_tex_mask`.

| Item | Flag interno | Default | Premissa exata | Fallback |
|---|---|---|---|---|
| R2-035 point clamp | `RGDS_SHADER_EXACT_POINT_CLAMP` (bit 0) | OFF | `sample_n64_byte` point em caminho CC9 byte (`RGDS_P2_CC9_SPECIALIZE && RGDS_P2_BYTE_TEXTURES`) e sampler declarado (`TEX0/TEX1`); uploads sempre `GL_RGBA8` normalizado e tile samplers `NEAREST`/`textureLod(...,0)` → `floor(x*255+0.5)` sem `clamp` é exato para bytes 0..255 | mantém `clamp(fetch,0,1)` em OFF, sem TEX declarado, legado normalizado e CC8 |
| R2-036 final clamp CC9 | `RGDS_SHADER_EXACT_FINAL_CLAMP` (bit 1) | OFF | `cc9_final_byte_safe(prev)`: **ambas** as lanes RGB e A com `cc9_inside(...,0)` e `lo>=0 && hi<=255` após os 2 ciclos, sob `RGDS_P2_CC9_SPECIALIZE`; operandos byte-domain finitos | mantém `combined=clamp(vec4(...),0.0,255.0)` para qualquer lane fora de [0,255], não-CC9 ou especialização OFF |
| R2-041 textura constante | `textures.constant_bypass_enabled` + `struct Tex.constant` | OFF | detecta após decode/upload (RGBA8 CPU) se **todos** os texels (4 canais) são idênticos; força `filter=0` apenas no caminho CC9 byte com filtro ativo; prova de invariância da Fase 2 (256 valores × 1024 frações × mid/no-mid) e differential host com texturas constantes | OFF não escaneia nem altera filtro; legado normalizado (3-tap) mantém filtro; mutação/re-upload/TexSubImage2D/rename recalculam |

### R2-035 — remoção do clamp `[0,1]` no point sampler
- `sample_n64_byte` passa a emitir `floor(fetch_n64(t,uv)*255.0+0.5)` somente quando o perfil point está ativo **e** o shader é CC9 byte com sampler declarado. A função `sample_n64_filtered_bytes`, strip, mid e o caminho legado `sample_n64` não foram alterados.
- Premissa explícita: todos os uploads de material são `GL_RGBA8` normalizado (`rgds_textures_upload`), todos os 9 samplers são `NEAREST` sem mip e `fetch_n64` usa `textureLod(...,0.0)` (`RGDS_P2_EXPLICIT_LOD`); `textureLod` devolve `byte/255 ∈ [0,1]` finito, portanto o clamp `[0,1]` é identidade. Se o formato/filtro mudar no futuro, o perfil deve permanecer OFF e o fallback com clamp continua disponível.
- Nenhuma mudança de operando de textura/wrap ou de taps; o ganho é 1 `FClamp`/ALU de conversão por fetch point, pequeno (ver ISA).

### R2-036 — remoção do clamp final CC9 por prova intervalar das duas lanes
- Novo helper em `rgds_cc9_analysis.h`: `cc9_range_in_byte()` (`lo>=0 && hi<=255`) e `cc9_final_byte_safe(prev[2])` exigindo `cc9_inside(prev[i],0)` **nas duas** lanes RGB e alpha. `cc9_fast_cycles` só omite o `clamp(vec4(expr_rgb,expr_alpha),0.0,255.0)` quando o bit final está ativo, `RGDS_P2_CC9_SPECIALIZE` está compilado e o helper retorna verdadeiro; nesse caso emite `combined=vec4(combined.rgb,combined.a)` seguido do sufixo de escala idêntico (byte color/alpha flags).
- **Mutação/fora de faixa:** chaves com qualquer lane fora de [0,255] (ex.: `e000e00010002000-000a0008`) mantêm exatamente o clamp; `-DRGDS_P2_CC9_SPECIALIZE=0` torna o bit inerte; o teste host enumera 2.048 chaves sintéticas com perfis variados e compara com o oráculo intervalar (removidos e mantidos ambos >0).
- **NaN/w=0:** a prova cobre somente o domínio finito de bytes (uniformes `uint8`, `bs` byte arredondado/clampado, texturas RGBA8). `shade=colw/cw` e `uv=tcw/cw` com `cw=0` podem gerar NaN/Inf, fora do domínio; o comportamento de `clamp(NaN)` já é indefinido em GLSL/SPIR-V. O fixture GL usa um VS de teste com `cw=0/colw=0/tcw=0` numa chave final-safe que depende de `shade`; no llvmpipe host o resultado foi **byte-idêntico** OFF vs ON (4 trials, 1.228.800 bytes, 0 diff), mas isso é **D2 host apenas**, não prova Mali. Quem mutar uniformes CC9 para fora de [0,255] viola a premissa do emissor e deve manter o perfil OFF (ou o clamp continuará presente só nas chaves não-provadas).

### R2-041 — detector de textura constante e bypass CPU exato
- `rgds_textures_upload` escaneia o buffer RGBA8 já decodificado/fornecido no upload (comparação dos 4 bytes de cada texel com o primeiro, O(bytes), somente com perfil ativo; cache hit/replay não paga). O flag `constant` vive em `struct Tex`, portanto é copiado no snapshot pinado da geração (`rgds_textures_pin`); o merge de batches compara id/w/h/filter/wrap, e a mutação de conteúdo gera nova id (rename pinado) ou recomputa o slot antes do próximo record.
- **Invalidação:** o flag é recalculado em **todo** upload, inclusive `TexSubImage2D` de mesmo tamanho, rename pinado (nova geração) e publicação vinda de TMEM/decode (que chega pelo mesmo upload). Upload GL falho não publica `w/h/constant`. O snapshot antigo mantém a constância antiga; a geração nova recebe o valor novo.
- Bypass: `rgds_texture_constant_filter_bypass()` só força `filter=0` para shader CC9 byte com `TEX0/TEX1` declarado, `filter!=0`, perfil ativo e `t->constant`. O caminho 1×1 existente continua tendo prioridade e contadores próprios; strip/3-tap/mid não são alterados para texturas não-constantes. Shaders legados normalizados são excluídos (evita diferença de 1 ULP entre `b/255` e `b*(1/255)`).
- Contadores internos: `constant_uploads` e `constant_filter_bypasses` em `RgdsTextureResources` (não foram adicionados ao ABI/telemetria `RgdsRenderStats`). **Prevalência real de cenas não foi medida** (sem ROM/cenas); o custo de detecção é baixo mas só com a flag ativa.

### Não implementado como default (decisões explícitas)
- `RGBA8UI`/`usampler2D` (R2-037): não trocado; perderia AFBC onde aplicável, conflita com texturas compartilhadas e legados normalizados (1 ULP em 126/256 bytes); fica opt-in P3 condicionado a dual-format/A-B físico.
- Bilinear/bicubic/VOP2 (R2-TEX2-01), `mediump`/FP16, `BLEND-03` alpha final identidade: rejeitados como no contrato de fidelidade; nenhum foi ativado. Filtro N64 3-tap + mid e `RGDS_P2_FILTER_BOUNDS` preservados intactos.
- Especialização compile-time de filtro (R2-038) e `STRIP` off (R2-039): não implementadas; exigem chave/identidade de filtro e censo/A-B.

## 2. Arquivos alterados/adicionados
- `port/rgds_cc9_analysis.h` — helper `cc9_range_in_byte`/`cc9_final_byte_safe`.
- `port/rgds_shader_source.h`/`.c` — API `_ex` com máscara de perfil, corpo point exato/fallback, clamp final condicional.
- `port/rgds_texture_resources.h`/`.c` — campo `Tex.constant`, detecção gated, campos de contadores e predicado de bypass.
- `port/gfx_rgds_gles.c` — leitura única de `RGDS_P3_SHADER_EXACT`, uso do perfil no `new_shader`, bypass no `effective_filter` (partes shader/textura).
- `tests/shader_exact_fixture.c`, `tests/shader_exact_gen.c`, `tests/shader_exact_gl_fixture.c`, `tests/texture_constant_fixture.c`, `tools/phase3/test_shaders.py`, `tools/phase3/shader_isa.py`.
- `reports/SHADER_OPTIMIZATION_REPORT.md`, `reports/BIFROST_ISA_COMPARISON.md` (gerados com dados reais).

## 3. Testes e resultados brutos (host)
```text
+ /usr/bin/python3 tests/shader_source_parity.py
Shader source parity: optimized
PASS: vertex source, 4096 full fragments, 512 bounded-buffer cases and late-sample masks byte-identical (4111 successful emissions)
Shader source parity: reference
PASS: vertex source, 4096 full fragments, 512 bounded-buffer cases and late-sample masks byte-identical (4111 successful emissions)
+ cc -std=c11 -O2 -Wall -Wextra -Werror -Icontracts -Iport -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c tests/shader_exact_fixture.c -o /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_default
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_default
PASS: exact shader profiles (point=1 final=1) and reference byte identity
+ cc -std=c11 -O2 -Wall -Wextra -Werror -Icontracts -Iport -DRGDS_P2_BYTE_TEXTURES=0 -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c tests/shader_exact_fixture.c -o /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_byte-textures-off
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_byte-textures-off
PASS: exact shader profiles (point=0 final=1) and reference byte identity
+ cc -std=c11 -O2 -Wall -Wextra -Werror -Icontracts -Iport -DRGDS_P2_CC9_SPECIALIZE=0 -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c tests/shader_exact_fixture.c -o /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_cc9-specialize-off
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_cc9-specialize-off
PASS: exact shader profiles (point=0 final=0) and reference byte identity
+ cc -std=c11 -O2 -Wall -Wextra -Werror -Icontracts -Iport -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_texture_resources.c tests/texture_constant_fixture.c -o /tmp/rgds-p3-shaders-pqgblzyk/texture_constant_fixture
+ /tmp/rgds-p3-shaders-pqgblzyk/texture_constant_fixture
PASS: constant texture detection, mutation/subimage/rename identity, opt-in gating and CC9-byte-only filter bypass
+ cc -std=c11 -O2 -Wall -Wextra -Werror -Icontracts -Iport -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_texture_resources.c tests/texture_resources_fixture.c -o /tmp/rgds-p3-shaders-pqgblzyk/texture_resources_fixture
+ /tmp/rgds-p3-shaders-pqgblzyk/texture_resources_fixture
PASS: texture generation ownership, immutable snapshots, upload failure, retirement, opt-in reuse and teardown
+ cc -std=c11 -O2 -Wall -Wextra -Werror -Icontracts -Iport -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c tests/shader_exact_gen.c -o /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00010002000 000a0008 0 /tmp/rgds-p3-shaders-pqgblzyk/A_point_base.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/A_point_base.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00010002000 000a0008 1 /tmp/rgds-p3-shaders-pqgblzyk/A_point_point.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/A_point_point.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00010002000 000a0008 3 /tmp/rgds-p3-shaders-pqgblzyk/A_point_all.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/A_point_all.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00010002000 000a0008 2 /tmp/rgds-p3-shaders-pqgblzyk/A_clamp_kept_final.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/A_clamp_kept_final.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00080002b23 00da0019 0 /tmp/rgds-p3-shaders-pqgblzyk/B_point_base.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/B_point_base.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00080002b23 00da0019 1 /tmp/rgds-p3-shaders-pqgblzyk/B_point_point.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/B_point_point.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00080008000 00120001 0 /tmp/rgds-p3-shaders-pqgblzyk/final_80008000_base.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/final_80008000_base.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00080008000 00120001 2 /tmp/rgds-p3-shaders-pqgblzyk/final_80008000_final.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/final_80008000_final.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00008020802 00d20209 0 /tmp/rgds-p3-shaders-pqgblzyk/final_08020802_base.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/final_08020802_base.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen e000e00008020802 00d20209 2 /tmp/rgds-p3-shaders-pqgblzyk/final_08020802_final.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/final_08020802_final.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen 6066606660666066 00120001 0 /tmp/rgds-p3-shaders-pqgblzyk/shade_final_base.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/shade_final_base.frag
+ /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gen 6066606660666066 00120001 2 /tmp/rgds-p3-shaders-pqgblzyk/shade_final_final.frag
+ /usr/bin/glslangValidator -S frag /tmp/rgds-p3-shaders-pqgblzyk/shade_final_final.frag
+ cc -std=c11 -O2 -Wall -Wextra -Werror tests/shader_exact_gl_fixture.c -lEGL -lGLESv2 -o /tmp/rgds-p3-shaders-pqgblzyk/shader_exact_gl_fixture
GL diff: trials=6 nan=0 mismatch_trials=0 diff_bytes=0/1843200 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
GL diff: trials=4 nan=0 mismatch_trials=0 diff_bytes=0/1228800 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
GL diff: trials=4 nan=0 mismatch_trials=0 diff_bytes=0/1228800 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
GL diff: trials=6 nan=0 mismatch_trials=0 diff_bytes=0/1843200 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
GL diff: trials=4 nan=0 mismatch_trials=0 diff_bytes=0/1228800 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
GL diff: trials=4 nan=0 mismatch_trials=0 diff_bytes=0/1228800 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
GL diff: trials=4 nan=1 mismatch_trials=0 diff_bytes=0/1228800 glerr=0x0 renderer=llvmpipe (LLVM 23.1.7, 256 bits)
PASS: P3 exact shader source/fixture/GLSL/llvmpipe differential gate
```

Cobertura adicional (execução local neste worktree em 2026-12-25): `make -j4 test` PASS (rc=0, baseline OFF verde); `RGDS_P3_SHADER_EXACT=1 python3 tests/run_gles.py build/gles_fixture.so` PASS (rc=0, inclusive todos os testes de pixel/CC9/filtro existentes com o perfil ligado). `tests/shader_source_parity.py` também cobre o modo referência.

## 4. Dados resumidos de fonte/SPIR-V/Bifrost (detalhes no relatório de ISA)
- Fonte baseline == dump-donor: 34/34; fonte point == transformação Fase 2: 13/34 (as 21 diferenças são somente helper morto/caminho legado; SPIR-V confere com Fase 2: 34/34); fonte final == Fase 2: 34/34; `all_combined` da Fase 2 inclui higiene extra e `scalarize_shade`, por isso fonte difere de nosso perfil puro; SPIR-V confere em 32/34 (divergências: e000800010000000-02020002, e000e00010006000-00020080).
- **baseline**: fonte total 90108 B; SPIR-V `%main` soma 3280.00 (média 96.47), ops imagem 171.00; Bifrost FS soma inst 3594.00 (média 105.71), clauses soma 457.00, QW soma 2282.00, bin soma 36512.00 B, push soma 126.00; 0 spills/fills, 32 regs em todos os arquivos compilados (harness offline).
- **point**: fonte total 89913 B; SPIR-V `%main` soma 3265.00 (média 96.03), ops imagem 171.00; Bifrost FS soma inst 3554.00 (média 104.53), clauses soma 453.00, QW soma 2257.00, bin soma 36112.00 B, push soma 126.00; 0 spills/fills, 32 regs em todos os arquivos compilados (harness offline).
- **final**: fonte total 89938 B; SPIR-V `%main` soma 3270.00 (média 96.18), ops imagem 171.00; Bifrost FS soma inst 3522.00 (média 103.59), clauses soma 453.00, QW soma 2254.00, bin soma 36064.00 B, push soma 126.00; 0 spills/fills, 32 regs em todos os arquivos compilados (harness offline).
- **all**: fonte total 89743 B; SPIR-V `%main` soma 3255.00 (média 95.74), ops imagem 171.00; Bifrost FS soma inst 3482.00 (média 102.41), clauses soma 449.00, QW soma 2229.00, bin soma 35664.00 B, push soma 126.00; 0 spills/fills, 32 regs em todos os arquivos compilados (harness offline).

## 5. Riscos e limitações
- **Não é Mali**: SPIR-V/glslang/llvmpipe e `SHADER-DB` do harness Panfrost offline não provam ciclos, ocupação, cache, AFBC, early-z ou FPS. Nenhuma campanha física foi feita.
- Fixture sintético de 34 programas do doador; sem censo de cenas reais, sem contagem de prevalência real de chaves com clamps removíveis ou texturas constantes.
- `RGDS_P3_SHADER_EXACT` é por contexto e não entra na chave de 96 bits; não trocar o perfil no meio de um contexto/pool. Compilação Mesa disk cache diferencia por hash do GLSL fonte; reatribuir cache entre builds exigiria fingerprint de build (não é feito aqui).
- O teste NaN/w=0 é apenas host llvmpipe; `clamp(NaN)` é indefinido em GLSL/SPIR-V e o domínio provado exclui NaN/Inf. Operandos de uniforme fora do byte-domain são mutação inválida; o fallback mantém clamp nas chaves não-provadas.
- Detecção de textura constante pressupõe upload completo do buffer decodificado; qualquer futura atualização parcial real (fora do `TexSubImage2D` full-rect atual) ou cache/alias de conteúdo precisa chamar o recálculo explicitamente. Não altera filtro N64 3-tap/mid para texturas não-constantes.
- Harness Bifrost não cobre `wpos_ytransform`/`res_indices`; `res_indices` é no-op em arch<9, `wpos_ytransform` pode alterar algumas instruções de `gl_FragCoord` (dither/pattern/DEC).

