# Fase III — fechamento adversarial R1–R10

**Alvo:** `repo` em `c7e7a15` (base `187bb92..HEAD`); commits relevantes `acac217`, `780fd9b`, `bb8716b`, `c7e7a15`, `c7e7a15`.  
**Método/limites:** confronto dos dez relatórios adversariais com o código, testes e relatórios disponíveis no HEAD; nenhuma execução em aparelho, SSH, rede ou hardware. “Corrigido” significa que o defeito descrito foi removido no código/docs ou coberto por evidência offline adequada — não significa validação física. “Condicionado” preserva limites de evidência, domínio, decisão humana ou hardware. Nenhum arquivo além deste foi alterado.

## Síntese

Os achados de KMS mais básicos (símbolos, FD inicial, epoch, alias de textura, seleção de painel, touch e limites de entrada) receberam correções de código e fixtures nos commits `acac217`/`780fd9b`. A correção é substancial, mas KMS permanece experimental: mocks não substituem carregamento/flip real, a extensão de fence/fallback depende do driver, e não houve C6. Os achados R2-01/02/03/04/05/08/10 continuam condicionados ou com lacunas de evidência; R2-06 foi corrigido em runtime, não integralmente no texto legado. R7-01 ainda contradiz documentação de perfis com uma promoção 1024/60 sem C6; R7-02 e R7-07 foram corrigidos. R10-01/02/03 bloqueiam qualquer release público, e R10-04 bloqueia publicação do snapshot sem triagem.

### Resumo por status

| Status | IDs |
|---|---:|
| Corrigido | 60 |
| Parcial | 48 |
| Não corrigido/condicionado | 18 |
| Falso positivo/condicionado | 2 |
| **Total** | **128** |

“Falso positivo/condicionado” não quer dizer que o risco foi provado inexistente; aplica-se quando o achado depende de uma condição não presente no caminho suportado, ou a severidade/alcance originalmente alegado excede a evidência.

## Matriz

### R1 — Fidelidade gráfica

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R1-01 | Bloqueante | corrigido | `port/platform_display.c` lower dirty; `rgds_display_present_lower`; `acac217` | Dirty é retido em falha e tentado de novo. Fixture host não prova tela física. |
| R1-02 | Alto | corrigido | `port/gfx_rgds_gles.c` setters de menu/filtro incrementam epoch; `tests/gles_fixture.c`; `acac217` | Epoch local coberto; KMS real/C6 continua pendente. |
| R1-03 | Alto | parcial | `gfx_rgds_gles.c` slot de `present_top`; `p3_kms.c` exclui slot-fonte, restaura após discard/rejeição; `acac217` | Resume/recovery mantêm estados de slots, mas imagem persistente para repaint de pose direta não é demonstrada. |
| R1-04 | Alto | corrigido | `rgds_compositor.c`, `rgds_gles_upper_to_fbo`; composição overlay e fixture GLES; `acac217` | Caminho de overlay tem teste host; resultado Panfrost/Mali segue C6. |
| R1-05 | Médio | corrigido | `p3_present.c:p3_discovery_select` deduplica connector/CRTC/plane; fixture KMS; `acac217` | Não verifica ordenação/identidade de painéis no equipamento. |
| R1-06 | Alto | corrigido | `gfx_rgds_gles.c` lê `RGDS_P3_TEXTURE_CONST` independente de `SHADER_EXACT`; `tests/p3_profiles_*`; `bb8716b`/HEAD | Compatibilidade histórica quando variável não definida é documentada; profiles explícitos separam flags. |
| R1-07 | Alto, bloqueante para promoção | parcial | `p3_profile.c` deixa shaders desligados em `optimized`; `tools/phase3/README_PHASE3.md` marca alvo não medido | `reports/PHASE3_PROFILES_AND_PACKAGING.md:7,48,206` ainda diz “60 FPS fresh-install default”/recommended. Remover promoção/claim, não há C6. |
| R1-08 | Médio | parcial | `Makefile`, `tests/phase3_fid05_fixture.py`, `phase3_fid16_fixture.py`; `run_fidelity_gate.sh` | Gate/base foram atualizados, porém testes donor continuam exigindo árvore donor ausente em clone limpo. README deve distinguir e o gate não pode mascarar ausência como cobertura. |
| R1-09 | Médio | corrigido | `platform_display.c:rgds_display_consume` preserva ciclo pending/retorno SDL; fixture display | Guard/pending e retorno agora explícitos; teste mock não garante caminho SDL do BananaOS. |
| R1-10 | Médio | corrigido | `platform_display.c:rgds_display_prepare_handheld` `#ifdef RGDS_P3_KMS`, fallback `SDL_BANANA_PANELS=stack`; fixture/testes KMS; `acac217` | Desktop/build sem KMS está coberto estaticamente; sem execução no BananaOS. |
| R1-11 | Médio | parcial | `Makefile.native`, `reports/INTEGRATION_FLAGS.md`, `reports/CPU_ARM64_REPORT.md` | `-mtune=cortex-a55` permanece no build experimental; não há A/B físico que autorize inferir ganho. KMS/include externo deixam de ser default no caminho SDL, mas portabilidade do SDK segue condicionada. |
| R1-12 | Baixo | corrigido | `rgds_targets_open_scanout_upper` zera alvos no rollback; lower valida cores antes de alocar; fixture; `acac217` | Rollback de FBO/cores coberto; erros GL/bindings não são exercitados completamente. |
| R1-13 | Baixo/condicionar | não corrigido/condicionado | `reports/FIDELITY_REPORT.md`, `reports/phase3_coverage.*`, `tests/phase3_fid05*` | FID-05 sem oráculo externo pinado/licenciado; tolerância de fixture e expansões seguem inconsistentes. Não declarar equivalência resolvida. |
| R1-14 | Baixo/condicionar | parcial | `reports/FID16_STATUS.md`, `tests/phase3_fid16*`, `bb8716b` | E/F safety local e docs atualizados; OOB é correção de segurança, não equivalência N64; caminhos reais/índice `^3` e hardware não estão fechados. |
| R1-15 | Baixo | corrigido | `port/banana_main.c`, `port/banana_platform.c`, `p3_diag.c`; `c7e7a15` | Diagnóstico reporta backend/display efetivos; captura e orientação física ainda não validadas no dispositivo. |

