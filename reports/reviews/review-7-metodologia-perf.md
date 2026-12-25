# Review 7 — Revisão adversarial independente de metodologia de performance/alegações

- **Data:** 2026-12-25
- **Commit alvo:** `a1928d84240baf640c431e7f19e52470a8fe0677` (branch integrado em `/home/luiz/dev/oot-rgds-phase3/repo`)
- **Escopo auditado:** `repo@a1928d8` (código, Makefile/Makefile.native, scripts, fixtures, `IMPLEMENTATION_TRACKER.md`, `PHASE3_README.md`, `CHECKPOINT.md`, `DECISIONS.md`, `KNOWN_ISSUES.md`, `reports/*.md`, `notes/*.md`, `tools/phase3/*`) e documentos centrais da Fase 2 (`README/EXECUTIVE_SUMMARY/FINAL_VERDICT/ADVERSARIAL_REVIEW/PERFORMANCE_OPPORTUNITIES_R2/KNOWN_UNKNOWNS` em `/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit/`).
- **Natureza:** revisão somente leitura, estática, com conferência de números contra artefatos/testes/fonte e logs locais existentes. Sem SSH, sem rede, sem hardware, sem editar repo/audits/sistema. Não executei `make test`/fixtures para não escrever artefatos no repo; os logs existentes foram usados como evidência quando indicado.
- **Nota de snapshot:** durante a revisão (após `a1928d8`), outro processo avançou o branch com commits `6a83f30`, `912d990`, `f137662` e `1f1ae81` (inclusive a correção de formatação do BIFROST em `6a83f30`). O alvo desta revisão continua sendo **`a1928d8`**; o achado R7-07 refere-se ao conteúdo do commit revisado, e os commits posteriores não foram auditados aqui.

---

## Parecer final

**Veredito: NÃO APROVADO (FAIL) para metodologia de performance/alegações e para o relatório final de cobertura.** O branch não demonstra nenhum ganho físico, FPS ou 60 Hz — e a maior parte dos relatórios técnicos de equipe reconhece isso corretamente — mas há **5 achados de severidade alta** que impedem aceitar as alegações/defaults/cobertura como finais:

1. **R7-01 (alto):** o pacote/perfis promovem **1024×768/60 como default “recommended”/“60 FPS”** a partir de evidência exclusivamente offline, contradizendo a categoria D da Fase 2 e a própria regra de GATES (“nenhum ganho offline promove default ou 60 Hz”), sem rotular C6 nos textos de perfil/instalação.
2. **R7-02 (alto):** `RGDS_P3_SHADER_EXACT=1` ativa **em conjunto** os clamps (R2-035/036) e o bypass de textura constante (`R2-041`), embora `RGDS_P3_TEXTURE_CONST` seja ignorado pelo renderer; o perfil `optimized`/`reference`/`direct_kms`/`diagnostic` fica com o bypass ligado e o `experimental_gles` fica com ambos desligados — o oposto do que os perfis/relatórios descrevem. R2-041 era **P3, “contador/censo antes de implementar”** na Fase 2.
3. **R7-03 (alto):** `IMPLEMENTATION_TRACKER.md` e `reports/PHASE3_COVERAGE.*` são o **checkpoint pré-integração** gerado em `work/wt-tooling` (13:28 local), com **0 IMPLEMENTED / 0 IMPLEMENTED_EXPERIMENTAL / 0 VERIFIED_OFFLINE** e entradas que dizem “não implementado” para código já integrado (KMS, lower, telemetria, shader, FID-16). A cobertura é estruturalmente completa (325 IDs), mas não descreve o branch final; o checker só valida campos/strings e o fixture só testa “325/325”.
4. **R7-04 (alto):** `tools/phase3/run_fidelity_gate.sh:76` ancora `BASE_TREE=97f23445…`, enquanto `tools/native_workspace.py:20` e o donor integrado usam `d39a4971…`; com isso `donor_usable()` falha e os testes donor (`p1_*`, `test-donor-renderer.sh`) são sempre SKIP, mesmo com donor válido. O gate “PASS 21/0/4” não prova a matriz de fidelidade que diz cobrir.
5. **R7-05 (alto):** `make test` passou a chamar `tests/phase3_fid16_fixture.py` e `tests/phase3_fid05_fixture.py` (`Makefile:192-193`), que leem `donor/` — diretório **ignorado** (`.gitignore:2`) e ausente num checkout limpo. O `PHASE3_README.md:99-101` classifica `make test` como “Host offline” sem donor e diz que ausência de donor gera SKIP; na prática o próprio relatório GLES (`reports/GLES_AND_RENDER_PASSES.md:242-249,308-311`) mostra que `make test` para em `phase3_fid16_fixture.py` sem donor.

Além disso: BIFROST com placeholders numéricos no commit (R7-07), oráculo FID-05 alterado para casar com a implementação sem pin externo (R7-08), `-mtune=cortex-a55` promovido a default do `Makefile.native` sem A/B (R7-09), `glFinish`/fence no caminho opt-in KMS sem carve-out explícito frente ao NO-GO R2-112/OP-47 (R7-10), terminologia do censo GLES/D3 imprecisa (R7-11) e documentação extensamente obsoleta/contraditória no HEAD integrado (R7-12).

**O que está correto e deve ser preservado:** não encontrei FPS físico inventado nem trato de resultado offline como físico nos relatórios técnicos de CPU, GLES, shader, áudio, pacing, diagnóstico, KMS/lower, donor/FID ou gates; não encontrei **dupla contagem numérica material** de ganhos (há muitos “não somar”/C6/D4 explícitos; ver R7-14); os números de `CPU_ARM64_REPORT` conferem com `experiments/phase3_cpu/summary.md`, `microkernel_results.txt` e `lto_results.txt`; os 7 valores D4 do fixture mock de `p3_pass_census` conferem com o código/teste; `G7` e `G6` permanecem não aprovados/bloqueados nos documentos principais e o caminho default SDL não foi alterado para KMS. O problema é de **redação, gates, flags/defaults e tracker**, não de alegação física fabricada.

---

## Achados

### R7-01 — “60 FPS fresh-install default” e promoção de 1024×768/60 como recomendado sem C6/A-B

