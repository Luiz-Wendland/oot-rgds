# Revisão adversarial 8/10 — Integração, build, pacote, instalação e regressões

**Data:** 2026-12-25 · **Objeto:** branch integrado `/home/luiz/dev/oot-rgds-phase3/repo`, commit **`a1928d8`** (`p3-integration: link pass census module and run its renderer fixture`), com inspeção de `Makefile`, `Makefile.native`, `tools/phase3/*`, `tools/run-oot-banana.sh` (não alterado), `port/rgds_settings.*`, `port/p3_profile.*`, `tools/phase3/phase3-launch.sh`, `coexist.py`, `pack_phase3.py`, `verify_phase3_zip.py`, fixtures `tests/p3_*`/`tests/phase3_*`, relatórios, logs e artefatos em `dist/` e `work/`.

**Método/limites:** somente leitura no repo/donor/audits/sistema; sem hardware, SSH ou rede. Foram executados testes host que só escrevem em diretório temporário e inspeções `readelf`/ZIP. **Nota de concorrência:** durante esta revisão outra sessão avançou o HEAD para `6a83f30`/`1f1ae81` e criou `work/test-pack-integration-3.{zip,report.json,verify.json}` (14:03). Os achados abaixo são ancorados em `a1928d8`; o pacote `integration-3` (source_commit `a1928d8`, ELF sha `a65709…`) também foi inspecionado e confirma os achados de empacotamento/ELF.

## Resumo dos achados

| ID | Severidade | Tema | Veredito curto |
|---|---|---|---|
| R8-01 | **Alta** | `package.sh` chama `verify-package.sh` incompatível com o ZIP Fase 3 | Fluxo oficial de pacote falha sempre após gerar o ZIP |
| R8-02 | **Média/Alta** | `audit_compat.py` não conhece o layout Fase 3 | Auditoria G0/G5 reprova o pacote Fase 3 válido |
| R8-03 | **Alta** | Proveniência do pacote: receipt ancestral e `--elf` sem vínculo | Runtime antigo/baseline pode ser aceito como Fase 3 no HEAD |
| R8-04 | **Média** | Regressão de glibc para `GLIBC_2.38` + verificador não checa glibc/interp | Docs dizem máx. 2.34; combinado real é 2.38 |
| R8-05 | **Alta** | `RGDS_P3_TEXTURE_CONST` é inerte e `constant_bypass` é derivado de `SHADER_EXACT` | Flags dos perfis não fazem o que os nomes/docs dizem |
| R8-06 | **Média** | Fixtures `p3_profiles_*` não estão ligadas a Makefile/gate | Regressões de perfis/empacotamento não são gateadas |
| R8-07 | **Média** | `run_fidelity_gate.sh` com `BASE_TREE` antiga (`97f23445…`) | SKIP permanente nos 4 testes de donor, mesmo com donor correto (`d39a497…`) |
| R8-08 | **Média** | Reproducibilidade/portabilidade do build | Caminho `sdk/libdrm` e SDK hardcoded; donor não verificado contra BASE_TREE; `build-reference` pode compilar HEAD |
| R8-09 | **Baixa** | `p3_profile` linkado sem chamador; fallback “legacy” vs “optimized” | Código morto no runtime e inconsistência de log |
| R8-10 | **Baixa** | Default 1024/60 não vale se `options.txt` for importado do estável | Comportamento documentado, mas contradiz o rótulo “Optimized 1024” |
| R8-11 | **Baixa** | Dois diretórios de diagnóstico (`logs/diagnostic` × `logs/diagnostics`) | Launcher coleta só logs de launch; JSONL do `p3_diag` fica de fora da doc |
| R8-12 | **Baixa** | Docs/relatórios/artefatos estagnados e exemplo Makefile inválido | Promessas e evidências desatualizadas; ZIP antigo ainda em `work/` |

**O que passou (verificado):**
- Build experimental limpo no `a1928d8` (`logs/build-experimental-20261225-135731.log`): `BUILD_RC=0`, 771 objetos, `runtime.fixed` sha `5d56f2f9…`, link report coerente (`source_commit=a1928d8`, contratos iguais aos da baseline). `-mtune=cortex-a55` está só em `TUNE` (sobrescrevível); ELF continua `e_flags=0`, AArch64 base.
- ELF do runtime atual e do pacote `integration-3`: ELF64 LE AArch64 `ET_EXEC`, `DT_NEEDED` exatamente `ld-linux-aarch64.so.1`, `libSDL2-2.0.so.0`, `libc.so.6`, `libm.so.6`; sem RPATH/RUNPATH/SONAME, interpreter `/lib/ld-linux-aarch64.so.1`, sem paths do host no ELF selado.
- `verify_phase3_zip.py` aceita `work/test-pack-integration-1.zip` e `work/test-pack-integration-3.zip` (RC 0): 40 arquivos/2 diretórios, 6 launchers 755, `game.elf`/core/coexist 755, docs/prep/recipe 644, recipe/runtime hash e trust/rebuild conferem; extração com espaços passa.
- Fixtures host executadas nesta revisão (fora do Makefile): `tests/p3_profiles_settings_fixture.py` PASS, `tests/p3_profiles_module_fixture.py` PASS, `tests/p3_profiles_launcher_fixture.py` PASS, `tests/p3_profiles_package_fixture.py` PASS (inclui fluxo real `prep_ui.py` sem ROM/ROM errada e rejeição de 6 tipos de tamper).
- `bash -n` dos launchers/core/scripts e `py_compile` dos scripts Python do pacote: OK. Hashes de `reference/BASELINE_SHA256SUMS` (`sha256sum -c`) conferem; `dist/oot-rgds-plus-phase3-reference.zip` e baseline intactos.