### R2 — Matemática e evidência numérica

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R2-01 | Alta | não corrigido/condicionado | `reports/FIDELITY_REPORT.md`, `tests/phase3_fid05*`, tracker | Sem pin independente/licenciado e ainda há 5→8 divergente em formatos; FID-05 bloqueado. |
| R2-02 | Média | parcial | `reports/FID16_STATUS.md`, `tests/phase3_fid16*` | Código defensivo adequado; docs melhoraram, mas não provaram equivalência OOB nem cobrem fielmente todos os call sites. |
| R2-03 | Média | não corrigido/condicionado | `rgds_shader_source.c` delimita domínio finito e nega equivalência NaN/Inf; `tests/shader_exact*` | Não há validação de `cw=0`/NaN/Inf texturizado em Mali; opt-in continua condicionado ao domínio. |
| R2-04 | Baixa | parcial | `tests/shader_exact_fixture.c`, `rgds_cc9_analysis.h` | Prova algébrica melhorada, mas o teste de 2048 chaves ainda reutiliza lógica do analisador/emissor; não é oráculo independente. |
| R2-05 | Baixa | não corrigido/condicionado | `tests/texture_constant_fixture.c`, `rgds_texture_resources.c`, `reports/TEXTURE_OPTIMIZATION_REPORT.md` | Detecção/emitter têm cobertura; falta integração GLES/replay/TMEM fim-a-fim com cenas reais. |
| R2-06 | Média | parcial | `gfx_rgds_gles.c:1251-1260`, `p3_profile.c`, fixtures de perfil; `bb8716b` | Consumo runtime e perfis foram separados; o legado `PHASE3_PROFILES_AND_PACKAGING.md` conserva afirmação antiga de “exact effects path”. |
| R2-07 | Baixa | corrigido | `reports/BIFROST_ISA_COMPARISON.md:53,61`; `6a83f30` | Placeholders corrigidos; somas deixam claro que FFLOOR/FROUND não caem. É evidência estática, não ganho de hardware. |
| R2-08 | Baixa | parcial | `tests/phase3_fid16_fixture.py`, `phase3_fid16_gzbuffer_fixture.c` | Reforço de fixtures; não há prova integral dos call sites reais e índice da captura. |
| R2-09 | Baixa | parcial | `reports/phase3_coverage.csv/json`, `IMPLEMENTATION_TRACKER.md`, `tests/native-texture-key.c` | Alterações em coverage no checkout principal estão fora do HEAD/fora do ownership deste subagente; HEAD auditado conserva checkpoint não reconciliado. |
| R2-10 | Baixa | corrigido | `tests/shader_exact_gl_fixture.c` (`tex1=1`); `bb8716b` | Fixture agora amostra unidade 1; continua sendo teste host, não driver-alvo. |