- **Severidade:** Alta
- **Veredito:** Reprovado como redação/promoção; corrigir antes de qualquer release ou chamada de “default recomendado”.
- **Arquivo:linha / commit:** `a1928d8`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:7,14,40-53,203-219`; `port/rgds_settings.c:175-183` (comentário “NATIVE 1024 -- 60 FPS: recommended fresh-install image”); `tools/phase3/README_PHASE3.md:3-13,34-43,74-83`; `tools/phase3/INSTALL_PHASE3.md:40-43,97-99`; `tools/phase3/profile_table.py:40-44`; `tools/phase3/verify_phase3_zip.py:51-56,315`.
- **Evidência/cálculo:**
  - O relatório de perfis intitula a seção 1 como **“NATIVE 1024 — 60 FPS fresh-install default”** (`reports/PHASE3_PROFILES_AND_PACKAGING.md:7`) e `port/rgds_settings.c:178` repete “NATIVE 1024 -- 60 FPS: recommended fresh-install image”. Isso transforma um **alvo de agendamento 60 Hz** (`RGDS_FPS=2`, três poses) em alegação de “60 FPS”.
  - O mesmo relatório admite na §7 que “actual 1024×768/60 FPS … remains open” e que “No public release approval, physical validation or FPS claim is made” (`:205-207,219`), contradizendo o título e o comentário do código.
  - O perfil `optimized` é marcado `recommended: True` e todos os launchers exportam `RGDS_P3_PROFILE`/`RGDS_P3_NATIVE_DEFAULT=1`, fazendo uma instalação limpa do pacote Phase 3 iniciar em 1024×768/60 (`tools/phase3/README_PHASE3.md:3-13,40-43`; `tools/phase3/profile_table.py:40-61`; `INSTALL_PHASE3.md:40-43`).
  - A Fase 2 fixa o oposto: categoria **D — improvável** (`FINAL_VERDICT.md:40`), “**Não prometer FPS/60 Hz** … 1024×768/60 continua não demonstrado” (`FINAL_VERDICT.md:231`), “**1024 é alvo de pesquisa não default**; não alterar main sem decisão de UX” (`PERFORMANCE_OPPORTUNITIES_R2.md:137`, R2-098) e “**nenhum ganho offline (C2/C3/D3/D4) promove default ou 60 Hz**” (`reports/GATES_G0_G7_STATUS.md:29`). Não há A/B físico nem mesmo C6 formalizado nesses documentos de perfis/README/INSTALL.
- **Correção de redação/teste:**
  - Trocar “60 FPS fresh-install default” por “target 60 Hz / 3 poses por update de 20 Hz — **não medido**” e remover “recommended/default” de promoção de performance enquanto G7/A-B não existirem; manter o default antigo (480×360) ou rotular explicitamente o perfil 1024 como experimental opt-in.
  - Adicionar seção **C6** explícita em `PHASE3_PROFILES_AND_PACKAGING.md`, `tools/phase3/README_PHASE3.md` e `INSTALL_PHASE3.md`: “Nenhum FPS/60 Hz físico, pixels, painéis, KMS ou sustentação térmica foram medidos; 1024×768/60 é alvo de pesquisa; o perfil pode não sustentar 3 poses/60 Hz no aparelho”.
  - Ajustar teste/meta: `p3_profiles_*` deve validar que o pacote não anuncia “FPS” medido e que a promoção de default é uma decisão explícita, não inferida de flags de scheduling.
- **Veredito:** **FAIL** — alegação de FPS e promoção de default sem evidência física, com contradição interna e ausência de C6 na peça que mais expõe o usuário.

---

### R7-02 — `RGDS_P3_TEXTURE_CONST` é ignorado; `RGDS_P3_SHADER_EXACT=1` liga o bypass de textura constante junto com os clamps; perfil “optimized” ativa R2-041 sem censo

- **Severidade:** Alta
- **Veredito:** Reprovado; corrigir flags/perfis/testes e voltar R2-041 a opt-in separado.
- **Arquivo:linha / commit:** `a1928d8`; `port/gfx_rgds_gles.c:1227-1232`; `port/rgds_texture_resources.c:123`; `port/rgds_settings.c:150-155`; `port/p3_profile.c:13-40`; `tools/phase3/profile_table.py:40-87`; `tools/phase3/launchers/Ocarina of Time - Optimized 1024.sh:8-9`; `tools/phase3/launchers/Ocarina of Time - Experimental GLES.sh:8-9`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:48-50`; `reports/SHADER_OPTIMIZATION_REPORT.md:12-15,21,36-37,57-58`.
- **Evidência/cálculo:**
  - O renderer lê **somente** `RGDS_P3_SHADER_EXACT` (`port/gfx_rgds_gles.c:1227`): se `"1"`, `s.shader_exact = RGDS_SHADER_EXACT_ALL` e em seguida `textures.constant_bypass_enabled = !!s.shader_exact` (`:1229`). `RGDS_P3_TEXTURE_CONST` não aparece em nenhum consumidor de runtime de `port/*.c` (só na consulta `rgds_settings_effective`, em `rgds_settings.c:151`, e em `p3_profile`/scripts/launchers).
  - Consequência real dos perfis exportados:
    - `optimized` (`SHADER_EXACT=1`, `TEXTURE_CONST=0`) → **clamps exatos ON + bypass de textura constante ON**.
    - `reference`, `direct_kms`, `diagnostic` (`SHADER_EXACT=1`, `TEXTURE_CONST=0`) → idem, apesar de “Reference 1024 (exact)” sugerir caminho de referência.
    - `experimental_gles`, `max_experimental` (`SHADER_EXACT=0`, `TEXTURE_CONST=1`) → **ambos OFF** (não fazem o caminho experimental de textura que o nome/descrição promete).
  - `rgds_settings_effective()` (`port/rgds_settings.c:154-155`) calcula `effects_exact=1` para `optimized` (ignorando que o bypass experimental está ON) e `effects_exact=0` para `experimental_gles` (embora o runtime esteja no caminho baseline). Os testes `tests/p3_profiles_settings_fixture.py:166,174` e `tests/p3_profiles_module_fixture.py:104-107` validam apenas o texto/ENV, não o consumo real no GLES.
  - A Fase 2 classifica R2-041 como **“Contador/censo antes de implementar; P3”** (`PERFORMANCE_OPPORTUNITIES_R2.md:80`) e o próprio `SHADER_OPTIMIZATION_REPORT.md:37,121` diz que “Prevalência real de cenas não foi medida” e “sem censo”. Portanto, colocar `SHADER_EXACT=1` no perfil recomendado promove na prática um experimento sem censo/A-B e mistura dois ganhos (clamps D1 + bypass) sob um único rótulo “exact effects path”.
- **Correção de redação/teste:**
  - Implementar consumo separado de `RGDS_P3_TEXTURE_CONST` (ou remover a flag do contrato e da tabela de perfis); decidir explicitamente a matriz: `optimized` deve ter clamps ON e bypass OFF (`constant_bypass_enabled=0`), `experimental_gles` deve ligar apenas o que for opt-in; `rgds_settings_effective` deve refletir o estado real.
  - Adicionar fixture de integração que compile/linke `gfx_rgds_gles.c` + `rgds_texture_resources.c` (ou exponha getters de estado de perfil) e verifique o valor efetivo de `constant_bypass_enabled`/shader exact por perfil; hoje os testes só verificam strings de launcher.
  - Corrigir `reports/PHASE3_PROFILES_AND_PACKAGING.md:48-50,65-67` e `tools/phase3/README_PHASE3.md:37-43` para a semântica real; atualizar R2-041 no tracker como experimental separado (não default) e remover `RGDS_P3_TEXTURE_CONST` das afirmações de “inert até integração” ou implementá-la.
- **Veredito:** **FAIL** — o relatório descreve uma flag que o código ignora e o perfil recomendado liga um experimento P3 (bypass de textura constante) sem censo/A-B.

---

### R7-03 — `IMPLEMENTATION_TRACKER.md` e `PHASE3_COVERAGE.*` são checkpoints pré-integração; 0 estados implementados, linhas negam código integrado; PASS é apenas validação de schema

- **Severidade:** Alta
- **Veredito:** Reprovado como tracker final/cobertura final; reapresentar após atualização pós-integração.
- **Arquivo:linha / commit:** `a1928d8`; `IMPLEMENTATION_TRACKER.md:3,5-7,11-22,43,58,65,74,80,110,242`; `reports/PHASE3_COVERAGE.md:3-7,13-20`; `reports/phase3_coverage.json` (campo `tracker=/home/luiz/dev/oot-rgds-phase3/work/wt-tooling/IMPLEMENTATION_TRACKER.md`, `generated_at=2026-12-25T16:28:07Z`); `tools/check_phase3_coverage.py:145-225`; `tests/phase3_tooling_fixture.py:153-159`.
- **Evidência/cálculo:**
  - O tracker foi gerado às 13:28 (antes dos commits de integração de KMS/runtime/shaders/profiles/donor, que vão até 13:57 em `a1928d8`) e ainda se identifica como “checkpoint inicial da equipe Tooling… branch p3/tooling” (`IMPLEMENTATION_TRACKER.md:3`).
  - Contagem lida do CSV/JSON do próprio commit: **325 linhas**, 0 `IMPLEMENTED`, 0 `IMPLEMENTED_EXPERIMENTAL`, 0 `VERIFIED_OFFLINE`; 87 `PREEXISTING`, 147 `NEEDS_HARDWARE`, 43 `REJECTED`, 22 `BLOCKED_EXTERNAL`, 20 `PARTIALLY_VERIFIED`, 5 `NOT_APPLICABLE`, 1 `SUPERSEDED`; `status_fase3`: 220 `PENDENTE`, 8 `EM_ANDAMENTO`, 12 `AGUARDA_INTEGRACAO`, 85 `NAO_SE_APLICA`.
  - Contradições diretas com o código/relatórios do mesmo commit (amostras):
    - `R2-019` (`IMPLEMENTATION_TRACKER.md:58`) diz “não implementado”/`NEEDS_HARDWARE`/`PENDENTE`, mas `port/p3_kms.c`, `port/p3_present.c`, `port/platform_display.c` e `reports/DIRECT_SCANOUT_IMPLEMENTATION.md` existem e estão em `Makefile.native:108` (opt-in `RGDS_DISPLAY_KMS=1`).
    - `R2-026` (`:65`) diz “não implementado” para lower independente, existindo `p3_kms_present_lower`/scanout lower e `reports/INDEPENDENT_LOWER_SCREEN.md`.
    - `R2-035` (`:74`) diz “não implementada neste branch”, mas `port/rgds_shader_source.c`/`rgds_cc9_analysis.h`/`gfx_rgds_gles.c` implementam o perfil opt-in e `reports/SHADER_OPTIMIZATION_REPORT.md` o documenta.
    - `R2-041` (`:80`) diz “não implementado”, mas `port/rgds_texture_resources.c:123`/`gfx_rgds_gles.c:1229` implementam o bypass opt-in (com o problema de acoplamento de R7-02).
    - `R2-071` (`:110`) diz “gate/buffer não implementados”, mas `port/banana_audio.c:20-31,133-145`, `port/runtime_telemetry.c:22-31` e `port/p3_gate.h` implementam o gate `RGDS_P3_TELEMETRY` (`reports/AUDIO_OPTIMIZATION_REPORT.md`, `reports/DIAGNOSTICS_REPORT.md`).
    - `FID-16` (`:242`) diz “E/F não implementados na branch”, mas `native-base.diff` inclui `fid16_safety.h`/`zbuffer.c`/`z_kankyo.c`/`z_lights.c` e `reports/FID16_STATUS.md`/`reports/FIDELITY_REPORT.md` reportam E+F concluídos; `FID-05` segue `BLOCKED_EXTERNAL` apesar de `tests/phase3_fid05_fixture.py` e da decisão de oráculo em `FIDELITY_REPORT.md`.
  - `reports/PHASE3_COVERAGE.md:3-4` aponta tracker em `.../work/wt-tooling/...` (worktree antigo) e foi gerado antes da integração; o conteúdo de `reports/phase3_coverage.json` confirma `generated_at=2026-12-25T16:28:07Z`.
  - O checker não valida verdade semântica: `tools/check_phase3_coverage.py:156-225` só testa regex de commit/placeholder/status/justificativa; `tests/phase3_tooling_fixture.py:153-159` chama o checker no tracker real e só verifica `returncode == 0` e `"325/325" in stdout`. Assim, `PASS 325/325` é consistência formal de schema, não prova de que estados/commits/evidências refletem o branch.
