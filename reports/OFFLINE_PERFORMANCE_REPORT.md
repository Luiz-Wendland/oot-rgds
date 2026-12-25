# OFFLINE_PERFORMANCE_REPORT — comparação sem alegações de FPS

Data: 2026-12-25 · comparações offline/históricas para a Fase III. Não houve conexão de rede, SSH, execução em RG DS Plus ou coleta de benchmark físico neste trabalho.

## Legenda e regra de leitura

C1 histórico válido; C2 inspeção de código; C3 compilação/teste offline; C4 documentação; C5 inferência/modelo; C6 requer hardware; C7 refutado. D1 equivalência matemática, D2 diferencial parcial byte-a-byte, D3 redução estática, D4 custo modelado, D5 propriedade do compilador, D6 do driver, D7 do hardware. **Nenhuma redução estática/modelada é FPS. `host_swap_hz` não é scanout físico.**

## Matriz antes/depois — números disponíveis

| Métrica | Baseline | Candidato/variante | Delta | Natureza / leitura correta |
|---|---:|---:|---:|---|
| `runtime.fixed` ROM-free, ARM64 | 58.349.312 B, SHA-256 `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b` | Experimental `work/player-integration-3`: 58.854.000 B, SHA-256 prefixo `5d56f2f9…` | +504.688 B, aproximadamente +0,865% | Tamanho de artefato offline; não é custo de frame. Baseline e ressalvas: `reports/BASELINE_REPORT.md:17-40,69-73`. Experimental: comparação de integração fornecida para esta entrega; o artefato/relatório completo de build experimental não está neste worktree, então hash permanece prefixo e link/reconstruction final = **não medido/não verificado aqui**. |
| ARM64 `-mtune=cortex-a55` | `-march=armv8-a -O2` | Mesmas opções + `-mtune=cortex-a55` | Núcleos `.text` +0,60% (129.512→130.284 B); `.data/.bss` iguais; `gfx_sp_tri1_impl` 12.540→12.396 B/3.136→3.100 instruções | Compilador/ISA estático D3/D5. Não mede ciclos A55; opções e métricas: `reports/CPU_ARM64_REPORT.md:19-35,113-144`. |
| Bifrost shader: point clamp | 34 shaders sintéticos | Perfil `point` | FS instructions −40; clauses −4; tuples −29; QW −25; binário −400 B; regs 32, spills 0 | Mesa Bifrost v7 offline, C3/D3/D5; não é Mali em execução, D7 ausente (`reports/BIFROST_ISA_COMPARISON.md:14-24,64-68`). |
| Bifrost shader: final clamp CC9 | Mesmo fixture | Perfil `final` | FS instructions −72; clauses −4; tuples −48; QW −28; binário −448 B; regs 32, spills 0 | Mesmo limite. Clamp some somente nas chaves provadas e lanes RGB+A elegíveis (`SHADER_OPTIMIZATION_REPORT.md:28-31`). |
| Bifrost shader: `all` combinado | Mesmo fixture | Point + final juntos | FS instructions −112; clauses −8; tuples −77; QW −53; binário −848 B; regs 32, spills 0 | Combinado, não somar o delta `all` ao de point/final; 18/34 arquivos mudaram. Nenhuma mudança em VS/TEXS (`BIFROST_ISA_COMPARISON.md:21-24,49-68`). |
| Bifrost textura constante | Não há baseline de cena | bypass CC9 byte condicional | 3/4 taps + ALU → 1 tap somente quando textura decodificada é constante e flag ativa | Trabalho por batch elegível, não agregado; prevalência real **não medida** (`BIFROST_ISA_COMPARISON.md:67`; `SHADER_OPTIMIZATION_REPORT.md:33-37`). |
| Especialização compile-time de filtro | Uniforme mantém point/strip/filtered/mid no shader | Não implementada | Sem delta de runtime/ISA nesta Fase III | SPIR-V da Fase 2 é proxy estático, execução por fragmento já segue um branch uniforme; filtro precisaria da chave 96-bit e censo (`audit/EXACT_SHADER_RESEARCH.md:214-234,279-286`). |
| GLES `ActiveTexture` no compositor | 2 chamadas em compose empilhado com duas camadas | 1 por escopo de compose | −1 chamada para 2 layers; scanout 1-layer continua 1 | D3 estático, testes mock/GLES; não é redução de fragmentos nem tempo medido (`reports/GLES_AND_RENDER_PASSES.md:33-38,161-172`). |
| Censo passes/bytes D4 | Sem schema de censo integrado | ring 64 + contadores por contexto e modelos de bytes | Contagem em fixtures sintéticas; fórmula RGBA8/D24 sem compressão | C2/C3/D4. `model_*_bytes_d4` explicitamente NÃO são tráfego observado (`GLES_AND_RENDER_PASSES.md:99-159,287-307`). |
| KMS direto 1024×768 e lower dirty | SDL/GBM empilhado | Superior pode evitar compose, lower só atualiza quando dirty | Eliminação estrutural de submits/desenhos no caminho elegível | C2/C3 e modelo Fase 2; requisito de trabalho não prova tempo. Sem flip físico, apresentação, banda ou FPS medidos (`DIRECT_SCANOUT_IMPLEMENTATION.md:102-148,278-318`; `INDEPENDENT_LOWER_SCREEN.md:34-69,173-200`). |