### R3 — ARM64, memória, UB e ABI

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R3-01 | Alta | corrigido | `p3_kms_loader_symbol`, tabela de nomes ELF; `tests/p3_kms_fixture.c`; `acac217`/`780fd9b` | Tabela mapeia símbolos reais, mas fixture testa mapeamento, não `SDL_LoadFunction` contra libdrm/EGL do alvo. |
| R3-02 | Alta | corrigido | `p3_kms_open` inicializa touch fd a `-1`; `acac217`; fixture | FD 0–3 deixa de ser fechado na falha inicial. |
| R3-03 | Média | parcial | `tools/phase3/verify_phase3_zip.py`, `reports/SDK_AND_ELF_VALIDATION.md`, `3d5cab9` | Gate verifica ABI/GLIBC; alvo SDK é subset e o rootfs real 0.8.1 não foi testado. |
| R3-04 | Média | corrigido | setters de estado incrementam epoch em `gfx_rgds_gles.c`; fixture GLES | Mudança e no-op cobertos; hardware ainda C6. |
| R3-05 | Média | corrigido | `rgds_targets_open_scanout_lower` valida cores antes de gerar FBO; `acac217` | Evita vazamento para entrada inválida identificada; falha de geração GL tem cobertura parcial. |
| R3-06 | Média | parcial | `p3_kms.c:read_events`, código atualizado e UBSan/KMS checks | Deve-se revisar alinhamento/eventos no trecho final; fixture host não equivale a UBSan abrangente no módulo completo. |
| R3-07 | Média | corrigido | flag runtime separada em `gfx_rgds_gles.c`; `bb8716b` | Semântica refletida em novos perfis; texto legado tem divergência (R2-06). |
| R3-08 | Média | corrigido | `p3_diag.c` buffers de sessão ampliados e `snprintf` checado; `bb8716b`; `tests/p3_diag_fixture.c` | Fixture/build estrito cobrem casos reportados; limites de caminho permanecem finitos, corretamente falham/ignoram em truncamento. |
| R3-09 | Baixa | parcial | `p3_present.c` bounds de discovery; helpers de timestamp/shift no HEAD | Chamadores internos limitados; API pública e valores extremos continuam a exigir validação/documentação. |
| R3-10 | Baixa | parcial | `scanout_prepare` em `rgds_render_targets.c` | Caminho normal corrigido/validado, mas argumento nulo continua sendo API de erro não coberta de ponta a ponta. |
| R3-11 | Média | corrigido | `p3_kms.c` touch disabled, `EINTR`, SYN_DROPPED; `acac217` | Opt-out é persistente e eventos têm tratamento; sem touchscreen físico testado. |
| R3-12 | Baixa/Média | corrigido | `planes_configured` e reset/disable no teardown; `acac217` | Estado suspenso/teardown coberto por lógica; driver real não validado. |
| R3-13 | Baixa | parcial | `p3_kms_validate_bo_geometry` e fixture KMS | Geometria normal limitada, mas não há evidência explícita de teste exaustivo de overflow dos extremos `int`. |
| R3-14 | Média | parcial | `tools/phase3/build-reference.sh`, `native_workspace.py`, `run_fidelity_gate.sh` | Proveniência/base melhoradas; build ainda depende de SDK/libdrm local e donor não é embutido no checkout. |
| R3-15 | Baixa | corrigido | `runtime_telemetry.c`, `p3_diag.c`, `reports/DIAGNOSTICS_REPORT.md`; `bb8716b` | Telemetria indisponível é marcada como unavailable, não silêncio; PCM permanece independente. |
| R3-16 | Baixa | parcial | `kms_check.sh`, fixtures KMS/GLES/diag e UBSan | Cobertura ampliada, mas muitos caminhos DRM/GBM/EGL permanecem mocks; não é prova de integração real. |
| R3-17 | Baixa | corrigido | `p3_kms_present_lower`/`rgds_display_present_lower` propagam falha e preservam dirty; `acac217` | Caller mantém retry. Falta validar erro de atomic commit no equipamento. |