- **Correção de redação/teste:**
  - Atualizar o tracker no HEAD integrado para cada equipe/ID: `IMPLEMENTED_EXPERIMENTAL` para código opt-in com teste (R2-019/026/035/036/041/071 etc., com commit real e limitação C6), `PARTIALLY_VERIFIED`/`PREEXISTING` onde falta validação, mantendo `NEEDS_HARDWARE`/`BLOCKED_EXTERNAL`/`REJECTED` onde cabem; nunca usar `IMPLEMENTED` para default não validado.
  - Regenerar `PHASE3_COVERAGE.{md,json,csv}` a partir de `repo` (não `wt-tooling`), após o tracker; atualizar `IMPLEMENTATION_TRACKER.md` timestamp/branch e remover “o lead fará…” se for entrega final.
  - Fortalecer fixture/checker: verificar que `Commit` existe no histórico/árvore (ou é `base:187bb92`), que evidência citada existe para linhas `impl=OK/EXPERIMENTAL`, e adicionar caso negativo de linha “não implementado” contradizendo arquivo presente no HEAD; pelo menos documentar que o PASS é estrutural.
- **Veredito:** **FAIL** — cobertura formal 325/325 correta na contagem de IDs (R2 130, OP 47, FID 16, EQ 8, ADV 11, RT-I 13, RT-P 12, RT-C 27, LIC 8, U2 45, G 8), **sem inflação**, mas **desatualizada e contraditória** com o branch integrado, sem atualização final.

---

### R7-04 — `run_fidelity_gate.sh` usa `BASE_TREE` obsoleto (`97f…` vs `d39…`) e pula sempre os testes donor; “PASS 21/0/4” não prova a matriz de fidelidade

- **Severidade:** Alta
- **Veredito:** Reprovado como gate de fidelidade final; corrigir e reexecutar com donor real.
- **Arquivo:linha / commit:** `a1928d8`; `tools/phase3/run_fidelity_gate.sh:76,85-87,130-165`; `tools/native_workspace.py:20`; `reports/DECISIONS.md:29`; `KNOWN_ISSUES.md:5`; `reports/BUILD_REPORT.md:58`; `reports/FIDELITY_REPORT.md:79-87`; `reports/GATES_G0_G7_STATUS.md:12-16,68`; `a1928d8` donor `git -C donor write-tree` = `d39a497172a977b08415267a320190f54729fa52`.
- **Evidência/cálculo:**
  - `run_fidelity_gate.sh:76` fixa `BASE_TREE=97f23445d370e9279d7ff03d760adc7039143870`; `donor_usable()` (`:85`) executa `git -C "$DONOR" diff --exit-code --quiet "$BASE_TREE" --`. O donor pinado (`HEAD=2e5f5864…`) tem árvore `d39a4971…` conforme `tools/native_workspace.py:20` e `git -C donor write-tree`; `git -C donor diff --exit-code --quiet 97f… --` retorna `rc=1`, enquanto contra `d39a…` retorna `rc=0`. Logo **todo** run sem `--skip-donor-tests` ainda marca os 3 `p1_*` + `test-donor-renderer.sh` como SKIP com motivo “donor modificado por outra frente”, apesar de o donor estar na árvore revisada atual.
  - `DECISIONS.md:29` e `KNOWN_ISSUES.md:5`/`BUILD_REPORT.md:58` repetem `BASE_TREE=97f…` e “FID-16 em staging”, contradizendo `reports/FIDELITY_REPORT.md:79-87`/`FID16_STATUS.md:74-87` que atualizaram o contrato para `d39a…`.
  - Mesmo corrigindo o `BASE_TREE`, o gate só descobre `tests/phase3_*.py|.sh` (`run_fidelity_gate.sh:220-229`). Não executa `tests/p3_profiles_{settings,module,launcher,package}_fixture.py`, `tests/p3_diag_tools_fixture.py`, `tools/phase3/test_shaders.py`, `tools/phase3/test_diag.sh` ou `tools/phase3/kms_check.sh` (esses só são chamados por alvos separados do Makefile; ver R7-06). Portanto os “21 PASS” (log `fidelity-gate-20261225-132511` citado em `BUILD_REPORT.md:43,57-59`) não representam toda a matriz Phase 3 e não cobrem os testes donor.
- **Correção de redação/teste:**
  - Derivar `BASE_TREE` de `tools/native_workspace.py` (`d39a4971…`) ou atualizar a constante e os comentários/logs; atualizar `DECISIONS.md`, `KNOWN_ISSUES.md`, `BUILD_REPORT.md` e `GATES` para citar `d39a…`.
  - Rodar `bash tools/phase3/run_fidelity_gate.sh --strict` em checkout/workspace com donor pinado na `BASE_TREE` atual, anexar resultados PASS/FAIL/SKIP por script e os logs; só então afirmar “gate de fidelidade verde”.
  - Incluir explicitamente no gate os scripts `p3_*`/`tools/phase3/test_diag.sh`/`test_shaders.py`/`kms_check.sh` (ou chamar `make test-all`) e registrar no JSON quais fixtures rodaram.
- **Veredito:** **FAIL** — gate atual não usa o contrato do donor integrado e não prova o que diz cobrir.

---

### R7-05 — `make test` depende de `donor/` ignorado/ausente em checkout limpo; README chama de “host offline” e diz que donor ausente faz SKIP

- **Severidade:** Alta
- **Veredito:** Reprovado como alegação de `make test` offline/reproduzível sem donor; corrigir Makefile/fixtures/documentação.
- **Arquivo:linha / commit:** `a1928d8`; `Makefile:192-193`; `tests/phase3_fid16_fixture.py:16,31-40,95-118`; `tests/phase3_fid05_fixture.py:17,29-45,55-56`; `.gitignore:2` (`/donor/`); `PHASE3_README.md:17,95-101`; `DECISIONS.md:35`; `reports/GLES_AND_RENDER_PASSES.md:242-249,308-311`; `CHECKPOINT.md:11`; `KNOWN_ISSUES.md:12`.
- **Evidência/cálculo:**
  - `git show 187bb92:Makefile` não tinha `phase3_fid*` no alvo `test`; no HEAD `Makefile:192-193` executa `python3 tests/phase3_fid16_fixture.py` e `python3 tests/phase3_fid05_fixture.py` incondicionalmente. Os dois scripts abrem `ROOT/"donor"` (por exemplo `phase3_fid16_fixture.py:31-38` lê `include/fid16_safety.h`, `src/code/z_play.c`, `src/buffers/zbuffer.c`; `phase3_fid05_fixture.py:29` lê `donor/port/src/gfx/gfx_pc.c`), e `donor/` está em `.gitignore:2` (`/donor/`) e não é rastreado (`git ls-files donor` vazio). Num clone/worktree limpo sem donor, `make test` falha nesses scripts (não há SKIP/guard).
  - O próprio `reports/GLES_AND_RENDER_PASSES.md:242-249,308-311` registra que num worktree novo sem o `donor/` o `make test` parou em `phase3_fid16_fixture.py`; isso confirma o problema. `CHECKPOINT.md:11` e `BUILD_REPORT.md:40` apresentam `make test` PASS 173 no worktree que tinha donor local; `KNOWN_ISSUES.md:2` também confirma que o donor é compartilhado/ausente em checkout.
  - `PHASE3_README.md:99-101` afirma que o perfil “Host offline” roda `make test` requerendo somente host `cc/make/python/SDL` e que “Donor/ROM ausente” o gate registra `SKIP`; isso é falso para `make test` e para o gate (`make-test` é passo do gate e falharia antes dos SKIPs donor). `DECISIONS.md:35`/`PHASE3_README.md:17` também dizem que `make test` não foi modificado, mas as linhas 192-193 foram adicionadas no integrado.