### Limiar histórico/modelado (não é resultado novo)

Na série histórica Zoras 1024×768, BananaOS 0.6.0.1, o dado C1 é 18,762 host swaps/s, lógica 9,208 Hz, 97,22% de tempo cobrado por jobs `drm-engine-fragment`, 51,82 ms cobrados/swap e 385 slots perdidos em 400 updates. Não representa FPS físico nem exclusivamente ALU. Meta pede 60 imagens distintas/s; razão de throughput histórica ≈3,198× e razão de tempo cobrado/swap ≈3,109× são normalizações alternativas, não fatores somáveis. C de composição válida não foi medida (`audit/ARCHITECTURE_COMPARISON.md:7-11`; `audit/MATHEMATICAL_PERFORMANCE_MODEL.md:13-20,24-42`).

Scanout direto prevê em cenário específico redução de fragmentos nominais 141,56→55,05 Mfrag/s, e banda mínima modelada 1,190→0,606 GB/s. Estes números são D4, sob hipóteses de cobertura/fluxo; não são observações Panfrost nem redução proporcional do tempo de GPU (`audit/ARCHITECTURE_COMPARISON.md:36-40,146-180`).

## O que foi realmente feito e validado

### Compilado / testado offline

- A baseline foi um link ROM-free ARM64 full-link não selado, não aprovado para pacote; números e hashes em `reports/BASELINE_REPORT.md:17-40`.
- KMS e módulos dependentes compilaram como **objetos** AArch64 usando GCC 14.3 com `-Wall -Wextra -Werror`; fixtures mock de estado, alvos, display e touch passaram. Isso não equivale a link executável final (`reports/DIRECT_SCANOUT_IMPLEMENTATION.md:212-247`).
- Censo GLES: fixtures C mock com ASan/UBSan, fixture GLES Mesa surfaceless, parser JSON e objetos AArch64 passaram. O `make test` nesse relatório parou posteriormente quando checkout ignorado `donor/` não estava no worktree (`reports/GLES_AND_RENDER_PASSES.md:223-254,287-311`).
- Shader: fixtures de gerador/paridade, 2.048 chaves do clamp final, textura constante mutation/subimage/rename e differential llvmpipe passaram. A execução llvmpipe é C3/D2 host, não Mali (`reports/SHADER_OPTIMIZATION_REPORT.md:52-110`).
- ARM64 tune e matrizes de código foram compiladas offline; `qemu-aarch64` serviu apenas para paridade funcional, não tempo A55 (`reports/CPU_ARM64_REPORT.md:19-57,61-83`).
- Pacotização de teste da equipe de perfis usou o runtime de referência baseline, não um runtime final Fase III (`reports/PHASE3_PROFILES_AND_PACKAGING.md:136-149`).

### Ainda não medido / não certificado