### R4 — GLES/Panfrost/lifecycle

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R4-01 | Alta | corrigido | epoch dos setters; teste `gles_fixture`; `acac217` | C6 para resultado visível. |
| R4-02 | Alta | parcial | `p3_kms.c:kms_try_recover/p3_kms_resume`, `p3_present_adopt_active_slots`; `acac217` | Limpeza/re-adopção de slots mudou; caminho de pose direta pausada sem fonte persistente não tem prova de repaint fiel. |
| R4-03 | Média | corrigido | `compose_scanout_upper` rejeita feedback; fonte protegida e restauração pós-falha em `p3_kms.c`; `acac217` | Fixture não cobre todas as sequências de discard/falha. |
| R4-04 | Alta | corrigido | pool ocupado retorna skip não fatal em `platform_display.c`; `acac217`; lifecycle/display fixtures | Skip evita abortar jogo; comportamento com page-flip físico segue C6. |
| R4-05 | Média | corrigido | `#ifdef RGDS_P3_KMS`, `set_vsync(const RgdsDisplay*)`; `acac217` | Fallback de build sem KMS e backend efetivo são consultados; sem execução no BananaOS. |
| R4-06 | Média | não corrigido/condicionado | `p3_kms.c:make_fence_fd`, contadores/log de `glfinish_fallback`; `R4` original | `glFinish` continua fallback por frame sem fence; opt-in e não medido. Não promover KMS nem alegar sem-sync. |
| R4-07 | Baixa | corrigido | `clear_all_slots` instala depth/color masks; `acac217` | Ainda usa GL direto fora do censo/owner; sem impacto visual demonstrado, mas diagnóstico não cobre essa limpeza. |
| R4-08 | Baixa | parcial | `rgds_render_targets.c` rollback zera arrays e valida cores; `acac217` | Restauração de bindings/drenagem GL e `fail_gen` não estão totalmente exercitadas. |
| R4-09 | Média | parcial | `rgds_display_consume` retorna `accepted`; `p3_kms_present_upper` status; `acac217` | Propaga até display; política superior do frame clock/diagnóstico ainda não distingue sempre rejeição de apresentação bem-sucedida. |
| R4-10 | Baixa | parcial | `p3_pass_census.c`, fixtures e `reports/GLES_AND_RENDER_PASSES.md` | Censo host melhorado; contabilidade lazy/preview/scanout não equivale a contagem física de passes. |
| R4-11 | Baixa | parcial | `rgds_compositor.c`, fixture de ActiveTexture | Deduplicação e mock presentes; sem cobertura completa de overlay/compose no hardware. |
| R4-12 | Média | corrigido | `p3_kms_resume` verifica `eglMakeCurrent`, `p3_present_resume_failed`; teardown master/planes; `acac217` | Recovery offline coberto; suspend/resume e perda de contexto no equipamento permanecem C6. |