- **Correção de redação/teste:**
  - Tornar `phase3_fid16_fixture.py`/`phase3_fid05_fixture.py` condicionais no Makefile: se `donor/`/arquivos ausentes, imprimir `SKIP` explícito e retornar 0 (ou falhar só com `PHASE3_STRICT=1`), como já feito nos alvos de gate; alternativamente mover esses fixtures para um alvo `test-donor`/perfil donor e deixar `make test` realmente host-only.
  - Adicionar um teste em checkout limpo (sem donor) que rode `make test` e verifique SKIP/rc esperado; documentar em `PHASE3_README.md` que `make test` atual exige donor ou que foi corrigido, e atualizar `DECISIONS.md:35`/`PHASE3_README.md:17` para refletir o alvo `test` final.
- **Veredito:** **FAIL** — a afirmação de `make test` host-offline sem donor não é verdadeira no HEAD; um CI/checkout limpo quebra antes de qualquer teste de performance.

---

### R7-06 — Cobertura de alvos/fixtures e contagem de PASS inconsistentes: perfis/diag/test_shaders fora do gate; `test-renderer` imprime SKIP após rodar pass census; 170/173/177 PASS misturados

- **Severidade:** Média/Alta
- **Veredito:** Corrigir integração dos testes e normalizar relatórios; o “gate unificado” atual não cobre toda a Fase III.
- **Arquivo:linha / commit:** `a1928d8`; `Makefile:275-290,323-334,337-355,372-373`; `tools/phase3/run_fidelity_gate.sh:220-229`; `tests/p3_diag_tools_fixture.py`; `tests/p3_profiles_settings_fixture.py`, `p3_profiles_module_fixture.py`, `p3_profiles_launcher_fixture.py`, `p3_profiles_package_fixture.py`; `reports/GLES_AND_RENDER_PASSES.md:225-236,242-249`; `CHECKPOINT.md:11`; `KNOWN_ISSUES.md:12`; `reports/BASELINE_REPORT.md:57`; `reports/BUILD_REPORT.md:40,45-50`.
- **Evidência/cálculo:**
  - `Makefile:281-289` executa `tests/phase3_pass_census_fixture.py`, mas não seta `found=1`; em seguida `found` permanece 0 no loop `tests/phase3_*render*` (o nome `phase3_pass_census_fixture.py` não casa com `*render*`) e imprime `SKIP: nenhum tests/phase3_*render*.{py,sh} presente` **depois** de ter rodado o fixture. Isso torna o status do alvo ambíguo/enganoso.
  - Não há alvo no `Makefile` que rode `tests/p3_profiles_*_fixture.py` nem `tests/p3_diag_tools_fixture.py`; `run_fidelity_gate.sh:220-229` só roda `tests/phase3_*.{py,sh}` e portanto também não os executa. `make test-all` (`Makefile:372`) lista os alvos `test-*`, mas estes não incluem `p3_profiles_*`; `test-audio` chama `tools/phase3/test_diag.sh` (bom), `test-shaders` chama `tools/phase3/test_shaders.py` (bom) e `test-kms-mock` chama `tools/phase3/kms_check.sh:326` (bom), mas o gate de fidelidade não chama nenhum desses caminhos. Os logs `fidelity-gate-20261225-132511.log/json` citados em `BUILD_REPORT` listam 21 PASS sem `test_shaders.py`, `test_diag.sh`, `kms_check.sh` ou `p3_profiles_*`.
  - Contagem de PASS: no log baseline real `logs/baseline-host-test.log` há 542 linhas, **170 linhas `PASS:`** e **173 ocorrências de substring `PASS`**; `reports/BASELINE_REPORT.md:57` e `CHECKPOINT.md:11` dizem “173 PASS”, enquanto `KNOWN_ISSUES.md:12` diz “170 linhas PASS” (correto para `PASS:`). No integrado `logs/integration-host-test-1.log`/`host-test-after-tune.log` há 177 substrings `PASS` e 174 `PASS:`. Sem definir a métrica, os números são incomparáveis; os relatórios não registram o HEAD nem a lista de fixtures que passou/faltou.
  - `reports/GLES...:242-249` ainda relata execução em worktree antigo/base `91594e7` e “148 PASS até fid16”; `GATES_G0_G7_STATUS.md:12` diz “não existe alvo literal make test-fidelity” (existe desde o commit de tooling) e base `187bb92` sem integração; isso não é só desatualização histórica: aparece no HEAD como status/report listado na entrega.
- **Correção de redação/teste:**
  - No Makefile, setar `found=1` ao rodar `phase3_pass_census_fixture.py`; adicionar alvos/linhas para `p3_profiles_*`, `p3_diag_tools_fixture.py` e/ou incluir todos no `run_fidelity_gate.sh`/`test-all`; ou declarar explicitamente esses alvos como “não cobertos por make test-all” com comando de execução separado.
  - Normalizar contagem de PASS como `grep -c 'PASS:'` (ou melhor, por fixture/exit code), gerar log fresco no HEAD e atualizar `BASELINE_REPORT`, `CHECKPOINT`, `KNOWN_ISSUES`, `BUILD_REPORT`, `GATES` e `GLES` com o mesmo critério; separar datas/commits históricos dos resultados finais.
  - Adicionar teste que verifique que todo script `tests/p3_*` e `tools/phase3/test_*`/`kms_check.sh` é executado por pelo menos um alvo/gate, ou que o relatório de cobertura liste explicitamente os que não são.
- **Veredito:** **FAIL parcial** para “gate unificado/contagem” — a cobertura de testes é incompleta e os números de PASS não são consistentes.

---

### R7-07 — `BIFROST_ISA_COMPARISON.md` no commit `a1928d8` contém placeholders numéricos `+d`/`+.3f` (bug de formatação em `shader_isa.py`)

- **Severidade:** Média
- **Veredito:** Corrigir e recommitar; no commit revisado os deltas agregados estão inválidos/ausentes (correção existe só como alteração não commitada no worktree).
- **Arquivo:linha / commit:** `a1928d8`; `reports/BIFROST_ISA_COMPARISON.md:22-24,66` (no HEAD); `tools/phase3/shader_isa.py:420-426` (no HEAD).
- **Evidência/cálculo:**
  - `git show a1928d8:reports/BIFROST_ISA_COMPARISON.md` linhas 22-24 mostram literalmente:
    - `point`: `Δinst +d, Δtuples +d, Δclauses +d, Δcycles_modelo +.3f, ΔQW +d, Δbin +d B ... Δ%main +d`;
    - `final` e `all` idem; linha 66: `Δclauses soma em all = +d, ΔTEXS = +d`.
  - Causa no mesmo commit: `tools/phase3/shader_isa.py:423-424` `def delta(v, fmt="+d"): return fmt.format(v)`. Como `fmt` não contém `{}`/`{0}`, `str.format` devolve o próprio literal `"+d"` (ou `"+.3f"`), em vez de `format(v, fmt)`.
  - Em commit posterior fora do alvo (`6a83f30`, após `a1928d8`), a correção foi aplicada (`format(v, fmt)` e relatório regenerado com valores coerentes: `point` Δinst -40, `all` Δinst -112, coerente com as somas da tabela 3594→3482; `cycles_modelo` 95.083→92.000 = -3.083). Mas isso não está em `a1928d8`; o commit revisado continua com o relatório defeituoso.
  - As tabelas por variante (linhas 14-19) e por programa (linhas 30+) estão preenchidas e são coerentes entre si; o defeito é nos summaries “Mudanças vs baseline” e na frase de `all`—que são justamente as alegações agregadas de D3/D5.
- **Correção de redação/teste:**
  - Commitar a correção `format(v, fmt)`, regenerar `reports/BIFROST_ISA_COMPARISON.md` e `SHADER_OPTIMIZATION_REPORT.md` (se afetado), e adicionar asserção em `tools/phase3/test_shaders.py`/gerador que rejeite tokens `+d`/`+.3f` ou placeholders não resolvidos; verificar que os deltas batem com a diferença das colunas da tabela.
  - Enquanto não recommitado, não citar os deltas agregados do relatório como evidência; citar apenas a tabela por variante ou o JSON gerado.
