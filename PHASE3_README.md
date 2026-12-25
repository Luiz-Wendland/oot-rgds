# Fase III — Tooling, Tracker, Build Reproduzível e Cobertura

**Branch:** `p3/tooling` · **Base:** `187bb92` · **Worktree:** `/home/luiz/dev/oot-rgds-phase3/work/wt-tooling`
**Escopo desta entrega:** apenas ferramentas, tracker, scripts de build/gates, alvos aditivos de Makefile, fixture e documentação inicial. **Nenhum código de outro subsistema foi editado** (donor, KMS, runtime, shaders, profiles, audits originais e sistema permanecem intactos).

## 1. Visão geral

Esta entrega transforma as auditorias da Fase 1/2 em um contrato operacional:

| Artefato | Função |
|---|---|
| `IMPLEMENTATION_TRACKER.md` | Inventário exaustivo (325 itens) com status contratual, status operacional da Fase III, evidência, commit, ativação, limitações, risco de fidelidade e campos separados de implementação/integração/compilação/testes/equivalência/pacote/validação física. **O lead fará a atualização final após integrar as equipes.** |
| `tools/check_phase3_coverage.py` | Valida IDs/universos, estados permitidos, justificativas, implementação sem commit/teste, experimentos sem ativação, pendências sem justificativa etc. Gera `reports/PHASE3_COVERAGE.md`, `reports/phase3_coverage.json` e `reports/phase3_coverage.csv`; exit ≠ 0 em falha. |
| `tools/phase3/generate_tracker.py` | Gera/atualiza o tracker a partir das auditorias (parser + classificação inicial). O tracker commitado já está gerado; o script permite regenerar após atualização das fontes. |
| `tests/phase3_tooling_fixture.py` | Fixture positiva/negativa do coverage checker + validação do tracker real + `bash -n`/`--help` dos scripts. |
| `tools/phase3/*.sh` | `bootstrap`, `build-reference`, `build-experimental`, `build-all`, `run_fidelity_gate`, `run_audio_gate`, `package`, `verify-package` e `common.sh`. Sem rede; toolchain/SDK locais; logs em `$P3_ROOT/logs`. |
| `Makefile` / `Makefile.native` | Alvos aditivos `test-fidelity`, `test-shaders`, `test-audio`, `test-renderer`, `test-replay`, `test-presentation`, `test-kms-mock`, `test-sanitizers`, `test-all`, `shader-isa-report`, `shader-diff`, `check-phase3-coverage`; hooks vazios de módulos/flags no `Makefile.native`. `make test` original não foi alterado. |
| `reports/BASELINE_REPORT.md` | Dados reais da baseline `187bb92`: build ROM-free, hashes, tamanhos, link-report, ZIP/report e testes host. |
| `reports/BUILD_REPORT.md` | Resultado inicial da verificação dos scripts/alvos desta entrega e pendências de build completo. |
| `reports/INTEGRATION_FLAGS.md` | O que outras equipes/lead precisam no Makefile (módulos, includes, flags, testes, interface do `pack_phase3.py`). |
| `CHECKPOINT.md`, `DECISIONS.md`, `KNOWN_ISSUES.md` | Estado real, decisões de arquitetura/tooling e limitações conhecidas. |

## 2. Universos cobertos pelo tracker

- `R2-001..R2-130` (130) — matriz consolidada da Fase 2;
- `OP-01..OP-47` (47) — reconciliação da Fase 1;
- `FID-01..FID-16` (16) e `EQ-01..EQ-08` (8) — fidelidade/equivalência;
- `ADV-01..ADV-11` (11) — achados adversariais da Fase 1;
- `RT-I-01..13` (13), `RT-P-01..12` (12), `RT-C-01..27` (27) — 52 achados adversariais da Fase 2 (`RT-P-00` é a síntese arquitetural, não um dos 52);
- `LIC-01..LIC-08` (8) — licenciamento/proveniência;
- `U2-01..U2-45` (45) — incógnitas conhecidas;
- `G0..G7` (8) — gates.

Total: **325 itens**. A coluna `status` usa somente os estados permitidos (`PREEXISTING`, `IMPLEMENTED`, `IMPLEMENTED_EXPERIMENTAL`, `VERIFIED_OFFLINE`, `PARTIALLY_VERIFIED`, `NEEDS_HARDWARE`, `BLOCKED_EXTERNAL`, `REJECTED`, `SUPERSEDED`, `NOT_APPLICABLE`). A coluna `status_fase3` (`PENDENTE`, `EM_ANDAMENTO`, `CONCLUIDO`, `AGUARDA_INTEGRACAO`, `NAO_SE_APLICA`) registra o andamento operacional sem substituir o contrato. Itens refutados/NO-GO ficam `REJECTED` (não viram obrigação de código).

Estados iniciais foram inferidos da evidência da Fase 2/Fase 1: `PREEXISTING` para o que já está na baseline `187bb92`; `NEEDS_HARDWARE` para decisão/validação que exige aparelho/campanha física; `BLOCKED_EXTERNAL` para licença/oráculo/firmware/upstream/decisão externa; `REJECTED`/`SUPERSEDED`/`NOT_APPLICABLE` para refutados/substituídos/decisões documentais; `PARTIALLY_VERIFIED`/`EM_ANDAMENTO` para a entrega de tooling. **O lead substitui os estados finais após a integração.**

## 3. Como rodar (comandos exatos)

Todos os scripts usam bash, detectam `P3_ROOT` a partir do worktree ou aceitam `P3_ROOT=...`/`--p3-root`, e usam o SDK local em `$P3_ROOT/sdk` (toolchain Bootlin GCC 14.3.0, headers em `sdk/SDL2/include`, libs em `sdk/rootfs/usr/lib`). Nada é baixado/instalado.

