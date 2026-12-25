# ARCHITECTURE_M_IMPLEMENTATION — estado integrado da Fase III

Data: 2026-12-25 · base de código `187bb92` · branch deste snapshot `p3/reports`, HEAD `6a83f30`.

## Escopo e veredito

Architecture M é uma evolução faseada do port nativo, não uma reescrita: preserva jogo/ABI do donor, GBI, record imutável e replay por pose, GLES/SDL de referência, alvos canônicos e efeitos colaterais; acrescenta módulos estreitos de recursos, diagnóstico, censo e apresentação. KMS é opt-in e SDL permanece default/fallback. **Implementação de código e integração offline não demonstram 1024×768/60 físico.** O GO é para continuar validação experimental, não para declarar meta alcançada, promover KMS ou publicar release.

Classificação: C1 = evidência histórica válida; C2 = código; C3 = teste/compilação offline; C4 = documentação; C5 = inferência; C6 = hipótese que requer aparelho. D1 = equivalência matemática finita; D2 = diferencial byte-a-byte no subconjunto testado; D3 = trabalho estático eliminado; D4 = custo modelado; D5 = compilador; D6 = driver; D7 = hardware. Um módulo pode estar **implementado, compilado e testado** (C2/C3) sem D6/D7; essas palavras não implicam benefício ou equivalência física.

## Antes e depois (estrutura)

| Área | Baseline `187bb92` | Integrado nesta Fase III | Estado/evidência |
|---|---|---|---|
| Execução gráfica | Jogo nativo → GBI → record/replay → GLES → canonical/upper/DEC → SDL/GBM empilhado | Mesma semântica; limites de módulos mais explícitos, censo opt-in e dedup de estado no compositor | Record/replay e ordem preservados; C2/C3. Mapa em `docs/development/native-monolith.md:134-152,282-392`; `reports/GLES_AND_RENDER_PASSES.md:11-48` |
| Shader pool e textura | Pool 1.024, chave exata de 96 bits, RGBA8/NEAREST, filtro N64 manual | Pool continua com identidade original; clamp exato e bypass de textura constante são opt-in | `RGDS_P3_SHADER_EXACT=1`; `RGDS_P3_TEXTURE_CONST=1` separado; default de referência preservado. C2/C3, D1-domain/D2-host/D3/D5; sem D6/D7 (`reports/SHADER_OPTIMIZATION_REPORT.md:10-42`) |
| Render targets/DEC/lazy | Canonical 320×240 + D24 lazy, upper por preset, preview e DEC color-only alias | Ownership extraído; upper mantém discard de depth, aliases DEC e canonical lazy; alvos scanout em slots só para KMS | Sem readback full-frame novo; canonical continua materializado sob demanda. C2/C3 (`reports/GLES_AND_RENDER_PASSES.md:174-221`) |
| Apresentação | SDL/GBM, duas telas empilhadas | Backend DRM/KMS ligado ao fluxo; superior 1024×768 direto quando elegível; lower em BO/FBO independente e dirty/event-driven; composição ainda disponível para efeitos e fallback SDL | Opt-in `RGDS_DISPLAY_KMS=1`; C2/C3, C6 pendente. `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:11-70,102-148,186-208` |
| CPU, áudio e telemetria | Runtime single-owner, áudio síncrono; métricas de host não provam flip | ARM64 `-mtune=cortex-a55`; instrumentação diagnóstica JSONL opcional; censo GLES opt-in | Tune compilável; sem ciclos A55. `RGDS_P3_DIAG=1`, `RGDS_P3_PASS_CENSUS=1`; áudio bit-exato só nas rotinas/fixtures cobertas, sem worker padrão (`reports/CPU_ARM64_REPORT.md:19-57`; `reports/FRAME_PACING_REPORT.md:7-24`) |
| Perfis | Presets existentes e defaults compatíveis | `REFERENCE`, `SAFE/optimized`, `EXPERIMENTAL_GLES`, `EXPERIMENTAL_KMS/direct_kms`, `MAX_EXPERIMENTAL`, `diagnostic`; resolução fresh-install experimental 1024×768/60 | Launchers informam flags e backend efetivos; default antigo sem perfil continua intacto. `reports/PHASE3_PROFILES_AND_PACKAGING.md:7-84` |

## Mapa de componentes, arquivos, flags e evidência