- **Veredito:** **FAIL no commit a1928d8** — números agregados inválidos; correção já ensaiada no worktree precisa ser commitada e testada.

---

### R7-08 — Oráculo FID-05 alterado para casar com a implementação; teste exaustivo prova autoconsistência, não oráculo externo; frase “nenhum teste antigo ajustado” é falsa

- **Severidade:** Média
- **Veredito:** Qualificar claims/status de FID-05; manter bloqueio até pin externo; corrigir afirmação em `FIDELITY_REPORT`.
- **Arquivo:linha / commit:** `a1928d8` (commit `553f8c6`); `reports/FIDELITY_REPORT.md:49-60,91-95,116-117`; `tests/donor_renderer_fixture.c:1523-1525`; `tests/phase3_fid05_fixture.py:25-45`; `tests/phase3_fid05_ci_decode_fixture.c:1-6,11-13,19-23`; `port/rgds_texture_key.h:72-83`; Fase 2 `PERFORMANCE_OPPORTUNITIES_R2.md:46` (R2-007).
- **Evidência/cálculo:**
  - `FIDELITY_REPORT.md:53-56` decide manter a replicação `(v<<3)|(v>>2)` e admite que “um pin externo independente (Miyoo/ParaLLEl) com licença/proveniência registrada ainda é recomendável antes de declarar fidelidade visual”; mas `:57-58` informa que o oráculo de colisão foi alinhado à mesma fórmula, e `:94-95` afirma “**Nenhum teste antigo foi afrouxado ou ajustado para mascarar regressão**”. A segunda frase é factualmente falsa: o commit `553f8c6` alterou `tests/donor_renderer_fixture.c:1525` de `(v*255+15)/31` para `(v<<3)|(v>>2)` (diferença de 1 LSB em 15/32 níveis), ajustando o teste existente à escolha de implementação.
  - `tests/phase3_fid05_ci_decode_fixture.c:11-13` define `expand5` igual à produção e testa o helper contra essa mesma expectativa; `tests/phase3_fid05_fixture.py:29-43` só procura strings no helper/donor e verifica que `expand_collision5` também usa replicação — é prova de **consistência interna/regressão**, não de que a N64/RDP ou um oracle independente usa replicação.
  - A Fase 2 exigia “Escolher oráculo pinado (Miyoo/RDP/ParaLLEl com licença), teste exaustivo 0..31, eliminar tolerância ≤3 e `expand_collision5` divergente” (`PERFORMANCE_OPPORTUNITIES_R2.md:46`); o tracker do commit mantém `FID-05`/`R2-007` em `BLOCKED_EXTERNAL`/`PENDENTE`, o que é coerente com a falta de pin externo — mas `FIDELITY_REPORT` e o nome/PASS do fixture podem ser lidos como resolução. A escolha aritmética (replicação) é razoável, mas não é evidência independente.
- **Correção de redação/teste:**
  - Substituir “Nenhum teste antigo foi afrouxado ou ajustado” por “o oráculo de colisão existente foi deliberadamente alterado de arredondamento para replicação, alinhando o fixture à decisão de implementação; isso não constitui oráculo externo independente”.
  - Renomear/clarificar os PASS como “self-consistency of shared CI helper and collision fixture (floor-divergent levels=15/32)” e manter `FID-05` `BLOCKED_EXTERNAL` até pin/captura externa licenciada; adicionar ao teste a documentação explícita de que `expand5` é a hipótese, não a referência independente. Não usar o fixture como prova D2/D1 de fidelidade Mali/retail.
- **Veredito:** **FAIL de metodologia de oráculo** — teste circular/ajustado; report precisa de redação honesta e status bloqueado até oráculo independente.

---

### R7-09 — `-mtune=cortex-a55` promovido a default do `Makefile.native` sem A/B; documentos e `INTEGRATION_FLAGS` continuam dizendo que Makefile não foi alterado/flag não adicionada

- **Severidade:** Média
- **Veredito:** Corrigir governança/default ou documentar explicitamente decisão e limpeza; não é alegação de FPS, mas é promoção de default experimental sem A/B.
- **Arquivo:linha / commit:** `a1928d8` (commit `b3a5048`); `Makefile.native:19-20,51-54`; `reports/CPU_ARM64_REPORT.md:5,294-301,303-342,385-394`; `reports/INTEGRATION_FLAGS.md:21`; `DECISIONS.md:37`; `notes/cpu-arm64-phase3.md:5,45-56`; Fase 2 `PERFORMANCE_OPPORTUNITIES_R2.md:112` (R2-073).
- **Evidência/cálculo:**
  - `Makefile.native:20` agora define `TUNE ?= -mtune=cortex-a55` e o aplica a `GAME_FLAGS`/`HOST_FLAGS` (`:51,54`) — alteração do commit `b3a5048`. `reports/CPU_ARM64_REPORT.md:294-301` diz “flag aprovada como default experimental … **Não há alegação de ganho de FPS/tempo**; a promoção de performance exige A/B no ELF completo no aparelho”; `:334-336` alerta que “objetos existentes não registram flags como dependência do Makefile… Rebuild limpo obrigatório”.
  - A Fase 2 classifica R2-073 como “**A/B `-mtune` no ELF**; `-Os` só experimento; P2”, limitação “sem ELF completo” (`PERFORMANCE_OPPORTUNITIES_R2.md:112`). Não há A/B nem nova evidência no branch integrado (o build `build-experimental-20261225-135731.log` usa `-mtune=cortex-a55`, mas só compila/linka; não mede tempo/p95/p99 no aparelho).
  - Documentos do mesmo HEAD ficam contraditórios: `reports/INTEGRATION_FLAGS.md:21` lista “Flags de build atuais (preservar): `ARCH := -march=armv8-a`; `OPT := ...`” e não menciona `TUNE`/`-mtune`; `DECISIONS.md:37` também omite `TUNE`; `notes/cpu-arm64-phase3.md:5` afirma “`Makefile.native` intacto”; `reports/CPU_ARM64_REPORT.md:5` diz “`Makefile.native` não editado”. Além disso `Makefile.native` não tem dependência de flags: um `make` incremental após a mudança pode misturar objetos com `-mtune` e sem; `build-experimental.sh` só remove build com `--clean` explícito (e `build-reference.sh` idem), não há carimbo/hash de flags no diretório.
- **Correção de redação/teste:**
  - Ou manter `TUNE ?=` **vazio por padrão** (flag opt-in) até o A/B pareado no ELF/aparelho, ou registrar explicitamente no `DECISIONS.md`/`INTEGRATION_FLAGS.md`/README que o default experimental mudou em `b3a5048`, com rollback (`make TUNE=`) e obrigatoriedade de rebuild limpo.
  - Adicionar carimbo/hash de flags no build (ex.: arquivo `.flags` dependência dos objetos) ou forçar `--clean` nos scripts/CI; atualizar `reports/CPU_ARM64_REPORT.md:5,303` e `notes/cpu-arm64-phase3.md:5` para refletir que o Makefile integrado tem `TUNE`.
  - Não apresentar o build integrado como validação de performance de `-mtune` (continua D5/C6/D7).
- **Veredito:** **FAIL parcial de governança/default** — sem alegação falsa de FPS, mas promoção de default de compilador sem A/B e com docs/clean-build inconsistentes.

---

### R7-10 — KMS opt-in usa `IN_FENCE_FD` e `glFinish` no caminho de flip, contra NO-GO de sync no hot path; carve-out não está explícito e greps de GATES são da base