### R5 — DRM/KMS

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R5-01 | Crítica/bloqueador | parcial | tabela loader DRM/GBM/EGL e fixture mapeia `drmSetClientCap`, `eglGetDisplay`; `780fd9b` | Símbolos corrigidos, porém teste não carrega bibliotecas reais do target nem prova KMS funcional. |
| R5-02 | Alta | parcial | EGL extension functions por `eglGetProcAddress`; `p3_kms.c:egl_setup`; `acac217` | Fence nativo depende de extensões/driver; fallback `glFinish` continua válido e pode ser o caminho efetivo. |
| R5-03 | Alta | corrigido | touch FDs inicializados `-1` no `p3_kms_open`; `acac217` | FD padrão não é fechado no erro precoce. |
| R5-04 | Alta | corrigido | epoch GLES atualizado por menu/filtro; fixture; `acac217` | Sem prova física. |
| R5-05 | Alta | parcial | `p3_present_adopt_active_slots`, recovery/resume removem clear-all antes de ativar; `acac217` | Corrige ownership de slot; repaint da fonte direta/pose pausada não foi demonstrado em alvo. |
| R5-06 | Alta | corrigido | espera/poll de flip pendente e pool busy tratado como skip; `platform_display.c`; `acac217` | Timeout do menu/exit ainda deve ser observado no dispositivo; não confundir skip com falha de driver. |
| R5-07 | Média–Alta | corrigido | `planes_configured` + disable/reset quando master está disponível; `acac217` | Estado físico pós-suspend não testado. |
| R5-08 | Média | corrigido | falha de resume retorna a `SUSPENDED`, checa `eglMakeCurrent`; `acac217` | Nenhuma campanha física de resume. |
| R5-09 | Alta | corrigido | slot-fonte excluído na aquisição e guard de feedback; `acac217` | Sequências complexas têm fixtures parciais. |
| R5-10 | Média–Alta | corrigido | `rgds_compositor.c` overlay composition path e fixture GLES | Uniforms do programa de composição seguem separados; sem teste visual em device. |
| R5-11 | Média | não corrigido/condicionado | `p3_kms.c` recovery/backoff; relatório KMS | Hotplug/desconexão persistente e falhas contínuas de commit continuam sem recovery integral; C6. |
| R5-12 | Alta | não corrigido/condicionado | `platform_display.c` remove `SDL_BANANA_PANELS` para KMS; SDL input/patch BananaOS | Compatibilidade de gamepad/teclado no KMS depende do patch/stack alvo; nunca testada fisicamente. |
| R5-13 | Média | corrigido | `p3_present.c:p3_discovery_select` rejeita conector repetido; fixture; `acac217` | Ordem/identidade física de painéis segue C6; `BANANA_TOP`/DSI naming não é prova de hardware. |
| R5-14 | Média | corrigido | retry atômico sem `IN_FENCE_FD` após `glFinish`; `p3_kms.c:present_upper_slot/present_lower`; `acac217` | Fallback é lento e condicional ao driver; precisa de medição/limite explícito. |
| R5-15 | Média–Baixa | parcial | `p3_present` retry/backoff e `DIRECT_SCANOUT_IMPLEMENTATION.md` | Parte do estado persiste, mas sem processo de hardware/hotplug não há prova da semântica completa. |
| R5-16 | Baixa | corrigido | lower valida todas as cores antes de alocar FBO; `acac217` | Rollback da entrada inválida não vaza objeto. |
| R5-17 | Média | parcial | `kms_check.sh`, fixtures loader/present/GLES; `780fd9b` | Fixture cobre helpers/pools, não inicialização dinâmica real, atomic commit ou estado real de hardware. |
| R5-18 | Baixa–Média | parcial | `DIRECT_SCANOUT_IMPLEMENTATION.md`, `INDEPENDENT_LOWER_SCREEN.md`, `GATES_G0_G7_STATUS.md` | Claims foram reescritos, mas documentação de 1024/60 e limites C6 segue inconsistente (R7-01). |

### R6 — Áudio e entrada

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R6-01 | Alta | corrigido | lower dirty/present e retry retendo dirty; `platform_display.c`; `acac217` | Sem hardware. |
| R6-02 | Alta | corrigido | `p3_kms_touch_capable`, rejeita ABS gamepad genérico; `p3_kms_fixture.c`; `acac217` | Classificação real depende de capabilities dos devices, C6. |
| R6-03 | Média | corrigido | `touch.disabled` persistente para `RGDS_KMS_INPUT=none`; `acac217` | Nenhum. |
| R6-04 | Média | corrigido | SYN_DROPPED, EINTR, rescan e prioridade de UP no queue; `acac217` | Sem touchscreen real. |
| R6-05 | Média | corrigido | `p3_diag.c` acumuladores de áudio; `tests/p3_telemetry_fixture.c`; `bb8716b` | `*_total` passa a ser cumulativo; restart/reset continua representado por campo próprio. |
| R6-06 | Média | parcial | `rgds_display_consume` retorna aceite; `p3_diag.c` evento/telemetria; `acac217`/`c7e7a15` | Rejeição observável no display, mas status não é propagado a todo caller/clock como evento distinto. |
| R6-07 | Baixa/Média | corrigido | `banana_main.c` captura metadata do backend efetivo; `c7e7a15`; diag fixture | Medidas reais de janela/painéis seguem C6. |
| R6-08 | Baixa/Média | corrigido | `runtime_telemetry.c`, analyzer e fixtures reportam unavailable; `bb8716b` | Sem interpretar ausência como zero/silêncio. |
| R6-09 | Baixa/Média | parcial | `reports/AUDIO_PCM_PARITY_REPORT.md`, `tests/phase3_pcm_fixture.*`, gate áudio | Prova byte-parity host determinística; não prova hardware/driver PCM do BananaOS. |
| R6-10 | Média | parcial | `p3_kms_touch_poll`, `banana_platform.c` suspend/resume; commits KMS | Lid/device hotplug e suspend físicos sem campanha; state machine tem cobertura offline limitada. |
| R6-11 | Baixa | parcial | `p3_kms_resume` readquire master e valida state; `acac217` | Readquire lógico corrigido, mas permissão/master real pós-resume não testado. |
| R6-12 | Baixa | corrigido | `phase3-launch.sh` retry somente em exit 77; `bb8716b` | Crash/erro save não reexecuta; teste fixture cobre status. |
| R6-13 | Baixa | corrigido | boot input hardening em `banana_main.c`/`banana_platform.c`; `c7e7a15` | Hotkey já pressionada é neutralizada por scan; sem input hardware. |
| R6-14 | Baixa | corrigido | `p3_diag.c` separa `recovered_count`/`pruned_count`, itera pastas podadas; fixture diag; `bb8716b` | Limpeza de sessão desconhecida continua conservadora por desenho. |