```bash
cd /home/luiz/dev/oot-rgds-phase3/work/wt-tooling
export P3_ROOT=/home/luiz/dev/oot-rgds-phase3

# 1) Validar SDK/donor/plan e gerar logs/phase3-env.sh + logs/donor-plan-check.json
bash tools/phase3/bootstrap.sh

# 2) Build reproduzível da baseline (preserva reference/baseline-player sem sobrescrever)
#    Nota: use um checkout/worktree limpo em 187bb92; o build escreve em $DONOR/build/rgds-romfree.
bash tools/phase3/build-reference.sh --worktree "$P3_ROOT/repo" --donor "$P3_ROOT/repo/donor" \
  --plan "$P3_ROOT/work/romfree-plan-baseline" --dry-run   # prévia
# bash tools/phase3/build-reference.sh --clean                # build real (após donor limpo)

# 3) Build experimental do worktree atual com plan novo (preparado sem rede)
bash tools/phase3/build-experimental.sh --worktree "$PWD" --dry-run
# bash tools/phase3/build-experimental.sh --worktree "$PWD" --clean

# 4) Tudo em sequência (bootstrap + referência + experimental); --dry-run imprime comandos
bash tools/phase3/build-all.sh --dry-run --worktree "$PWD"

# 5) Empacotar/verificar (chama tools/pack_phase3.py se existir; senão native_romfree_package.py)
bash tools/phase3/package.sh --player-dir "$P3_ROOT/repo/donor/build/rgds-romfree/player"
bash tools/phase3/verify-package.sh --zip <ZIP> --report <REPORT> --link-report <LINK> --runtime <RUNTIME>

# 6) Gates
bash tools/phase3/run_fidelity_gate.sh --worktree "$PWD"
bash tools/phase3/run_audio_gate.sh --worktree "$PWD"

# 7) Coverage + fixture (também via make check-phase3-coverage)
python3 tools/check_phase3_coverage.py --tracker IMPLEMENTATION_TRACKER.md --reports-dir reports
python3 tests/phase3_tooling_fixture.py
```

Alvos Make (worktree/repo):

```bash
make test                      # intocado: baseline host/GLES/scripts
make test-fidelity             # tools/phase3/run_fidelity_gate.sh
make test-shaders              # parity de shader + material key/alpha proof + tests/phase3_*shader*
make test-audio                # fixtures baseline de áudio/pump/suspend + tests/phase3_*audio*
make test-renderer             # GLES/compositor/alvos/panel + tests/phase3_*render*
make test-replay               # replay record/state/vertices + tests/phase3_*replay*
make test-presentation         # compositor/alvos/panel + tests/phase3_*present*
make test-kms-mock             # tests/phase3_*kms* (SKIP claro se ausente; PHASE3_STRICT=1 falha)
make test-sanitizers           # UBSan focado (clock/identity/audio-clock/settings/overlay)
make test-all                  # todos os alvos acima
make shader-isa-report         # requer tools/phase3/shader_isa_report.{py,sh} (equipe shaders)
make shader-diff               # requer tools/phase3/shader_diff.{py,sh} (equipe shaders)
make check-phase3-coverage
```

Logs: `$P3_ROOT/logs/` (`build-reference-*.log`, `build-experimental-*.log`, `fidelity-gate-*.log/json`, `audio-gate-*.log`, `package-*.log`, `phase3-env.sh`, `donor-plan-check.json`). Relatórios: `reports/`.

## 4. Perfis de validação (offline × donor × físico)

| Perfil | O que roda | Requer |
|---|---|---|
| **Host offline** | `make test`, `make test-shaders/audio/renderer/replay/presentation/sanitizers`, parity de shader, probes `p110_*`, auditorias de contrato/pacote/arquitetura, coverage e fixture | host com `cc`, `make`, `python3`, SDL2/EGL/GL host (já disponíveis) |
| **Donor online local** | `p1_*` (depth/fog/combiner), `tools/test-donor-renderer.sh`, `native_save_ownership.py donor` | donor `2e5f5864` limpo na `BASE_TREE` `97f23445...`; host SDL2/pk-config |
| **Donor/ROM ausente** | Gate registra `SKIP` explícito (não mascara falha: se donor está utilizável e o teste falha, o gate falha) | — |
| **Build ARM64** | `build-reference.sh`/`build-experimental.sh` | toolchain/sysroot/SDL locais, donor pinado, plan (baseline ou novo), `$DONOR/build` gravável |
| **Físico (futuro)** | Tudo que o tracker marca `NEEDS_HARDWARE` / `G7` / `validacao_fisica=HARDWARE` | RG DS Plus/BananaOS, campanha autorizada; **nada físico foi executado** |

## 5. Fontes e limites

- Auditorias originais (somente leitura): `/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit/` e `/home/luiz/dev/oot-rgds-audit-20261225/audit/`.
- Baseline preservada: `/home/luiz/dev/oot-rgds-phase3/reference/baseline-player/`, `baseline-package-report.json`, `BASELINE_SHA256SUMS`, `oot-rgds-baseline-187bb92.tar.gz`; ZIP em `dist/oot-rgds-plus-phase3-reference.zip`.
- Logs de baseline: `logs/baseline-build.log`, `logs/baseline-host-test.log`.
- **Nada físico foi medido**; nenhum FPS/60 Hz é prometido. Licença/proveniência (LIC-01..08/G6) bloqueia release público; ROM-free ≠ licença.
