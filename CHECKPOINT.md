# CHECKPOINT — Fase III Tooling (branch `p3/tooling`)

**Data:** 2026-12-25 · **Base:** `187bb92e49466f5586a6da11594ab156d599702b` · **Worktree:** `/home/luiz/dev/oot-rgds-phase3/work/wt-tooling`

## Estado real verificado

| Item | Resultado | Evidência |
|---|---|---|
| Baseline build ROM-free (pré-existente) | OK — 766 code objects, 175 inline, 173 overlay reservations; `runtime.fixed` 58.349.312 B, SHA-256 `0ffc4f60…8c1b`; `link-report` `source_only_full_link_verified_unsealed`; `physical_test=false`, `package_approved=false` | `logs/baseline-build.log`; `reference/baseline-player/link-report.json`; `reports/BASELINE_REPORT.md` |
| Baseline host tests (pré-existente) | OK — 173 linhas `PASS`, 0 `FAIL`, 0 `ERROR` | `logs/baseline-host-test.log` |
| `make test` neste worktree | OK (exit 0; 173 linhas `PASS`) | `P3/logs/p3-tooling-make-test.log`; executado em 2026-12-25 |
| `tools/check_phase3_coverage.py` | PASS — 325/325 itens, 0 erros, 0 avisos | `reports/PHASE3_COVERAGE.md`, `phase3_coverage.json`, `phase3_coverage.csv` |
| `tests/phase3_tooling_fixture.py` | PASS — casos positivos/negativos, tracker real, `bash -n`/`--help` | execução direta; fixture commitada |
| `tools/phase3/bootstrap.sh` | PASS — SDK/donor/plan validados; `logs/phase3-env.sh`, `logs/donor-plan-check.json` | `logs/phase3-env.sh`; `logs/donor-plan-check.json` |
| Scripts de build (`build-reference`, `build-experimental`, `build-all`) | `--dry-run` OK; `bash -n` OK; **build completo não reexecutado** (ver pendências) | `reports/BUILD_REPORT.md` |
| `tools/phase3/run_fidelity_gate.sh` | PASS — 21 PASS, 0 FAIL, 4 SKIP (3 probes p1 + donor renderer por donor fora da BASE_TREE) | `logs/fidelity-gate-20261225-132511.log/.json` |
| `tools/phase3/run_audio_gate.sh` | PASS — `make test-audio` OK | `P3/logs/p3-tooling-audio-gate-test.log` |
| `make test-shaders` / `test-audio` / `test-replay` / `test-presentation` / `test-renderer` / `test-sanitizers` | OK (SKIP explícito para fixtures `phase3_*` de outras equipes ainda ausentes) | `/tmp/opencode/t-*.log` |
| `make test-kms-mock`, `shader-isa-report`, `shader-diff` | comportamento esperado: SKIP claro (kms-mock) / exit 2 com mensagem (scripts shader ausentes) | `P3/logs/p3-tooling-t-kms.log`, `t-isa.log`, `t-diff.log` |
| `verify-package.sh` na referência | PASS — SHA ZIP `acfa94e5…18e4`, ELF `23e3520b…c553`, runtime `0ffc4f60…8c1b`, archive gate p19 OK (antes dos commits; após commits p19 é SKIP com aviso até checkout da fonte) | `reports/BUILD_REPORT.md` |
| `package.sh --dry-run` | OK com `--runtime/--link-report` explícitos; fallback `tools/native_romfree_package.py` (não há `pack_phase3.py` neste checkpoint) | `reports/BUILD_REPORT.md` |

## Commits desta entrega

- `94c2a6b` — `p3-tooling: add phase3 coverage checker, reproducible build/gate scripts and Makefile targets` (Makefile, Makefile.native, tools, fixture).
- Commit imediatamente seguinte — tracker regenerado (`IMPLEMENTATION_TRACKER.md` com `Commit=94c2a6b` nos itens de tooling), relatórios, README/CHECKPOINT/DECISIONS/KNOWN_ISSUES e `reports/INTEGRATION_FLAGS.md`. Ver `git log -2`.

## Pendências / próximas ações (lead)

1. **Atualizar o tracker no fim da integração**: estados/commits/evidências finais das equipes `p3/donor`, `p3/kms`, `p3/profiles`, `p3/runtime`, `p3/shaders`, `p3/tooling`, `p3/docs`; reexecutar `python3 tools/check_phase3_coverage.py`.
2. **Integrar `Makefile`/`Makefile.native`**: alvos aditivos e hooks `RGDS_NATIVE_EXTRA_MODULES`/`RGDS_NATIVE_EXTRA_HOST_FLAGS`/`RGDS_NATIVE_EXTRA_GAME_FLAGS`; ver `reports/INTEGRATION_FLAGS.md`.
3. **Build experimental real**: `build-experimental.sh --worktree "$PWD" --clean` com donor limpo/plan novo; `build-reference.sh --clean` só em checkout baseline; comparar `link-report`/hashes.
4. **Criar/limpar donor para testes donor**: donor compartilhado em `P3/repo/donor` está modificado além da `BASE_TREE` (arquivos FID-16 staged por outra frente); por isso o gate pulou `p1_*`/`test-donor-renderer` (`SKIP`). Não foi alterado por esta equipe.
5. **Receber das outras equipes**: `tools/pack_phase3.py` (interface acordada em `reports/INTEGRATION_FLAGS.md`), `tools/phase3/shader_isa_report.*`, `tools/phase3/shader_diff.*`, fixtures `tests/phase3_*` (shader/audio/render/replay/presentation/kms/sanitizers) e testes de fuzz/PCM golden.
6. **Licença/G6**: LIC-01..08 e G6 continuam `BLOCKED_EXTERNAL` (decisão humana; não bloqueia desenvolvimento offline).
7. **Nada físico** foi executado; `NEEDS_HARDWARE`/`G7` permanecem pendentes de campanha autorizada.