---

## Achados detalhados

### R8-01 — `package.sh`/`verify-package.sh`: pacote Fase 3 sempre falha na verificação automática
- **Severidade:** Alta (bloqueia o fluxo oficial de empacotamento).
- **Arquivo/linha/commit:** `a1928d8`; `tools/phase3/package.sh:69-76,95,110-113`; `tools/phase3/verify-package.sh:72-108`.
- **Evidência:**
  - `package.sh` seleciona `tools/phase3/pack_phase3.py` (linhas 70-71) e depois chama `verify-package.sh` com o ZIP/report gerados (linhas 110-112).
  - `verify-package.sh` ainda é o gate do pacote estável/referência: exige `rep.status == "source_only_zip_review_candidate"` (:72), `audit.overlay_provenance` (:78), `oot-rgds-plus/game.elf` (:95) e `Ocarina of Time.sh` (:101). O `pack_phase3.py` produz `status="phase3_experimental_zip_built"`, `audit` sem `overlay_provenance`, ELF em `oot-rgds-plus-1024-phase3/game.elf` e seis launchers.
  - Comando executado (read-only):
    ```bash
    bash tools/phase3/verify-package.sh --zip .../work/test-pack-integration-1.zip \
      --report .../work/test-pack-integration-1-report.json \
      --link-report .../work/player-integration-1/link-report.json \
      --runtime .../work/player-integration-1/runtime.fixed --no-archive-gate
    # → FALHA: status inesperado no report: phase3_experimental_zip_built  (RC=1)
    ```
    Idem para `test-pack-integration-3.zip`/`player-integration-3`: mesmo erro. `verify_phase3_zip.py` no mesmo ZIP retorna RC 0, provando que a falha é do verificador errado.
- **Correção/teste:** em `package.sh`, quando o packer for `pack_phase3.py` (ou `--packer` Fase 3), chamar `verify_phase3_zip.py` (e, se desejado, uma checagem ELF/glibc separada); alternativamente dar um branch `--phase3` em `verify-package.sh` que use `verify_phase3_zip.verify_zip`. Adicionar fixture em `p3_profiles_package_fixture.py` que rode `package.sh --packer pack_phase3.py ...` sem `--no-verify` e espere exit 0.
- **Veredito:** **Reprovado** enquanto o caminho oficial de empacotar+verificar falhar em 100% dos casos.

### R8-02 — `audit_compat.py` (usado por G0/G5) reprova o pacote Fase 3 válido
- **Severidade:** Média/Alta (evidência de gate/documentação inválida para o candidato).
- **Arquivo/linha/commit:** `a1928d8`; `tools/phase3/audit_compat.py:55-56,1461-1473`; `reports/GATES_G0_G7_STATUS.md:11,16,36,57`.
- **Evidência:**
  - O tool fixa `LAUNCHER="Ocarina of Time.sh"` e `ROOT_DIR="oot-rgds-plus"` e deriva `expected_members()` só do pacote estável. O pacote Fase 3 tem seis launchers no root e `oot-rgds-plus-1024-phase3/` com `INSTALL/README/profiles.json/phase3-launch.sh/phase3_coexist.py` etc.
  - `python3 tools/phase3/audit_compat.py work/test-pack-integration-3.zip --sdk sdk ...` → `audit_compat: fail`; erros: `unexpected member: 'Ocarina of Time - ... .sh'` (os seis launchers), `THIRD_PARTY_NOTICES.md bytes=0` (procura em `oot-rgds-plus/THIRD_PARTY_NOTICES.md`, não em `oot-rgds-plus-1024-phase3/`). Log já gerado por outra sessão: `logs/audit-compat-integration-3.log` / `.md` confirma o mesmo fail; `zip_exact_closure`, `paths_with_spaces_expected`, `notices_included` = fail, embora `verify_phase3_zip.py` aprove o mesmo ZIP.
- **Correção/teste:** ensinar `audit_compat.py` a reconhecer o layout Fase 3 (usando `profile_table.RUNTIME_ROOT`/`PROFILES` e uma closure equivalente à de `verify_phase3_zip.expected_files()`) ou declarar explicitamente que `audit_compat.py` é só para o pacote estável e criar uma invocação Fase 3 que rode `verify_phase3_zip` + auditoria ELF/rootfs. Regerar as evidências de G0/G5 sobre o ZIP final.
- **Veredito:** **Reprovado** como evidência de gate do candidato Fase 3; hoje o audit de compat documentado falha no artefato correto.