- **Severidade:** Média
- **Veredito:** Condicional/aceitável apenas como experimento opt-in se o carve-out e a limitação C6 forem explícitos; corrigir docs/testes estáticos; não contar como ganho.
- **Arquivo:linha / commit:** `a1928d8`; `port/p3_kms.c:922-923,1030-1044,1341,1414`; `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:116-119,145-148,292-318`; `DECISIONS.md:49-50`; `reports/GATES_G0_G7_STATUS.md:16`; `reports/evidence/g5_static_greps.txt`; Fase 2 `PERFORMANCE_OPPORTUNITIES_R2.md:158-161` (R2-112/115), `KNOWN_UNKNOWNS.md:646-670` (vetos #20/#23).
- **Evidência/cálculo:**
  - `port/p3_kms.c:1030-1044`: quando `EGL_ANDROID_native_fence_sync`/`IN_FENCE_FD` estão expostos cria sync nativo e `glFlush` + `eglDupNativeFenceFDANDROID`; quando não, chama `glFinish()` e incrementa `glfinish_fallback` (`:1041-1043`). `make_fence_fd` é chamado em `present_upper_slot` (`:1341`) e `p3_kms_present_lower` (`:1414`) a cada flip. O relatório descreve isso corretamente e marca tudo como opt-in/C6 (`DIRECT...:116-119,145-148,312-318`), mas `DECISIONS.md:50` afirma resolutamente “fila >1/`glFinish`/fences no hot path NO-GO” e `GATES_G0_G7_STATUS.md:16` lista `glFinish/glFlush/fences` entre proibições verificadas por `reports/evidence/g5_static_greps.txt` — que foi gerado apenas sobre a base `187bb92`, sem `port/p3_kms.c`.
  - A própria Fase 2 reconhece `IN_FENCE_FD` como requisito P1 a validar, com A/B `fence × glFinish × baseline` (`PERFORMANCE_OPPORTUNITIES_R2.md:60-61`), e KMS como hipótese opt-in condicional a A/B (`FINAL_VERDICT.md` §4). Portanto a implementação opt-in não viola necessariamente o NO-GO do caminho default SDL, mas o texto atual é ambíguo/omisso: não há frase “esta exceção é restrita ao backend KMS opt-in (`RGDS_DISPLAY_KMS=1`), nunca ao caminho SDL/default; `glFinish` fallback é custo de sincronização não medido (C6), não ganho”. Também não há medição de `glfinish_fallback`/stalls/skew nem validação de `IN_FENCE_FD` no aparelho.
- **Correção de redação/teste:**
  - Em `DIRECT_SCANOUT_IMPLEMENTATION.md`, `DECISIONS.md` e `GATES`, adicionar carve-out explícito: “R2-112/OP-47 continuam NO-GO no caminho SDL/default e como otimização de throughput; o backend KMS opt-in de pesquisa usa fence/`glFinish` apenas para correção de ordem/scanout, e o fallback `glFinish` deve ser medido/contabilizado (C6) e nunca apresentado como ganho”.
  - Reexecutar greps estáticos no HEAD incluindo `port/p3_kms.c`/`p3_present.c`, classificando as ocorrências como exceção opt-in; adicionar fixture/contador verificando que `RGDS_DISPLAY_KMS` ausente não chama `glFinish`/`make_fence_fd`; documentar que `glFinish` no KMS é limitação de robustez a validar no aparelho.
- **Veredito:** **Parcial/condicional** — não é violação do default SDL, mas o relatório de GATES/NO-GO está enganoso se lido como cobrindo o candidato integrado; falta carve-out e medição C6.

---

### R7-11 — Terminologia do censo GLES (“real passes/tiles”), contagem de `ActiveTexture` e valores “exatos” vs asserts `>=` precisam de precisão

- **Severidade:** Baixa/Média
- **Veredito:** Ajustar redação/afirmações; o disclaimer D4 não medido está correto e deve permanecer.
- **Arquivo:linha / commit:** `a1928d8`; `reports/GLES_AND_RENDER_PASSES.md:3-4,13,33-38,164-172,228-236,242-249,287-303`; `port/p3_pass_census.c:1-20,140-170,310-390`; `tests/phase3_pass_census_fixture.py:189-214`; `tests/p3_pass_census_fixture.c:299-305`.
- **Evidência/cálculo:**
  - `reports/GLES...:13` chama “**Censo real de passes/tiles em GLES**”, mas o módulo é contabilidade CPU-side de hooks/GL calls (`port/p3_pass_census.c`: `note_pass_begin`, `note_bind`, `note_draw`; não interroga GPU/tiles; a própria §7 `:289-303` diz “sem hardware … contador de … overdraw” e “`fbo_binds` é contagem de chamadas GL, não submits/jobs Mesa”). Deve dizer “censo CPU-side de passes/chamadas GL registradas” e não sugerir tiles/fragmentos físicos.
  - `reports/GLES...:33-38`: “Em compose empilhado de 2 camadas isso reduz 2 chamadas para 1”. O código anterior (`bind()`) fazia `ActiveTexture + BindTexture` por camada (4 chamadas GL para 2 camadas); o novo (`compose_layer` + um `ActiveTexture` no escopo) faz 1 `ActiveTexture` + 2 `BindTexture` = 3 chamadas GL. Se a métrica é **chamadas `ActiveTexture`**, 2→1; se é chamadas GL totais, 4→3 (economia de 1 chamada, não “2 para 1”). A §4.1 `:171` já diz “1 ActiveTexture por escopo”; explicitar “1 `ActiveTexture` (e 1 chamada GL total) poupada em compose empilhado de 2 camadas; scanout de 1 camada inalterado (1 chamada)”.
  - `reports/GLES...:233-236` afirma valores exatos “8 passes, `upper=3`/`upper_lazy=1`, `canonical=2`, …, `draws=5`, `geometry_clears=5`, `depth_discards=3`, `reads=307200 B`” como “confere JSON final”. O fixture C mock (`tests/p3_pass_census_fixture.c:299-305`) de fato fixa D4/contadores exatos, mas o fixture GLES real (`tests/phase3_pass_census_fixture.py:190-214`) usa asserções mínimas: `passes.total >= 8`, `upper >= 3`, `canonical >= 2`, `draws.total >= 4`, `depth_discards >= 3`, `geometry_clears >= 5`, `lazy.deferred/materialized >= 1`. Os valores exatos do relatório são de uma execução específica (worktree base `91594e7`, `:3-4`), não garantidos pelo assert; se o objetivo é contrato de regressão, fixar asserts exatos ou declarar “observado nesta execução; fixture assegura mínimos/invariantes”.
  - O relatório está correto ao marcar todos os `*_model_bytes_d4` como **D4/NOT measured** (`:25-27,292-295`) e ao dizer que não mede GPU/FPS; não remover esses disclaimers. `model_bytes_d4` do fixture mock confere com `tests/p3_pass_census_fixture.c:299-305` e com `reports/GLES...:124-127` (7 valores exatos), então não há erro aritmético nesses D4; é rotulagem de “exato/real” e base antiga.
- **Correção de redação/teste:**
  - Renomear “Censo real de passes/tiles” → “Censo opt-in CPU-side de passes/FBO/GL calls (não mede tiles/GPU)”; ajustar frase de `ActiveTexture` para a métrica explícita; atualizar §5 para “execução do worktree `wt-passes`/base `91594e7`” ou reexecutar no HEAD e anexar valores/limites; opcionalmente fortalecer asserts GLES exatos dos invariantes que se quer congelar.
  - Manter D4/DISCLAIMER e `NOT measured` como están; adicionar teste que verifique que o relatório não use “real”/“medido” para bytes D4 (ou revise texto).
- **Veredito:** **FAIL baixo/médio de precisão** — não é ganho físico inventado, mas o texto superdimensiona o que o censo mede e os asserts não fixam os números declarados.

---

### R7-12 — Documentação final do HEAD integrado está extensamente desatualizada/contraditória (escopo, integração, build, flags, base, contagem de PASS)

- **Severidade:** Média/Alta (honestidade de claims/cobertura)
- **Veredito:** Atualizar todos os documentos de topo/integração para o estado real de `a1928d8`; separar claramente relatórios históricos de worktree dos resultados finais.
- **Arquivo:linha / commit:** `a1928d8`; `PHASE3_README.md:3-4,12,17,36,43,99-103`; `CHECKPOINT.md:11,15,18,20,28-34`; `DECISIONS.md:29,35-37`; `KNOWN_ISSUES.md:5-13`; `reports/BUILD_REPORT.md:4,34,40,43,50-53,58,61-66`; `reports/INTEGRATION_FLAGS.md:3-5,16-22,50-54,68-75`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:65-67,138-149,203-212`; `reports/DIAGNOSTICS_REPORT.md:68-74`; `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:249-265`; `reports/GLES_AND_RENDER_PASSES.md:3-4,242-249,264-285`; `reports/GATES_G0_G7_STATUS.md:3,12-16,68`; `reports/CPU_ARM64_REPORT.md:5,303`; `notes/cpu-arm64-phase3.md:5`; `tools/phase3/verify_phase3_zip.py:51-56,315`; `reports/BASELINE_REPORT.md:57`; `KNOWN_ISSUES.md:12`.
- **Evidência/cálculo:**
  - `PHASE3_README.md:3-4` ainda se apresenta como branch `p3/tooling`/worktree `wt-tooling` e afirma “**Nenhum código de outro subsistema foi editado** (donor, KMS, runtime, shaders, profiles… intactos)”. No commit `a1928d8`, `git diff --name-status 187bb92..a1928d8` mostra 161 arquivos, incluindo `port/p3_kms.c`, `port/p3_present.c`, `port/p3_diag.c`, alterações em `port/gfx_rgds_gles.c`, `port/banana_audio.c`, `port/banana_game_loop.c`, `port/banana_platform.c`, `port/platform_display.c`, `port/rgds_settings.c`, `port/rgds_shader_source.c`, `port/rgds_texture_resources.c`, `Makefile.native` e `tools/pack_phase3.py` — a frase é falsa no HEAD.
  - `INTEGRATION_FLAGS.md:3-5` diz que o worktree não editou outros subsistemas/hooks vazios; `KNOWN_ISSUES.md:5-10` lista donor sujo, build não reexecutado, `tools/pack_phase3.py` inexistente e fixtures ausentes; `BUILD_REPORT.md:4,34,50-53,65-66` diz build real não rodado/pack_phase3 ausente/fixtures ausentes; `PHASE3_PROFILES...:65-67,203-212` diz KMS/shader flags “inert until integrated”, pacote usando runtime baseline e `p3_profile.c` fora do Makefile; `DIAGNOSTICS_REPORT.md:68-74` diz integração não aplicada; `DIRECT...:249-265` diz módulos KMS fora do Makefile; `GLES...:264-285` diz `p3_pass_census` precisa ser ligado pelo lead; `GATES...:3,12-16,68` avalia base `187bb92` sem integração e “não existe make test-fidelity”. Todas essas afirmações são contraditas pelo próprio HEAD: `tools/pack_phase3.py` existe; `Makefile.native:108` inclui `p3_profile p3_diag p3_present p3_kms p3_pass_census`; `Makefile.native:53` define `-DRGDS_P3_KMS=1`; `Makefile:229-230` tem `check-phase3-coverage`; `Makefile:232` tem `test-fidelity`; fixtures `tests/p3_*` e `tests/phase3_*` existem; `reports/FIDELITY_REPORT`/`FID16_STATUS` atualizaram `BASE_TREE` para `d39a…`.
  - `tools/phase3/verify_phase3_zip.py:51-56,315` grava `planned_flags: ["RGDS_DISPLAY_KMS","RGDS_P3_SHADER_EXACT","RGDS_P3_TEXTURE_CONST"]` no relatório de verificação do pacote, apesar de KMS/shader já terem consumidores integrados; `profiles.json`/README ainda tratam flags como “planned/inert”.
  - Contagem de PASS: `CHECKPOINT.md:11` diz `make test` worktree “173 linhas PASS”; `KNOWN_ISSUES.md:12` diz baseline 173 e worktree “170 linhas PASS”; `reports/BASELINE_REPORT.md:57` diz 173 PASS. Nos logs: `logs/baseline-host-test.log` tem 170 linhas `PASS:` (173 se contar substring `PASS`); `logs/integration-host-test-1.log`/`host-test-after-tune.log` (pós-integração, workspace) têm 174 `PASS:`/177 substring. Sem normalização, os números não são auditáveis; os relatórios não citam o HEAD atual nem o log final integrado.
  - `CPU_ARM64_REPORT.md:5,303`/`notes/cpu-arm64-phase3.md:5` dizem `Makefile.native` intacto/não editado, mas `b3a5048` o alterou (`Makefile.native:20,51,54`); ver R7-09.
- **Correção de redação/teste:**
  - Reescrever `PHASE3_README`, `CHECKPOINT`, `KNOWN_ISSUES`, `INTEGRATION_FLAGS`, `BUILD_REPORT`, `GATES_G0_G7_STATUS` para o estado final do HEAD integrado: listar módulos/commits integrados, remover “não editado/ausente/inert/não integrado”, apontar `reports/*` como históricos do worktree de origem com data/base quando for o caso, e registrar os logs/hashes/execuções frescas do HEAD.
  - Atualizar `verify_phase3_zip.py`/`pack_phase3.py`/README para o estado real das flags (consumidas ou inertes, com nome/limitação), remover `planned_flags` ou renomeá-las para “experimental_opt_in_flags” com status real.
  - Normalizar PASS em todos os relatórios (definir `PASS:` lines; atualizar `BASELINE_REPORT`, `CHECKPOINT`, `KNOWN_ISSUES`, `BUILD_REPORT`, `GATES`, `GLES`); anexar log final integrado e data/HEAD.
- **Veredito:** **FAIL de honestidade/atualidade do relatório final** — não há evidência de medição física falsa, mas o conjunto de documentos do HEAD contradiz o próprio código/commits e induz o leitor a estado pré-integração.

---

### R7-13 — Mistura de métricas `size_text` × `.text` nas porcentagens resumidas de `CPU_ARM64_REPORT`

- **Severidade:** Baixa
- **Veredito:** Corrigir rótulo; números conferem com os artefatos, mas a frase associa percentuais de `size_text` a `.text`.
- **Arquivo:linha / commit:** `a1928d8`; `reports/CPU_ARM64_REPORT.md:29-37,115-128,136-139`; `experiments/phase3_cpu/summary.md` e `size_matrix.csv`.
- **Evidência/cálculo:**
  - `CPU_ARM64_REPORT.md:30-31` escreve “Reduz muito o código (total `.text` dos núcleos `-23,65%`; painel `-32,48%`, donor GBI `-20,09%`, áudio microcode `-16,76%`)” e `:36-37` “`.text` dos núcleos `+59,15%`; donor `gfx_pc` `+68,59%`, painel `+87,79%`, áudio microcode `+146,99%`”. As porcentagens por módulo vêm da tabela `:115-128`, cuja métrica é `size_text` (campo `text` do GNU `size`, incluindo `.rodata*`/`.eh_frame`): ex. `rgds_panel` 35.866→24.218 = -32,48% e 35.866→67.354 = +87,79%; já `.text` total 129.512→98.888 = -23,65% e →206.112 = +59,15%. As somas conferem com `experiments/phase3_cpu/summary.md` (TOTAL size_text 154.593→119.734→232.905; TOTAL text 129.512→98.888→206.112), mas o texto deve dizer “`size_text` por módulo; `.text` total dos núcleos” em vez de apresentar tudo como `.text`.
  - Verificação dos demais números: `CPU_ARM64_REPORT` §5 LTO 101.878/63.908 vs 101.190/62.748 confere com `experiments/phase3_cpu/lto_results.txt`; §6 microkernels PASS 8 formatos/64 trials/200k etc e benchmarks `25.984,3 ns/task`, `3,2 ns`, `0,5 ns`, `2,43 ns` conferem com `microkernel_results.txt` (com QEMU/TGC claramente rotulado; `~214/209 µs`, `33 ns`, `22–33 ns` idem); §3.1 `+0,60%`/`+0,52%` e `-23,65%/-22,55%` conferem; não há erro aritmético relevante.
- **Correção de redação/teste:** Qualificar cada percentual com a métrica (`size_text` ou `.text`); se desejado, tabela por módulo com ambas as colunas; teste/script que gere o texto a partir do CSV com nome da métrica. Não alterar conclusão qualitativa (sem alegação de tempo A55).
- **Veredito:** **PASS com ressalva de rótulo** — números verificados, redação do resumo imprecisa.

---

### R7-14 — Verificação de duplicação/dupla contagem e de apresentação de modelo como físico (sem achado material, com ressalvas)

- **Severidade:** Informativa / Baixa
- **Veredito:** **PASS** para disciplina anti-duplicação e não-físico nos relatórios técnicos; ressalvas estão em R7-01/R7-02/R7-11.
- **Arquivo:linha / commit:** `a1928d8`; `reports/CPU_ARM64_REPORT.md:280,367`; `reports/GLES_AND_RENDER_PASSES.md:172,198,289-295`; `reports/AUDIO_OPTIMIZATION_REPORT.md:24,28,59`; `reports/FRAME_PACING_REPORT.md:5,21-25,59-63`; `reports/DIAGNOSTICS_REPORT.md:76-78`; `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:5-9,312-318`; `reports/INDEPENDENT_LOWER_SCREEN.md:196-200`; `reports/SHADER_OPTIMIZATION_REPORT.md:5-8,119-125`; `reports/BIFROST_ISA_COMPARISON.md:4,62,65-68`; `PERFORMANCE_OPPORTUNITIES_R2.md:15-30` (metodologia anti-duplicação) e `KNOWN_UNKNOWNS.md:654-670` (vetos).
- **Evidência/cálculo:**
  - Não há soma material de ganhos incompatíveis: `CPU_ARM64_REPORT.md:280,367` explicitamente agrupa telemetria áudio/render/GBI em um gate e diz “**não somar ganhos**”; `GLES` trata `ActiveTexture` como D3 estático e não FPS/GPU, e bytes D4 explicitamente “NÃO medidos”; `AUDIO` limita o gate ao áudio/telemetria proprietário, marco C6 não medido e “não garantir FPS”; `FRAME` não emite FPS físico (`physical_flips=null`) e diz `host_swap_hz` não é flip; `DIRECT`/`INDEP` não publicam banda/FPS medidos e alertam “não somar com clear/invalidate”; `SHADER`/`BIFROST` marcam `cycles_modelo` como modelo/harness e dizem que ganho no Mali não é medido; `DECISIONS.md:49-50` mantém “não somar”/NO-GO.
  - As ressalvas: `PHASE3_PROFILES_AND_PACKAGING.md` agrega `RGDS_P3_SHADER_EXACT=1` + `RGDS_P2_GPU_PROBE=exact` num “optimized exact effects path” sem decompor que isso inclui R2-041 (ver R7-02) e promove default/título 60 FPS (R7-01); `GLES` usa “censo real de passes/tiles” (R7-11). Não encontrei “3,20××1,47×” somado nem reivindicação de FPS físico nos relatórios técnicos.
  - Cobertura de C6 nos relatórios: presente de forma explícita em `CPU` (`:10,12-15,383-402`), `SHADER` (`:5-8,119-125`, sem literal “C6” mas “não é Mali/não mede hardware”), `GLES` (`:5-9,289-303`), `AUDIO` (`:5,55-59`), `FRAME` (`:5,57-63`), `DIAGNOSTICS` (`:5,76-78`), `DIRECT` (`:5-9,292-318`), `INDEPENDENT_LOWER` (`:5-7,180-200`), `FIDELITY_REPORT`/`FID16_STATUS` (`:5,27,95-102`), `GATES` (`:3-5,20-29`), `BANANAOS` (`:70`), `BASELINE` §5; **falta** rótulo/limitação C6 explícita em `PHASE3_PROFILES_AND_PACKAGING.md`/`tools/phase3/README_PHASE3.md`/`INSTALL_PHASE3.md` (além do título/“recommended”) — coberto em R7-01/R7-12. Relatórios de tooling/licença (`BUILD_REPORT`, `INTEGRATION_FLAGS`, `LICENSE`) não fazem alegação de performance, então não exigem C6 operacional, mas `BUILD_REPORT`/`INTEGRATION_FLAGS` estão desatualizados (R7-12).
- **Correção de redação/teste:** Manter as cláusulas “não somar”/D4 “NOT measured”/C6 nas revisões futuras; corrigir os bundles de perfil (R7-02) e acrescentar C6 explícito nos perfis/README/INSTALL (R7-01). Adicionar ao gate de docs uma verificação simples de que relatórios que citam `FPS`, `60 Hz`, `default`, `ganho` também contenham “não medido/C6/NÃO é medição” ou referência C6.
- **Veredito:** **PASS** de dupla contagem/modelo-como-físico (fora das ressalvas R7-01/R7-02/R7-11).

---

## Notas de verificação por critério solicitado

| Critério | Resultado resumido |
|---|---|
| Alegações de ganho/FPS/tempo | Relatórios técnicos não afirmam FPS/ms físicos; **exceção alta**: `PHASE3_PROFILES`/`INSTALL` “60 FPS fresh-install default”/recommended e `rgds_settings.c` comentário “60 FPS” (R7-01); CPU/SHADER/GLES/BIFROST/DIRECT/AUDIO/FRAME mantêm D3/D4/D5/C6 claros. |
| Distinção C1/C2/C3/C6 e D1–D7 | Correta e explícita na maioria (CPU, GLES, SHADER, AUDIO, FRAME, DIAG, KMS, lower, FID, gates, BANANAOS); `PHASE3_PROFILES`/README/INSTALL não rotulam C6; `GLES` chama censo CPU-side de “real passes/tiles”; `BIFROST` e `SHADER` marcam `cycles_modelo` como modelo (OK). |
| Números relatório × código/testes × Fase 2 | CPU/summary/microkernel/LTO conferem; pass-census D4 fixture confere; BIFROST tabela confere, mas summaries do commit a1928d8 têm placeholders (R7-07); `-mtune` default contradiz docs (R7-09); GLES asserts `>=` vs “exatos” (R7-11); FID-05 oracle circular (R7-08); Fase 2 categoria D/NO-GOs largely preserved exceto R2-041/R2-098 (R7-01/R7-02). |
| Offline/estático/modelado apresentado como físico | Não nos relatórios técnicos; `D4 NOT measured`, `qemu≠A55`, `llvmpipe≠Mali`, `host_swap≠flip`, `C6 unmeasured` são frequentes e corretos. **Exceção:** perfis “60 FPS”/default (R7-01); KMS `glFinish`/fence é física-dependente e bem marcado C6, mas falta carve-out NO-GO (R7-10). |
| `make test`/fixtures provam o que dizem | `make test` depende de donor ignorado (R7-05); fidelity gate BASE_TREE obsoleto pula donor (R7-04); gate não roda p3_profiles/test_shaders/test_diag/kms_check (R7-06); pass-census `found` fica 0 e imprime SKIP (R7-06); FID-05 self-consistency (R7-08); fixture asserts não fixam números GLES exatos (R7-11). |
| Duplicação/dupla contagem de ganhos | Nenhuma soma indevida material; `CPU/AUDIO/GLES/KMS/SHADER` explicitam “não somar”/D4/“não medir”; única agregação problemática é o bundle de perfil `optimized` (`SHADER_EXACT`+constant bypass) sem separar (R7-02) — ver R7-14. |
| Tracker cobre 130 R2 / OP-47 / etc. sem inflação | Sim estruturalmente: 325 IDs = 130 R2 +47 OP +16 FID +8 EQ +11 ADV +13 RT-I +12 RT-P +27 RT-C +8 LIC +45 U2 +8 G, 0 ausências/duplicatas; **sem inflação**, mas 0 IMPLEMENTED/VERIFIED_OFFLINE e entradas desatualizadas/contraditórias; `PHASE3_COVERAGE` PASS é só schema e gerado em `wt-tooling` (R7-03). |
| Oportunidades refutadas/NO-GO respeitadas | Default SDL preservado: mediump/RGBA8UI default/bilinear/VOP2/prepass/occlusion/HZ/visibility/threads/rewrite/PBO default/fila>1/catch-up/budget default não foram ligados; FID-16 B/D não implementados; C apenas não implementada; G6/G7 não aprovados. **Ressalvas:** R2-041 (P3 “censo antes”) foi efetivamente ligado no perfil recomendado via `SHADER_EXACT=1` (R7-02); `-mtune` default promovido sem A/B (R7-09); KMS opt-in usa `glFinish`/fences sem carve-out explícito do NO-GO R2-112/OP-47 (R7-10); `1024/60` default promovido sem A-B (R7-01). |
| Relatório de cobertura/claims honesto | `PHASE3_COVERAGE` honesto sobre schema, mas não sobre estado do HEAD (R7-03); relatórios técnicos honestos sobre limites C6/D4 (bom); `PHASE3_README`/`BUILD_REPORT`/`KNOWN_ISSUES`/`GATES`/profiles/GLES/etc. são checkpoints pré-integração e enganam no HEAD (R7-12); `FIDELITY_REPORT` frase “nenhum teste ajustado” falsa (R7-08); BIFROST defeituoso no commit (R7-07). |
| Limitação C6 registrada | Registrada explicitamente na maioria dos relatórios técnicos (ver R7-14); **ausente** como seção/classificação em perfis/README/INSTALL e no título “60 FPS” (R7-01/R7-12). Nada físico executado; G7 não aprovado. |

---

## Conclusão

O branch integrado `a1928d8` **não** tem base metodológica para aprovar alegações de performance, promoção de default 1024×768/60, “60 FPS” ou cobertura final de tracker enquanto R7-01..R7-05/R7-07..R7-12 não forem corrigidos. As equipes técnicas fizeram, em grande parte, trabalho honesto de evidência offline com D1/D2/D3/D4/D5/C6 explícitos e sem dupla contagem; o que falta é **fechar a integração documental/verificação**: atualizar tracker/coverage no HEAD, corrigir `BASE_TREE`/gate e dependência de donor no `make test`, separar as flags de shader/constante e não promover defaults/promessas de FPS sem C6/A-B, e commitar a correção do relatório BIFROST. O parecer permanece **FAIL / requer correções** para a Fase III 7/10 (metodologia de performance/alegações).