| Componente | Arquivos principais | Ativação / commits relevantes | Evidência; limite |
|---|---|---|---|
| Base GBI, record/replay, owners gráficos | `port/gfx_rgds_gles.c`, `port/rgds_replay_*`, `port/rgds_render_targets.*`, `port/rgds_compositor.*`, `port/rgds_texture_resources.*` | Caminho normal; extrações anteriores à Fase III | C2; fixtures baseline e host. Sem reordenação de draws (`docs/development/native-monolith.md:282-392`) |
| Shader exato e constância | `port/rgds_shader_source.*`, `port/rgds_cc9_analysis.h`, `port/rgds_texture_resources.*`; `tests/shader_exact*`, `tests/texture_constant_fixture.c` | `RGDS_P3_SHADER_EXACT=1`, `RGDS_P3_TEXTURE_CONST=1`; `f859e5d`, `e7f7e22`, `3fb4f87` | GLSL, fixtures C/UBSan, glslang e llvmpipe; Bifrost offline. Defaults conservadores; prevalência e Mali não medidos |
| Censo GLES/passes | `port/p3_pass_census.*`, hooks em `gfx_rgds_gles.c`, `rgds_render_targets.*`, `rgds_compositor.*`, `runtime_telemetry.c`; `tools/phase3/pass_census_report.py` | `RGDS_P3_PASS_CENSUS=1`; `acbf4ec`, `89ea6c5`, integração `a1928d8` | mock + GLES surfaceless + AArch64 objects; bytes D4 não são tráfego físico (`reports/GLES_AND_RENDER_PASSES.md:223-254`) |
| Scanout KMS e lower independente | `port/p3_present.*`, `port/p3_kms.*`, `port/platform_display.*`, `port/rgds_compositor.*`, `port/rgds_render_targets.*`, `port/banana_platform.c` | `RGDS_DISPLAY_KMS=1`; `196094c`, `176b03c`, `9757a5a`, integração `91594e7` | Fixtures de máquina de estados, alvos, display/touch; compilação de objetos AArch64. Sem teste em dispositivo nem link final desse worktree (`reports/DIRECT_SCANOUT_IMPLEMENTATION.md:212-247`) |
| Perfis/configuração | `port/p3_profile.*`, `port/rgds_settings.*`, `tools/phase3/profile_table.py`, launchers | `RGDS_P3_PROFILE`; `0111608`, `2848363`, `21391ff` | fixtures de settings/profile/launcher/pacote; perfis não são evidência de FPS (`reports/PHASE3_PROFILES_AND_PACKAGING.md:40-84,151-172`) |
| Diagnóstico/pacing | `port/p3_diag.*`, `port/runtime_telemetry.*`, `port/banana_game_loop.c`, `tools/phase3/{analyze-session.py,compare-sessions.py,generate-report.py}` | `RGDS_P3_DIAG=1` ou profile `diagnostic`; `dab7660`, `8f10347` | JSONL monotônico e ferramentas com campos físicos `null` se ausentes; não são flips físicos (`reports/FRAME_PACING_REPORT.md:9-24,46-60`) |
| CPU ARM64 | `Makefile.native`, `experiments/phase3_cpu/*`, `tools/phase3/cpu_flags_report.py` | `-mtune=cortex-a55` no candidato experimental; `b3a5048` | Compilador/ISA AArch64; timing A55 C6/D7 não medido. `-O3`, `-Os` global, LTO/PGO não promovidos (`reports/CPU_ARM64_REPORT.md:19-57`) |

Commits acima identificam linhas de trabalho integradas, não certificação de aceitação física. O histórico completo e reversões locais permanecem disponíveis em Git.

## Arquitetura de apresentação, fallback e lifecycle

O KMS procura `/dev/dri/card*` sem fixar `card0`, verifica recursos e propriedades, tenta conectores/CRTCs/planes adequados, BOs GBM LINEAR, EGLImage/FBO, TEST_ONLY e atomic. O modelo usa 3 BOs de upper e 2 de lower; ownership impede reutilizar BO shown/queued. Erros pré-ativação voltam a SDL; depois de ativado há recuperação limitada e teardown próprio. `RGDS_DISPLAY_KMS` ausente mantém SDL. `RGDS_KMS_INPUT=none` só permite contornar touch ausente se input externo for provido; gamepad/SDL sem `SDL_BANANA_PANELS` segue risco C6. Detalhes/limites: `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:22-40,77-100,186-208`.