### R7 — Metodologia e performance

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R7-01 | Alta | não corrigido/condicionado | `reports/PHASE3_PROFILES_AND_PACKAGING.md:7,48,206,219`; contrastar `tools/phase3/README_PHASE3.md:26`, `INSTALL_PHASE3.md:58` | README/INSTALL negam promessa FPS e G7; relatório principal ainda chama “60 FPS fresh-install default” e recomendado. Remover linguagem contraditória; sem C6. |
| R7-02 | Alta | corrigido | `gfx_rgds_gles.c:1251-1260`, flags independentes; `p3_profile.c`, fixtures; `bb8716b`/`fcf6ca4` | Runtime e descrições recentes alinham; texto legado do relatório de profiles ainda contém matriz antiga. |
| R7-03 | Alta | parcial | `IMPLEMENTATION_TRACKER.md`, `reports/phase3_coverage.*`, coverage checker | Existem arquivos atualizados não commitados no checkout principal, mas HEAD `c7e7a15` ainda contém snapshot/estado anterior. Gate structural pass não certifica estado dos achados. |
| R7-04 | Alta | corrigido | `tools/phase3/run_fidelity_gate.sh`, `native_workspace.py`; `cbb51fc` | Base pinada atual; ausência/integridade donor segue dependência de ambiente e deve falhar claramente, não ser tratada como resultado completo. |
| R7-05 | Alta | não corrigido/condicionado | `Makefile`/Fidelity fixtures consultam `donor/`; `.gitignore`; `PHASE3_README.md` | Clone limpo sem donor não reproduz teste total; não alegar `make test` autocontido offline. |
| R7-06 | Média/Alta | parcial | Makefile, `kms_check.sh`, `test_diag.sh`, `test_shaders.py`, fixtures de perfis | Ligações/gates ampliados; pass-census e subconjunto de fixtures ainda não representam integração completa. |
| R7-07 | Média | corrigido | `reports/BIFROST_ISA_COMPARISON.md:53,61`; `6a83f30` | Placeholders removidos e números coerentes; sem inferência de ciclos físicos. |
| R7-08 | Média | não corrigido/condicionado | `tests/phase3_fid05*`, `reports/FIDELITY_REPORT.md`, R2-01 | Oráculo ainda é interno/circular e falta fonte externa autorizada. |
| R7-09 | Média | parcial | `Makefile.native`, `reports/CPU_ARM64_REPORT.md`, `reports/INTEGRATION_FLAGS.md` | Tuning segue experimental/offline; não há A/B físico para promoção de performance. |
| R7-10 | Média | não corrigido/condicionado | `p3_kms.c:make_fence_fd`, fallback `glFinish`; `reports/GATES_G0_G7_STATUS.md` | Fallback continua no KMS; condicionar a extensão/driver e medir antes de qualquer claim. |
| R7-11 | Baixa/Média | parcial | `p3_pass_census.c`, `reports/GLES_AND_RENDER_PASSES.md` | Terminologia e instrumentação melhoraram; contagens são offline/mock e não “passes reais” no hardware. |
| R7-12 | Média/Alta | parcial | `PHASE3_README.md`, `INSTALL_PHASE3.md`, `GATES_G0_G7_STATUS.md`, relatórios | Vários docs reconciliados; `PHASE3_PROFILES_AND_PACKAGING.md` ainda conflita em FPS/default e flags. |
| R7-13 | Baixa | corrigido | `reports/CPU_ARM64_REPORT.md`, `experiments/phase3_cpu/summary.md` | Base comparativa/tamanhos identificados; sem ganho físico. |
| R7-14 | Informativa/Baixa | falso positivo/condicionado | `reports/CLAIMS_VERIFICATION.md`, relatórios de CPU/GLES/pacing | Não foi encontrada dupla contagem material; ressalva de apresentação offline como proxy permanece e não autoriza promoção. |