### R8-03 — Proveniência: ZIP aceita link receipt de ancestral e `--elf` sem vínculo; pacote antigo passa
- **Severidade:** Alta (risco de liberar runtime que não corresponde ao commit/HEAD revisado).
- **Arquivo/linha/commit:** `a1928d8`; `tools/phase3/pack_phase3.py:47-58,133-170,213-226`; `tools/phase3/verify_phase3_zip.py:159-226,229-320`; `tests/p3_profiles_package_fixture.py:250-265`.
- **Evidência:**
  - `verify_link_receipt()` aceita `source_commit` diferente de HEAD se for ancestral (`merge-base --is-ancestor`, :54-58). `verify_phase3_zip.py` não recebe nem compara `source_commit` do report/receipt com o HEAD ou com uma allowlist; o report `runtime_basis` é string livre.
  - `work/test-pack-integration-1-report.json`: `runtime_basis="phase3-runtime"`, `source_commit=271ff629…` (ancestral), ELF sha `491925…`; `verify_phase3_zip.py work/test-pack-integration-1.zip` retorna **RC 0**. Já o runtime atual (`player-integration-3`, `a1928d8`) tem `runtime.fixed` sha `5d56f2f9…` e o pacote `test-pack-integration-3.zip` gera ELF `a657091e…`.
  - O caminho `--elf/--recipe` (:133-170) carimba `source_commit = git_head()` do checkout atual mesmo que o ELF venha de outro build/commit, e `runtime_basis` vem do argumento do usuário. A própria fixture empacota o **ELF baseline** (`23e352…`) com `--runtime-basis phase3-runtime` e sem `note` (:250-265), provando que o report sai como “phase3-runtime” sem vínculo ao build.
  - Em `dist/` só existe o ZIP `oot-rgds-plus-phase3-reference.zip` (referência); o único pacote Fase 3 ficava em `work/test-pack-integration-1.zip` (stale) e agora `integration-3.zip` (criado às 14:03). Não há artefato final em `dist/`.
- **Correção/teste:** para o pacote final, exigir `receipt.source_commit == HEAD` (ou um commit explicitamente fixado em `--expected-source-commit`) em `pack_phase3.py`; incluir `source_commit`, `link_report_sha256` e (idealmente) identidade de build (`gRgdsBuildIdentity`/`rgds_build_stamp`) no ZIP/report e validar em `verify_phase3_zip.py`; rejeitar `--elf` sem receipt/`--seal-report` compatível no modo final ou exigir `--link-report` também nesse caminho. Adicionar teste que rejeita receipt ancestral quando não permitido e que rejeita `--elf` sem proveniência. Remover/substituir `work/test-pack-integration-1.*` e gerar o ZIP final em `dist/` com log de verificação.
- **Veredito:** **Reprovado** para rastreabilidade de release/pacote; o gate atual aceita runtime antigo ou baseline rotulado como Fase 3.

### R8-04 — Regressão de glibc para `GLIBC_2.38` (de `p3_diag.c`) e verificador não checa glibc/interpreter
- **Severidade:** Média (compatibilidade/ABI e documentação de gate).
- **Arquivo/linha/commit:** `a1928d8`; `port/p3_diag.c:1` (`#define _GNU_SOURCE`) e `:164,449,460,478,492,544,579` (`strtoull`/`strtoll`); `reports/SDK_AND_ELF_VALIDATION.md:23-24,37,64`; `reports/GATES_G0_G7_STATUS.md:16`; `tools/phase3/verify_phase3_zip.py:159-226`.
- **Evidência:**
  - `readelf -V` em `work/player-integration-3/runtime.fixed`: versões `GLIBC_2.17, 2.27, 2.33, 2.34, 2.38`; `readelf --dyn-syms` mostra `__isoc23_strtoll@GLIBC_2.38` e `__isoc23_strtoull@GLIBC_2.38`, originados por `strtoll/strtoull` em `p3_diag.c` com `_GNU_SOURCE` sobre headers glibc 2.41 do toolchain. O runtime baseline exigia no máximo `GLIBC_2.34`. O ELF selado de `test-pack-integration-3.zip` (sha `a657091e…`) mantém `GLIBC_2.38`.
  - Embora o relatório de compatibilidade diga que o alvo 0.8.1 usa glibc 2.41 (e o sysroot do toolchain disponibilize 2.41), o rootfs 0.8.1 real não foi validado (`reports/SDK_AND_ELF_VALIDATION.md:64`) e a documentação de G5/SDK continua afirmando “glibc requerido máx. 2.34 ≤ 2.41”. Portanto a exigência efetiva mudou silenciosamente.
  - `verify_phase3_zip.py` valida header/machine/trust/recipe/NEEDED/RPATH/SONAME com `readelf -dW` do PATH, mas **não** valida `PT_INTERP`, `GNU_VERNEED`/versões glibc máximas, `e_flags`/ABI nem `DT_NEEDED` contra o rootfs/toolchain; um ELF com requisito glibc novo ou interp errado passaria nessa etapa.