O upper direto é condicional: KMS ativo, preset 1024×768, filtro zero, sem menu/dim e overlay desligado. Caso contrário, compõe no BO com o shader atual. Lower mantém fonte UI 320×240 e nearest, só desenha/flip quando dirty ou forçado em restore/probe; não há limite artificial de 10 Hz (`reports/INDEPENDENT_LOWER_SCREEN.md:14-69`). Dois CRTCs podem apresentar com skew; commits coordenados atomicamente não estão implementados como par sincronizado e `flip_top−flip_bottom` físico é desconhecido. `glFinish` é fallback de fence quando `IN_FENCE_FD` não existe, não prova de baixa latência.

## NO-GO / condicionados

- **Não declarar 60 FPS, nem impossibilidade física.** A classificação D conservadora aplica-se ao pior caso histórico obrigatório, não necessariamente a todas as cenas; medir cenas/custos pareados continua necessário (`audit/ARCHITECTURE_COMPARISON.md:7-22`; `audit/MATHEMATICAL_PERFORMANCE_MODEL.md:24-42`).
- Não substituir GBI/record-replay, mudar ordem/semântica, baixar precisão (`mediump`/FP16), trocar filtragem por bilinear, usar frameskip/dup/resolução dinâmica, nem fazer `RGBA8UI` global.
- Não promover KMS default, clear/invalidate, pool/variante de shader ou bypass de textura constante sem os gates da transformação e evidência física correspondente.
- FID-16: captura 5551 separada e bounds são correções offline; profundidade real para glows/lens flare ainda não fornecida ao `gZBuffer`. Query pontual continua experimental/não implementada como padrão (`reports/FIDELITY_REPORT.md:7-27`).
- O runtime ROM-free de referência é unsealed e não é release; LIC-01..08 continuam bloqueando redistribuição (`reports/BASELINE_REPORT.md:34-54,69-73`; `reports/LICENSE_AND_PROVENANCE_STATUS.md:10-21`).

## Riscos e rollback

| Risco | Controle atual / próxima prova |
|---|---|
| Propriedades DRM, EGLImage import, formatos/stride/rotation e fences reais diferentes | Fail-closed, TEST_ONLY, SDL fallback pré-ativação; validar no alvo antes de promoção (`DIRECT_SCANOUT_IMPLEMENTATION.md:278-318`) |
| Input, top/bottom, skew, suspend/resume, teardown e estabilidade de longa duração | Fixtures simulam estados/erros, mas gamepad/touch/painéis reais continuam C6 |
| Fidelidade RGBA/alpha, D24, filtros, DEC, canonical e captura | SDL permanece oracle/caminho de referência; gates offline e A/B byte-exatos; validar interações físicas |
| Chaves/texturas/filtros sintéticos não representam prevalência de cenas | Manter shader experimental OFF e coletar census real; não converter ISA em FPS |
| Evolução de ABI/build ou pacote e proveniência | `Makefile.native`, build contract, ROM-free e licença; não distribuir runtime de referência |

Rollback: usar perfil `reference`/`optimized` com backend SDL, desligar `RGDS_DISPLAY_KMS`, `RGDS_P3_SHADER_EXACT`, `RGDS_P3_TEXTURE_CONST` e `RGDS_P3_PASS_CENSUS`; reverter commits locais individualmente via `git revert` na branch experimental. Não alterar baseline, donor compartilhado ou sistema.

## Fontes

- Prompt mestre: `/tmp/opencode/phase3-prompt.md:452-507,924-968,1027-1179,1181-1278,1390-1441,1573-1671,2031-2119`.
- Fase 2: `audit/ARCHITECTURE_COMPARISON.md:7-22,36-40`; `audit/FIDELITY_CONTRACT.md:17-29,44-73,77-123,273-304`; `audit/MATHEMATICAL_PERFORMANCE_MODEL.md:13-20,24-42,193-199`.
- Estado Fase III: `reports/BASELINE_REPORT.md:17-40,59-73`; `reports/GLES_AND_RENDER_PASSES.md:11-48,161-221`; `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:11-70,102-148,212-318`; `reports/INDEPENDENT_LOWER_SCREEN.md:10-69,146-200`; `reports/SHADER_OPTIMIZATION_REPORT.md:10-42,52-70,119-125`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:7-84,151-172`; `reports/FRAME_PACING_REPORT.md:9-25,46-63`; `reports/GATES_G0_G7_STATUS.md:18`.