### R8 — Integração/build/empacotamento

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R8-01 | Alta | corrigido | `pack_phase3.py`, `verify_phase3_zip.py`, `package.sh`; `cbb51fc` | Verificador novo fala closure Phase 3; pacote precisa ser regenerado/verificado do commit exato de release. |
| R8-02 | Média/Alta | parcial | `audit_compat.py`, `verify_phase3_zip.py`, gate G0/G5 | Closure Phase 3 atualizada, mas evidência histórica de auditoria não equivale a auditar novo artefato em todos ambientes. |
| R8-03 | Alta | corrigido | receipt/hash/ELF binding em `pack_phase3.py`, `verify_phase3_zip.py`; `cbb51fc` | Cada ZIP de release deve ser regenerado do HEAD revisado; artefatos anteriores não herdam aprovação. |
| R8-04 | Média | corrigido | `p3_diag.c` e ELF ABI checks em `verify_phase3_zip.py`; `3d5cab9` | Checagem estática atualizada; compatibilidade real com rootfs 0.8.1 continua sem C6. |
| R8-05 | Alta | corrigido | envs separados no GLES e matrix/profile fixtures; `bb8716b` | README atual documenta fallback compat; relatório profiles antigo precisa reconciliação. |
| R8-06 | Média | parcial | `Makefile`, `tests/p3_profiles_*`, `tools/phase3/run_fidelity_gate.sh` | Fixtures já ligadas a targets, mas log de gate completo pode depender de donor/SDK e não foi provado no alvo. |
| R8-07 | Média | corrigido | `run_fidelity_gate.sh`, `native_workspace.py`; `cbb51fc` | BASE_TREE atualizado; ausência donor ainda condiciona a cobertura total. |
| R8-08 | Média | parcial | `build-reference.sh`, `build-all.sh`, relatórios SDK/ABI | Proveniência melhorada, mas SDK/libdrm permanecem dependências externas/localizadas; portabilidade multi-checkout não demonstrada. |
| R8-09 | Baixa | parcial | `p3_profile.c`, launcher, `profile_table.py` | Descrições e seleção melhoraram; chamada runtime/fallback de profile não está integralmente verificada em dispositivo. |
| R8-10 | Baixa | falso positivo/condicionado | `rgds_settings.c`, `p3_profile.c`, `phase3_profiles_*` | Importar `options.txt` antigo pode legitimamente preservar escolha do usuário; não é falha se documentado. “Optimized 1024” precisa evitar sugerir override garantido. |
| R8-11 | Baixa | parcial | `p3_diag.c`, `phase3-launch.sh`, `DIAGNOSTICS_REPORT.md` | Coleta e diretórios documentados, mas logs estruturados e logs de launcher continuam em locais distintos por desenho. |
| R8-12 | Baixa/Média | parcial | `DELIVERABLES_AND_REVIEW_PACKAGE.md`, `pack_phase3.py`, `verify_phase3_zip.py` | Processo novo e artefato verificável; ZIP legado em `dist` não deve ser confundido, e evidência antiga não substitui novo pacote. |

