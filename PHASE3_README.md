# Fase III — estado integrado e reprodução

**Branch experimental:** `p3/finalreports`, snapshot `501cdf5` sobre baseline `187bb92`. Runtime linkado em `9f0ce05`; build ARM64, ELF selado e ZIP experimental final disponíveis. Não é release estável nem autorização de publicação.

## Visão geral

A Fase III reúne otimizações e instrumentação com SDL como caminho de referência, além de perfis opt-in para shader/GLES e apresentação KMS. Preserva o renderer GBI/GLES, a lógica de 20 Hz, saves existentes e o contrato ROM-free do pacote. As alterações experimentais permanecem desativáveis; resultados offline não comprovam comportamento ou desempenho no RG DS Plus.

| Área | O que há | Evidência principal |
|---|---|---|
| Baseline e build | Ferramentas de bootstrap/build/gates, contrato ROM-free e baseline de referência | `reports/BASELINE_REPORT.md`, `reports/BUILD_REPORT.md` |
| Perfis e coexistência | seis launchers, default novo para instalação Phase 3 e isolamento dos dados estáveis | `reports/PHASE3_PROFILES_AND_PACKAGING.md` |
| Shaders/GLES | caminhos exatos opt-in, medições/ISA offline, censo de passes opt-in e deduplicação segura de estado | `reports/SHADER_OPTIMIZATION_REPORT.md`, `reports/BIFROST_ISA_COMPARISON.md`, `reports/GLES_AND_RENDER_PASSES.md` |
| Apresentação | backend KMS/DRM opt-in, com SDL mantido como fallback | `reports/DIRECT_SCANOUT_IMPLEMENTATION.md`, `reports/INDEPENDENT_LOWER_SCREEN.md` |
| Runtime | diagnóstico/telemetria, pacing, áudio e CPU/ARM64 avaliados em host/estática | relatórios correspondentes abaixo |
| Gates e compatibilidade | validação offline parcial; G6 bloqueado e G7 não executado | `reports/GATES_G0_G7_STATUS.md`, `reports/BANANAOS_COMPATIBILITY.md` |

### Perfis e launchers

Os perfis são conjuntos fixos (não combinações arbitrárias). Todos selecionam 1024×768, alvo de apresentação 60 Hz, lógica 20 Hz e 3 poses por atualização quando a instalação é nova. Isso é uma configuração-alvo, **não** uma medição nem promessa de 60 FPS físicos. Em RG DS Original, 1024×768 é mascarado e o fallback de plataforma entra; a preferência gravada não é reescrita.

| Perfil / launcher | Uso e ressalvas |
|---|---|
| **Optimized 1024** | Recomendado para avaliação; SDL, áudio-first ON, budget preditivo OFF e GPU probe exato; **todos os flags P3 de shader/textura/KMS off**. |
| **Reference 1024** | Controle de referência; SDL, áudio-first OFF, budget ON e toggles explícitos de clear/depth/raw registers; flags P3 off. |
| **Experimental GLES** | Opt-in; `RGDS_P3_SHADER_EXACT=1` (clamps exatos CC9, domínio finito) + `RGDS_P3_TEXTURE_CONST=1` (bypass de textura constante). |
| **Direct KMS** | Opt-in KMS/lower com shader/textura off; retorna ao SDL apenas no código de saída dedicado de falha de backend (77), sem loop. |
| **Max Experimental** | Opt-in máximo compatível: KMS + flags de shader/textura experimental + budget preditivo. |
| **Diagnostic** | SDL com tracing e coleta limitada de logs de texto; shader/textura off; não inclui ROM, saves, cache ou credenciais. |

Fonte da tabela e dos valores exatos: `tools/phase3/profile_table.py`, launchers e `tools/phase3/README_PHASE3.md`. A variável `RGDS_P3_PASS_CENSUS=1` ativa o censo opt-in; por padrão não acrescenta esse trabalho ao hot path. Diagnóstico, shader exato e KMS têm limites descritos nos relatórios: não confundir flag/configuração com aprovação física.

## Execução e reprodução no host

Trabalhe no checkout experimental. Os scripts abaixo usam Bash e ferramentas já presentes no ambiente; não instalam SDKs nem acessam rede:

```bash
make test
python3 tests/p3_profiles_settings_fixture.py
python3 tests/p3_profiles_module_fixture.py
python3 tests/p3_profiles_launcher_fixture.py
python3 tests/p3_profiles_package_fixture.py
python3 tests/phase3_pass_census_fixture.py
python3 tools/phase3/test_shaders.py
bash tools/phase3/test_diag.sh
python3 tools/check_phase3_coverage.py \
  --tracker IMPLEMENTATION_TRACKER.md --reports-dir reports
```