| Domínio | Estado |
|---|---|
| Tempo CPU, ciclos A55, cache/branch, microbenchmark ponderado por gameplay | Não medido no Cortex-A55. Tamanho/instruções e QEMU não são tempo físico. |
| Tempo de shader, ocupação, register pressure real, cache/taps, early-Z, AFBC, tile load/store | Não medido no Mali-G52/Panfrost em aparelho. Bifrost offline é compilador, não execução. |
| Custo de clear/invalidate, `preload.z`, KMS/EGLImage/fence, `glFinish`, sincronização entre CRTCs | Driver/hardware C6/D6/D7 pendente. Nenhum valor em ms alegado. |
| FPS físico/scanout e imagens distintas, latência input→photon, temperatura/frequência sustentada/consumo/long run | Não medidos. Instrumentação em `FRAME_PACING_REPORT.md:9-24` grava flip físico nulo quando não há prova. |
| Prevalência de chaves shader, filtros, texturas constantes, DEC e overdraw nas cenas | Não medida na Fase III; fixture de 34 programas é sintética. |
| Build experimental final comparável, link/ELF selado e pacote final aprovado | Não verificado por este snapshot; build baseline é referência interna unsealed. |

## Interpretação de resultado negativo / custo

- `-O3` aumentou `.text` dos módulos-núcleo em 50,66% no conjunto reportado; não adotar globalmente. `-Os` reduz tamanho mas aumenta chamadas em rotas quentes; não é default. LTO parcial ficou maior (+~0,68% na amostra de 8 TUs), ThinLTO indisponível nesse GCC, PGO exige perfil real (`CPU_ARM64_REPORT.md:29-42,113-150`).
- Nenhum fetch de textura foi removido por clamp shader; a alteração remove ALU de clamp. O bypass de constante reduz taps apenas em conteúdo identificado como constante; sem prevalência, não há ganho médio quantitativo.
- O KMS evita parte do trabalho estrutural de composição somente no modo elegível; não reduz rasterização das 3 poses por si só. Não contar o lower dirty como redução em frames de UI que realmente mudam.
- Não somar estimativas D4 de composição, render passes e shader sem decompor trabalho disjunto; os próprios relatórios deixam clara sobreposição e ausência de custo de GPU medido.
- 60 FPS segue objetivo de engenharia, não resultado; veredicto Fase 2 não prova impossibilidade física, mas não há mecanismo demonstrado que feche o pior caso conservador com equivalência física.

## Próximos experimentos de maior valor informacional

1. A/B pareado no dispositivo para KMS vs SDL, com eventos flip por CRTC e contagem de imagens distintas; comparar pixels/canonical/D24, orientação, menu/filtro/overlay e lower dirty.
2. Medir shader variants exatas e workloads reais a clocks/temperatura comparáveis, com census de material/filtro/constante, sem inferir custo do tamanho ISA.
3. Validar Panfrost clear/invalidate/`preload.z`, AFBC e fences com `PAN_MESA_DEBUG=perf` e prova de pixels; deixar defaults atuais até esse A/B.
4. FID-16 em cenas de glow/lens flare e pause-resume, preservando lazy canonical e sem readback full-frame.
5. Só após gates e proveniência resolvidos, produzir link/pacote final experimental verificável; G7/validação física permanece pendente.

## Fontes

- Baseline: `reports/BASELINE_REPORT.md:17-40,59-73`.
- Shaders/ISA: `reports/SHADER_OPTIMIZATION_REPORT.md:10-42,52-125`; `reports/BIFROST_ISA_COMPARISON.md:4-24,49-78`.
- GLES: `reports/GLES_AND_RENDER_PASSES.md:11-48,151-172,223-311`.
- KMS/lower: `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:102-148,212-247,278-318`; `reports/INDEPENDENT_LOWER_SCREEN.md:34-69,146-200`.
- CPU/build/profile: `reports/CPU_ARM64_REPORT.md:19-57,113-150`; `reports/BUILD_REPORT.md:14-34,61-67`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:136-149`.
- Modelos e método: `/tmp/opencode/phase3-prompt.md:1733-1788,2031-2119`; Fase 2 `audit/ARCHITECTURE_COMPARISON.md:7-22,36-40`; `audit/MATHEMATICAL_PERFORMANCE_MODEL.md:13-42,193-199`; `audit/FIDELITY_CONTRACT.md:273-304`.