### R9 — BananaOS/launcher

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R9-01 | Crítico/Alto | parcial | loader symbol map + fixtures; `p3_kms.c`, `p3_kms_fixture.c`; `780fd9b` | Corrige nomes, mas KMS real não foi inicializado no aparelho. |
| R9-02 | Alto | parcial | empacotador/verificador Phase 3 e relatórios de deliverables | Ferramentas de pacote corrigidas; ZIP legado e auditorias estáticas não equivalem a release recém-gerado verificado. |
| R9-03 | Médio–Alto | corrigido | `p3_kms_touch_capable`, fixture nega ADC joypad; `acac217` | Falta catálogo de capabilities real do BananaOS. |
| R9-04 | Médio | corrigido | `tools/prep_ui.py`, hints SDL e decode de eventos; `bb8716b` | Fixture/caminho prep é offline; UI de erro no 0.8.1 não foi executada em hardware. |
| R9-05 | Médio | não corrigido/condicionado | `p3_kms.c` `glFinish`/`glFlush`, fence fallback | Continua condicional ao suporte de fence; KMS opt-in, sem medição de G5/C6. |
| R9-06 | Médio, limitação de evidência | não corrigido/condicionado | `reports/SDK_AND_ELF_VALIDATION.md`, ABI verifier | SDK continua subset 0.5.0 incompleto; rootfs real 0.8.1 e glibc alvo não verificados fisicamente. |
| R9-07 | Baixo | corrigido | `port/platform_identity.c`, `tests/platform_identity_fixture.c`; `9560792` | RC `0.8.2-rcN` reconhecido em fixture; sem firmware live. |
| R9-08 | Baixo | parcial | `tools/prep_storage.py`, `tools/prep_ui.py`, reports | Mensagens principais atualizadas; não há prova de toda variante de erro/instalação first-boot. |
| R9-09 | Baixo | parcial | `phase3-launch.sh` hardening; `verify_phase3_zip.py` | Paths/aliases selados e validação de pacote; TOCTOU/argumentos arbitrários e todas as symlinks internas não são formalmente cobertas. |
| R9-10 | Baixo | corrigido | `platform_display.c`/`banana_platform.c`, fixture SDL | Override de joystick aplicado no boot; entrada real ainda C6. |
| R9-11 | Baixo–Médio | não corrigido/condicionado | `p3_present.c` seleção por IDs; `p3_kms.c` config connector | Dedupe corrigida, mas seleção top/bottom por ordem e `BANANA_TOP/DSI-2` não validados no hardware. |

### R10 — Licença, proveniência e pacote

| ID | Severidade original | Status atual | Evidência no HEAD | Resíduo / veredito |
|---|---|---|---|---|
| R10-01 | Crítica | não corrigido/condicionado | `reports/LICENSE_AND_PROVENANCE_STATUS.md`, símbolos ELF/recipe segundo review-10 | Quatro símbolos donor sem autorização permanecem; bloqueio de release público. |
| R10-02 | Crítica | não corrigido/condicionado | `LICENSE`, `THIRD_PARTY_NOTICES.md`, `pack_phase3.py` | Não há licença ampla nem `LICENSE` na closure; decisão legal/humana, não bug técnico. |
| R10-03 | Alta | não corrigido/condicionado | `LICENSE_AND_PROVENANCE_STATUS.md`, metadados recipe e gate G6 | Contratos privados sem aprovação de publicação; exige aprovação ou regeneração da proveniência. |
| R10-04 | Alta para snapshot | não corrigido/condicionado | `git ls-files` e status de licença (review-10) | Arte/capturas/evidências não auditadas integralmente; bloqueia snapshot público, não é achado no ZIP de teste. |
| R10-05 | Média | parcial | `pack_phase3.py`, `verify_phase3_zip.py`, docs INSTALL/README | Estado externo reportado e docs avisam experimental; ZIP não carrega aviso estruturado “não redistribuir” vinculado ao hash. |

## Notas para o lead

- **NOTE-01 — KMS continua em estado “corrigido estaticamente, não validado em runtime”.** A tabela de loader agora mapeia símbolos e o mock testa alguns nomes, mas nenhum teste chama o carregador contra a closure real do rootfs alvo. Recomendação: adicionar fixture que substitua `SDL_LoadFunction` por uma tabela completa realista e anexar `nm -D`/hash do SDK utilizado; manter G5/C6 bloqueado até teste físico autorizado.
- **NOTE-02 — contradição de perfil 1024/60 persiste.** `PHASE3_PROFILES_AND_PACKAGING.md` ainda usa “60 FPS fresh-install default” e chama `optimized` recommended, embora README/INSTALL neguem prova de FPS e perfil runtime deixe shader/texture P3 off. Recomendação: reconciliar os três documentos e remover a promoção de performance sem A/B/C6.
- **NOTE-03 — cobertura no HEAD e árvore de trabalho divergem.** Há alterações de coverage no checkout `repo` que não pertencem a `c7e7a15`; não as tratei como evidência commitada. Recomendação: integrar e revisar coverage/tracker em commit próprio, e refletir status de IDs com fonte reproduzível.

## Veredito global

**Não aprovar KMS para uso no aparelho nem release público.** As correções de código dos achados estruturais R1/R3/R4/R5/R6/R9 são significativas e reduzem os defeitos reportados, mas ainda há gaps de validação e resíduos de lifecycle/fence/hotplug. FID-05, domínio NaN/Inf e vários testes de integração permanecem condicionados. A promoção textual 1024/60 não está fechada. G6 permanece bloqueado pelos achados R10-01/02/03 (e triagem de R10-04); isso é independente de o ZIP passar verificação estrutural.