Alvos agregados disponíveis incluem `make test-fidelity`, `make test-shaders`, `make test-audio`, `make test-renderer`, `make test-replay`, `make test-presentation`, `make test-kms-mock`, `make test-sanitizers` e `make test-all`. Consulte `reports/BUILD_REPORT.md` e os relatórios individuais antes de interpretar PASS/SKIP; ausência de fixture pode produzir SKIP. Execução final integrada: `make test-all` RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS` no log (make test isolado: 175 PASS), 0 FAIL/ERROR em `logs/final-test-all-2.log`. Execuções anteriores falharam em fixtures/gates específicos antes das correções; consulte o relatório de build e não misture snapshots. Para criar build ARM64, consulte `tools/phase3/INSTALL_PHASE3.md` e use checkout/donor e plan apropriados. Não execute `--clean` em árvore compartilhada sem confirmar o alvo.

**Há build ARM64 final e ZIP Phase 3 experimental verificado.** Runtime linkado: 58.944.728 B, SHA-256 `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`; ELF selado SHA-256 `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`. Identidade e limitações em `reports/SDK_AND_ELF_VALIDATION.md`. Para reproduzir/verificar:

```bash
python3 tools/phase3/pack_phase3.py \
  --runtime /path/to/final-runtime.fixed \
  --link-report /path/to/final-link-report.json \
  --strip /path/to/aarch64-linux-strip \
  --runtime-basis phase3-runtime \
  --output /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-build-report.json
python3 tools/phase3/verify_phase3_zip.py \
  /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-verify-report.json
```

Com alternativa de entrada já selada, `pack_phase3.py --elf game.elf --recipe recipe.json ...` também está disponível. ZIP final: `dist/oot-rgds-plus-1024-phase3-experimental.zip`, SHA-256 `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`. O ZIP reference legado `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4` é baseline 187bb92, não instalar como Phase 3.

## Instalação, coexistência e rollback

Veja `INSTALL.md` (resumo de distribuição) e `tools/phase3/INSTALL_PHASE3.md` (procedimento detalhado). O pacote pretendido instala ao lado de `oot-rgds-plus/`, em pasta própria `oot-rgds-plus-1024-phase3/`. Stable não é destino de escrita. ROM compatível do usuário é necessária no primeiro preparo; o ZIP não deve conter ROM, saves ou cache. Em primeiro uso, a integração pode semear cópias dos saves/config estáveis se a árvore experimental ainda não tiver estado; estado experimental existente nunca deve ser sobrescrito. Faça backup independente antes da instalação.

Rollback: sair do jogo e abrir o launcher estável; para abandonar apenas a experiência, preservar/backup dos dados experimentais e remover a pasta experimental. Não sincronize saves de volta automaticamente nem rode duas instâncias no mesmo diretório. Erros de ROM/cache devem ser resolvidos pelo fluxo de preparação, sem apagar saves.

## Limites e próximos passos

- **G6 bloqueado:** licença/proveniência e decisão de publicação não resolvidas. ROM-free não equivale a licença.
- **G7 não executado:** não houve validação no aparelho, SSH, flip físico nem campanha de FPS. 60 Hz/1024×768 é alvo, sem alegação de 60 FPS.
- Rootfs do SDK local é subset v0.5.0 e incompleto; não é rootfs BananaOS v0.8.1. Compilar/validar ABI offline não substitui teste contra firmware real.
- Build/ZIP final existem e passaram auditoria estrutural; não há runtime reconstruction verificada nem execução física.
- FID-16 e equivalência completa devem ser julgados pelo relatório/gate aplicável, sem generalizar PASS de fixture para equivalência do jogo inteiro.
- KMS, lower independente, sensores/touch, suspend/resume, sincronização de painéis e rendimento sustentado dependem de evidência no hardware.

### Mapa de evidências

- Base/compatibilidade/SDK: `reports/BASELINE_REPORT.md`, `reports/SDK_AND_ELF_VALIDATION.md`, `reports/BANANAOS_COMPATIBILITY.md`
- Gates e tracker: `reports/GATES_G0_G7_STATUS.md`, `reports/PHASE3_COVERAGE.md`, `IMPLEMENTATION_TRACKER.md`
- Fidelidade/FID-16: `reports/FIDELITY_REPORT.md`, `reports/FID16_STATUS.md`
- Shaders/ISA/render passes: `reports/SHADER_OPTIMIZATION_REPORT.md`, `reports/BIFROST_ISA_COMPARISON.md`, `reports/GLES_AND_RENDER_PASSES.md`
- KMS/lower: `reports/DIRECT_SCANOUT_IMPLEMENTATION.md`, `reports/INDEPENDENT_LOWER_SCREEN.md`
- Runtime: `reports/DIAGNOSTICS_REPORT.md`, `reports/FRAME_PACING_REPORT.md`, `reports/AUDIO_OPTIMIZATION_REPORT.md`, `reports/CPU_ARM64_REPORT.md`
- Build/pacote/flags: `reports/BUILD_REPORT.md`, `reports/PHASE3_PROFILES_AND_PACKAGING.md`, `reports/INTEGRATION_FLAGS.md`
- G6: `reports/LICENSE_AND_PROVENANCE_STATUS.md`

O checkpoint retomável está em `CHECKPOINT.md`; decisões e limites em `DECISIONS.md` e `KNOWN_ISSUES.md`.