- **Correção/teste:** eliminar a origem do `@GLIBC_2.38` (não definir `_GNU_SOURCE` em `p3_diag.c` ou trocar os parses por helper `strtol/strtoul`/próprio, mantendo o comportamento) e/ou fixar explicitamente o requisito máximo de glibc aceito; adicionar ao `verify_phase3_zip.py` (ou a um audit ELF integrado) checagens de `PT_INTERP`, `GNU_VERNEED` máximo, `e_flags` e NEEDED whitelist usando o `readelf` do SDK, e atualizar os relatórios. Teste: readelf no ELF selado com `GLIBC ≤ 2.34` (ou baseline acordado) e rejeição de ELF com glibc acima do limite/interp inválido.
- **Veredito:** **Ressalva bloqueante de compatibilidade/documentação** até alinhar o requisito e o verificador; não é falha imediata se o alvo confirmado for glibc 2.41, mas é regressão não declarada e rootfs real não comprovado.

### R8-05 — Perfis: `RGDS_P3_TEXTURE_CONST` é inerte e o bypass de textura constante é controlado por `RGDS_P3_SHADER_EXACT`
- **Severidade:** Alta (flags de perfil não cumprem o contrato; perfis experimentais não têm efeito).
- **Arquivo/linha/commit:** `a1928d8`; `port/gfx_rgds_gles.c:1225-1232`; `port/rgds_settings.c:150-155`; `tools/phase3/profile_table.py:50-51,74-75,122-123,170-174`; `tools/phase3/README_PHASE3.md:41-43,78`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:48-50,65-67,208-213`; launchers em `tools/phase3/launchers/*.sh`.
- **Evidência:**
  - única leitura de runtime de shader no GLES é `RGDS_P3_SHADER_EXACT` (`gfx_rgds_gles.c:1227-1229`): `s.shader_exact=...; textures.constant_bypass_enabled=!!s.shader_exact;`. Não há nenhum `getenv("RGDS_P3_TEXTURE_CONST")` em `port/`; a variável só aparece em `rgds_settings.c`, `p3_profile.c` (tabela/log) e testes. `grep -RIn RGDS_P3_TEXTURE_CONST port` confirma isso.
  - Consequência prática por perfil:
    - `optimized`, `reference`, `direct_kms`, `diagnostic`: `SHADER_EXACT=1`, `TEXTURE_CONST=0` → `constant_bypass_enabled=1` (liga o caminho de textura constante apesar do `TEXTURE_CONST=0`).
    - `experimental_gles`, `max_experimental`: `SHADER_EXACT=0`, `TEXTURE_CONST=1` → `constant_bypass_enabled=0` (a flag experimental de textura não faz nada; o shader exato também fica desligado).
  - `rgds_settings_effective()` reporta `effects_exact` diferente do que o renderer faz: para `experimental_gles` (`TEXTURE_CONST=1`) loga `effects_exact=0`, mas o bypass real é derivado apenas de `SHADER_EXACT=0`. Já `optimized` loga `effects_exact=1` com `constant_texture=1` habilitado por baixo.
  - `profile_table.PLANNED_FLAGS`/`README_PHASE3.md` e `PHASE3_PROFILES_AND_PACKAGING.md` dizem que `RGDS_P3_SHADER_EXACT`, `RGDS_P3_TEXTURE_CONST` e `RGDS_DISPLAY_KMS` são “planned/inert”, mas `RGDS_DISPLAY_KMS` já é consumido por `platform_display.c`/`p3_kms.c` e `RGDS_P3_SHADER_EXACT` por `gfx_rgds_gles.c` desde os commits integrados. A documentação de perfis está defasada das flags efetivas.
- **Correção/teste:** decidir o contrato: ler `RGDS_P3_TEXTURE_CONST` independentemente em `rgds_gles_open`/`textures.constant_bypass_enabled` (ex.: `texture_const` próprio, e `shader_exact` só para o shader), ou remover a flag dos perfis e docs; alinhar `rgds_settings_effective.effects_exact` com o cálculo real do renderer; atualizar `profile_table.PLANNED_FLAGS`/README/relatórios; teste de integração que rode o env de cada launcher contra o fixture GLES/log `[p3-shader-exact] ... constant_texture=...` e compare com o mapa de perfis.
- **Veredito:** **Reprovado** enquanto os perfis anunciarem flags que o runtime ignora/inverte; `optimized`/`reference` merecem revisão de fidelidade por ligar bypass não declarado (`TEXTURE_CONST=0`).

### R8-06 — Fixtures de perfis/empacotamento não entram no Makefile nem no gate de fidelidade
- **Severidade:** Média (regressões de integração ficam sem gate; logs finais não cobrem).
- **Arquivo/linha/commit:** `a1928d8`; `Makefile:145-200,220-372`; `tools/phase3/run_fidelity_gate.sh:210-235`; `tests/p3_profiles_{settings,module,launcher,package}_fixture.py`; `tests/p3_diag_tools_fixture.py`; logs em `logs/`.
- **Evidência:**
  - `make test` (linhas 145-200) inclui FID16/FID05 e fixtures baseline, mas não compila nem roda nenhuma das quatro fixtures `tests/p3_profiles_*_fixture.py`. `test-all` (:372) só encadeia `test`, `test-fidelity`, `test-shaders`, `test-audio`, `test-renderer`, `test-replay`, `test-presentation`, `test-kms-mock`, `test-sanitizers`; não há alvo de perfis/empacotamento. `grep -n p3_profiles Makefile tools/phase3/run_fidelity_gate.sh` → sem ocorrências.
  - `run_fidelity_gate.sh:220-233` descobre apenas `tests/phase3_*.py|.sh`, não `tests/p3_*.py|.sh`; portanto `p3_profiles_*` (e `p3_diag_tools_fixture.py`, embora este seja chamado por `test_diag.sh` via `test-audio`) não são executados pelo gate.
  - `logs/host-test-after-tune.log` (13:39) tem 177 PASS mas antecede o commit final `a1928d8` (13:57); não há log de `make test-all`/`run_fidelity_gate.sh` completo sobre `a1928d8`. O único `fidelity-gate-20261225-140105.json` foi em `wt-tests` com `--skip-make-test`/`--skip-donor-tests`; o `fidelity-gate-20261225-132511` foi no `wt-tooling` sobre `187bb92`, não no integrado.
  - As fixtures só passaram porque foram executadas manualmente nesta revisão (e presumivelmente em worktrees), sem gate permanente.
- **Correção/teste:** adicionar `test-profiles` (ou `test-phase3-profiles`) ao `test-all` rodando `tests/p3_profiles_settings_fixture.py`, `module`, `launcher`, `package` e `p3_diag_tools_fixture.py`; fazer o gate de fidelidade iterar `tests/phase3_*` **e** `tests/p3_*` (com allowlist/PHASE3_STRICT); rodar `make test-all` e `run_fidelity_gate.sh` no commit final e anexar logs. Idealmente `PHASE3_STRICT=1` no gate final para que ausência de fixture necessária não seja SKIP silencioso.
- **Veredito:** **Reprovado** no quesito cobertura de testes de integração: os testes existem e passam manualmente, mas não protegem o branch.

### R8-07 — `run_fidelity_gate.sh` usa `BASE_TREE` antiga (`97f23445…`) contra donor correto (`d39a497…`): SKIP permanente dos testes de donor
- **Severidade:** Média (mascaramento de testes de donor; documentação errada da causa).
- **Arquivo/linha/commit:** `a1928d8`; `tools/phase3/run_fidelity_gate.sh:76,85-86,132-160`; `tools/native_workspace.py:20` (`BASE_TREE="d39a497172a977b08415267a320190f54729fa52"`); `KNOWN_ISSUES.md:5`; `reports/BUILD_REPORT.md:58,64`; `reports/BASELINE_REPORT.md:11`; `reports/FID16_STATUS.md:81`.
- **Evidência:**
  - `git -C donor write-tree` = `d39a497172a977b08415267a320190f54729fa52`, exatamente o `BASE_TREE` atual de `tools/native_workspace.py` (o commit `p3-donor` atualizou a baseline FID-16) e `native-base.diff` atual tem sha `18a0fa95…` (diferente da baseline antiga `3bb0fcfa…`).
  - O gate ainda compara com `97f23445…`; `git diff --exit-code 97f23445` no donor sempre vê os 6 arquivos FID-16 e marca `donor não está na BASE_TREE preparada`, fazendo SKIP de `p1_depth_reference.py`, `p1_fog_clip.py`, `p1_combiner_key.py` e `test-donor-renderer.sh` (log `fidelity-gate-20261225-132511.json`). A causa real agora é a constante do gate desatualizada, não “donor sujo por outra frente”.
  - Os relatórios `KNOWN_ISSUES.md`, `BUILD_REPORT.md`, `BASELINE_REPORT.md` e `PHASE3_README.md:100` continuam propagando `97f23445…` como BASE_TREE atual.
- **Correção/teste:** fazer `run_fidelity_gate.sh` importar/ler `BASE_TREE` de `tools/native_workspace.py` (ou atualizar para `d39a497…` e testar), rerodar os 4 testes no donor atual (ou em donor limpo reconstruído via `native_workspace.py`), anexar log e atualizar os docs. Adicionar teste unitário que compare o valor do gate com `native_workspace.BASE_TREE`.
- **Veredito:** **Reprovado** enquanto o gate pular permanentemente testes de donor válidos por constante obsoleta.

### R8-08 — Build reproduzível/portável: `libdrm`/SDK fora do repo com path fixo; donor não validado contra BASE_TREE; `build-reference` pode compilar HEAD
- **Severidade:** Média (reprodutibilidade em outro checkout e risco de build com árvore errada).
- **Arquivo/linha/commit:** `a1928d8`; `Makefile.native:53-56,63`; `tools/phase3/common.sh:30-66,89-102,117-141`; `tools/phase3/kms_check.sh:8`; `tests/p3_profiles_package_fixture.py:26-30`; `tools/phase3/build-reference.sh:43-46,55,84`; `tools/phase3/build-all.sh:74`.
- **Evidência:**
  - `Makefile.native:53`: `PHASE3_LIBDRM_INC ?= $(abspath $(NATIVE_ROOT)/../sdk/libdrm)` e `HOST_FLAGS` sempre inclui `-I$(PHASE3_LIBDRM_INC) -I.../include/drm` e `-DRGDS_P3_KMS=1`. Funciona porque o repo está em `P3_ROOT/repo`; em clone/checkout fora desse layout (ou `P3_ROOT` diferente) `p3_kms.c` falha nos `#include <xf86drm.h>/<xf86drmMode.h>/<drm_fourcc.h>` e `common.sh` não exporta/valida `PHASE3_LIBDRM_INC` (só avisa libs rootfs). `kms_check.sh:8` fixa `SDK=/home/luiz/dev/oot-rgds-phase3/sdk`; `tests/p3_profiles_package_fixture.py:26` fixa `PHASE3=Path("/home/luiz/dev/oot-rgds-phase3")` (testes não portáveis).
  - `phase3_check_donor()` (`common.sh:89-102`) só exige HEAD == pin e ausência de extracted/baseroms/build/ntsc-1.0; **não** verifica `git write-tree == BASE_TREE`/`native_workspace.baseline_input`. Um donor com modificações locais (como o atual staging FID-16) entra no plan novo e no runtime sem aviso; o `native_build_stamp` só registra o hash do diff, não impede.
  - `build-reference.sh:43-46`: sem `--worktree`, escolhe `${P3_ROOT}/repo` se `Makefile.native` existir; como o repo agora está no HEAD integrado (não em `187bb92`), o “build-reference” padrão compilaria fontes Fase 3 com o plan baseline, e só depois compara contra `reference/baseline-player` e cria `rebuild-*`; não há assert de que `WT_HEAD` seja `187bb92`. `build-all.sh:74` imprime `(dry-run)` mesmo quando `DRY_RUN=0` porque usa `${DRY_RUN:+}` (cosmético).
- **Correção/teste:** derivar `PHASE3_LIBDRM_INC` de `SDK_ROOT`/`P3_ROOT` em `common.sh` e propagá-lo no make (ou exigir explicitamente com erro claro se ausente); usar `RGDS_PHASE3_SDK` no `kms_check.sh`; derivar `P3_ROOT` em `p3_profiles_package_fixture.py` (ou skip com mensagem se ausente); em `phase3_check_donor`, comparar `git write-tree` com `BASE_TREE` (ou chamar `native_workspace` verify) e falhar com instrução de preparo; em `build-reference.sh`, exigir `--worktree` em commit `187bb92` (ou resolver o archive baseline) e falhar se HEAD diferente; corrigir o log do dry-run. Teste: build limpo em path temporário/symlink e donor propositalmente sujo deve falhar na validação.
- **Veredito:** **Ressalva média**: o build é reproduzível neste workspace exato e o log de `a1928d8` é limpo, mas o tooling não garante o mesmo em outro checkout nem impede donor/commit errados.

### R8-09 — `p3_profile` está linkado mas é código morto no runtime; fallback de nome inconsistente
- **Severidade:** Baixa.
- **Arquivo/linha/commit:** `a1928d8`; `Makefile.native:108`; `port/p3_profile.c/.h`; `port/rgds_settings.c:127-134`; `tests/p3_profiles_module_fixture.py`.
- **Evidência:** `grep -RIn rgds_p3_profile port` só encontra a própria implementação (e testes em `tests/p3_profiles_module_fixture.py`); nenhum `main`/`platform`/`settings` chama `rgds_p3_profile_resolve_env()` ou `rgds_p3_profile_format()`. O runtime não emite a linha `[p3-profile] ...`; só o launcher e o `[settings] effective` logam. Além disso, sem `RGDS_P3_PROFILE`, `rgds_settings_effective_profile_name()` retorna `"legacy"`, enquanto `rgds_p3_profile_resolve("", ...)` retorna `effective="optimized"` (`p3_profile.c:75-81`), então os dois módulos divergem quando só `RGDS_P3_NATIVE_DEFAULT=1` está setado.
- **Correção/teste:** chamar `rgds_p3_profile_resolve_env()`/`format()` uma vez no boot (ex.: em `banana_main.c` após `rgds_settings_load`, logando em stderr) ou remover o módulo do link se for só tabela de teste; alinhar o fallback de perfil ausente (`legacy` vs `optimized`) entre settings e `p3_profile`; adicionar teste que compare ambos para env vazio/`RGDS_P3_NATIVE_DEFAULT=1`.
- **Veredito:** **Baixo impacto**, mas `p3_profile` hoje só adiciona tamanho ao ELF sem efeito de runtime e a divergência pode confundir diagnóstico.

### R8-10 — Default NATIVE 1024/60 não se aplica quando `options.txt` é importado do estável (comportamento documentado, mas contradiz o nome do perfil)
- **Severidade:** Baixa (decisão de produto/UX; não bug de código).
- **Arquivo/linha/commit:** `a1928d8`; `tools/phase3/coexist.py:26-34,125-153`; `port/rgds_settings_store.c:47-54,83-96`; `port/rgds_settings.c:175-190`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:23-29`; `tools/phase3/INSTALL_PHASE3.md` (seção Coexistence).
- **Evidência:** no primeiro launch, `coexist.py` importa `config/options.txt` do estável antes de `game.elf` rodar; `rgds_settings_store_load()` chama `rgds_settings_defaults(&next)` (que aplica 1024/60) e depois sobrescreve com os valores salvos (`resolution=1`, `fps=2`, etc.). Logo um usuário que já tem stable instala o Phase 3 e escolhe “Optimized 1024” e recebe 480×360/60 (`resolution=1`) se o options estável tiver o default antigo. Está documentado (“existing options.txt always wins”, “only fresh with no options starts 1024×768/60”), mas o launcher se chama “Optimized 1024” e a promessa de “fresh-install default 60 FPS” não vale para o caminho de coexistência mais comum. Teste `p3_profiles_settings_fixture.py` só cobre options legado explícito, não o fluxo coexist+launcher real com options estável.
- **Correção/teste:** definir explicitamente a política de upgrade (ex.: não importar `options.txt` na primeira migração ou migrar somente as chaves de imagem preservando controles; ou renomear/avisar o perfil) e adicionar fixture de coexistência+launcher verificando a resolução efetiva logada nos dois cenários (sem options estável vs com options estável).
- **Veredito:** **Caveat aceito se for intencional**, mas precisa de decisão explícita e doc mais clara; hoje o nome do perfil promete 1024 e o resultado pode ser 480×360.

### R8-11 — Diretórios de diagnóstico divergentes: `logs/diagnostic/` (launcher) × `logs/diagnostics/` (p3_diag)
- **Severidade:** Baixa.
- **Arquivo/linha/commit:** `a1928d8`; `tools/phase3/phase3-launch.sh:190-223`; `port/p3_diag.c:929-960`; `reports/PHASE3_PROFILES_AND_PACKAGING.md:107-109`; `tools/phase3/INSTALL_PHASE3.md` (árvore de dados).
- **Evidência:** o launcher do perfil `diagnostic` exporta `RGDS_P3_DIAG=1` e coleta `launch.log*` em `oot-rgds-native/logs/diagnostic/` (`phase3-launch.sh:194`). O módulo `p3_diag` ativado por `RGDS_P3_DIAG` grava sessões JSONL em `oot-rgds-native/logs/diagnostics/session-XXXX/` (`p3_diag.c:958-960`, limites default 2 MiB/arquivo, 16 MiB/sessão, 8 sessões). A documentação de perfis menciona apenas `logs/diagnostic/` e “bounded text logs/hashes”, omitindo a segunda pasta ativa. Não é vazamento de ROM/save (p3_diag só escreve telemetria), e os limites são finitos, mas são dois nomes/coleções diferentes e o pacote de coleta do launcher não copia as sessões JSONL.
- **Correção/teste:** unificar o nome (`diagnostic` vs `diagnostics`) ou documentar as duas saídas e se o launcher deve copiá-las/rotacioná-las; adicionar asserção na fixture de launcher de que o perfil diagnostic cria apenas os caminhos documentados e que o tamanho máximo é respeitado.
- **Veredito:** **Baixo impacto operacional/documental**; corrigir junto com a limpeza de docs.

### R8-12 — Higiene de artefatos, docs e exemplo do Makefile: ZIP antigo coexistindo, `dist/` sem pacote Fase 3, relatórios defasados, exemplo inválido
- **Severidade:** Baixa/Média (risco operacional de confundir artefato/release).
- **Arquivo/linha/commit:** `a1928d8`; `Makefile.native:63`; `work/test-pack-integration-1.{zip,report.json,verify.json}` (13:31) vs `work/test-pack-integration-3.*` (14:03); `dist/oot-rgds-plus-phase3-reference.zip` (apenas referência); `reports/BUILD_REPORT.md`, `reports/GATES_G0_G7_STATUS.md`, `reports/PHASE3_PROFILES_AND_PACKAGING.md` §§5-7; `tools/phase3/README_PHASE3.md:78`; `PHASE3_README.md:100`.
- **Evidência:**
  - O ZIP Fase 3 antigo `work/test-pack-integration-1.zip` (ELF `491925…`, receipt `271ff62`) continua ao lado de `integration-3.zip` (ELF `a657091e…`, receipt `a1928d8`); apenas o `integration-3` foi gerado neste momento por outra sessão. Os `.lock` persistentes (`dist/.*.lock`, `work/.*.lock`) ficam no diretório (comentário de `native_local_output.py:85-87` diz que é intencional para inode lock, então não é lixo acidental — mas polui a listagem de `dist`/`work`).
  - `dist/` não contém nenhum `oot-rgds-plus-1024-phase3-experimental.zip`; o fluxo de entrega final indicado nos relatórios não foi concluído com `pack_phase3.py` atual.
  - `reports/PHASE3_PROFILES_AND_PACKAGING.md:65-67,208-213` diz que `RGDS_DISPLAY_KMS`, `RGDS_P3_SHADER_EXACT`, `RGDS_P3_TEXTURE_CONST` são inertes e que `port/p3_profile.c` “ainda não está no Makefile” (falso no `a1928d8`: está em `Makefile.native:108` e KMS/SHADER já são consumidos); `README_PHASE3.md:78` diz o mesmo; `GATES_G0_G7_STATUS.md` é escrito sobre `187bb92` e afirma glibc máx 2.34; `BUILD_REPORT.md` lista `pack_phase3.py` como pendente e build real como pendente, embora o build real exista em logs. Isso induz o revisor a aprovar gates errados.
  - `Makefile.native:63` sugere `RGDS_NATIVE_EXTRA_MODULES="p3_kms_display p3_kms_lower"`, mas não existem `port/p3_kms_display.c` nem `p3_kms_lower.c` (`ls port/p3_kms*` só tem `p3_kms.c/.h`), então o exemplo falha em `make`. Corrigir para módulos existentes (`p3_profile`, `p3_present`, `p3_kms`, etc.) ou remover o exemplo.
- **Correção/teste:** apagar/arquivar o ZIP antigo e regenerar/arquivar o pacote final em `dist/` com relatório de verificação correspondente; atualizar `BUILD_REPORT`, `GATES_G0_G7_STATUS`, `PHASE3_PROFILES_AND_PACKAGING`, `KNOWN_ISSUES` e `PHASE3_README` para refletir `a1928d8`/final (incluindo glibc 2.38 ou redução para 2.34, flags ativas/inertes reais, `p3_profile` no Makefile e pacote gerado); corrigir o exemplo de `RGDS_NATIVE_EXTRA_MODULES`. Adicionar checagem de consistência de docs ou pelo menos revisão final.
- **Veredito:** **Baixo/Médio**: não quebra runtime, mas quebra a confiança no pacote/relatórios e pode causar envio do runtime antigo.

---

## Observações adicionais de verificação (sem achado formal)
- `tests/p3_profiles_module_fixture.py` tem assertividade fraca em duas linhas (`assert(rgds_p3_profile_format(&r, tiny, sizeof tiny) >= 0 || tiny[0] == 0);` é sempre verdadeiro e o `if (... == 0) assert(sizeof tiny == 8)` não verifica o clear do buffer); recomenda-se endurecer o teste para `== 0 && tiny[0] == 0`. Não altera o veredito.
- `tools/phase3/run_fidelity_gate.sh` também tem um loop morto duplicado (`for t in ... phase3_*` linhas 210-218) antes do loop real (:220-233); cosmético.
- `tests/p3_profiles_settings_fixture.py` cria/remove arquivos em `/tmp`, `p3_profiles_package_fixture.py` usa `PHASE3` hardcoded; fixtures passam localmente, mas não são autocontidas para CI externo (ver R8-08).
- Nada foi executado em hardware/SSH/rede; G6 (licença) e G7 (físico) permanecem não aprovados, como já registrado nos relatórios base.

## Parecer final
**REPROVADO para aprovação de integração/pacote final neste estado.** A base técnica compila limpa no commit `a1928d8` (771 objetos, runtime `5d56f2f9…`), os seis launchers/perfis e o empacotador `pack_phase3.py` funcionam isoladamente, o ZIP Fase 3 tem closure/permissões/recipe/ELF estruturalmente corretos e as fixtures manuais de perfis passam. Porém há bloqueios objetivos de integração:
1. **`package.sh` → `verify-package.sh` falha sempre** após gerar o pacote Fase 3 (R8-01) e `audit_compat.py` (gate G0/G5) reprova o mesmo pacote (R8-02).
2. **Proveniência frouxa** aceita receipt ancestral/`--elf` sem vínculo e o único pacote testado em `dist` é a referência; o pacote Fase 3 antigo ainda coexiste e pode ser confundido (R8-03, R8-12).
3. **Flags de perfil não cumprem contrato**: `RGDS_P3_TEXTURE_CONST` é ignorado e `optimized`/`reference` ligam bypass de textura constante derivado de `SHADER_EXACT=1` apesar de `TEXTURE_CONST=0`, enquanto os perfis “experimental” não têm efeito (R8-05).
4. **Regressão de glibc 2.38** não documentada e não verificada pelo `verify_phase3_zip` (R8-04).
5. **Gate de testes mascarado**: `BASE_TREE` obsoleta no `run_fidelity_gate.sh` causa SKIP permanente de testes de donor (R8-07) e as fixtures `p3_profiles_*` não estão ligadas ao Makefile/gate; não há log de `make test-all`/gate completo sobre `a1928d8` (R8-06).
6. Portabilidade/reprodutibilidade do build depende do path `/home/luiz/dev/oot-rgds-phase3/sdk` e não valida donor contra `BASE_TREE` (R8-08).

Após corrigir R8-01, R8-03, R8-05 (e alinhar R8-04/R8-07/R8-06), regenerar **um único** pacote final em `dist/` a partir do commit revisado com `pack_phase3.py` + `verify_phase3_zip.py`, rodar `make test-all` com `PHASE3_STRICT=1` e `run_fidelity_gate.sh` no mesmo commit com logs/hashes anexados, e atualizar relatórios/docs, este parecer pode ser reavaliado para aprovação offline (G0–G5 parciais; G6/G7 continuam bloqueados).
