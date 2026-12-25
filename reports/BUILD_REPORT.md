# BUILD_REPORT — Verificação inicial de tooling/build (Fase III)

**Data:** 2026-12-25 · **Branch:** `p3/tooling` · **Base:** `187bb92` · **Commit de tooling:** `94c2a6b` (o commit seguinte traz tracker/docs/relatórios).
**Escopo:** validar bootstrap, sintaxe/`--help`/`--dry-run` dos scripts, alvos Makefile, coverage/fixture e gate de fidelidade. **Não foi executado build ARM64 completo nesta entrega** (ver §4).

## 1. `bootstrap.sh`

`bash tools/phase3/bootstrap.sh` → **PASS**:
- SDK/toolchain: `sdk/toolchain/bin/aarch64-buildroot-linux-gnu-{gcc,objcopy,readelf,strip}`, `sdk/SDL2/include/SDL.h`, `sdk/rootfs/usr/lib/libSDL2-2.0.so.0` (libs EGL/GLESv2/drm/gbm presentes).
- Donor: `/home/luiz/dev/oot-rgds-phase3/repo/donor`, HEAD `2e5f586466b95fd64eb82914a1fc5e83e3de3f94` (pin OK), sem `extracted`/`baserom.z64`/`build/ntsc-1.0`.
- Plan baseline: `/home/luiz/dev/oot-rgds-phase3/work/romfree-plan-baseline` completo (`plan.json`, `payload.json`, `layout.json`, `romfree-inputs.stamp`, `reserve.s`, `generated/...`, `declarations/`); `plan.json` sha256 `68586a5df040cb378a0fe4d31f43e2459029c2d9724e1492bad8056b92bf3fd0`.
- Artefatos gerados (sem tocar donor/fontes): `P3/logs/phase3-env.sh`, `P3/logs/donor-plan-check.json`.

## 2. Scripts de build — comandos reproduzíveis (testados em `--dry-run`)

```bash
# Referência (a partir de um checkout baseline 187bb92; donor separado)
bash tools/phase3/build-reference.sh --worktree "$P3_ROOT/repo" --donor "$P3_ROOT/repo/donor" \
  --plan "$P3_ROOT/work/romfree-plan-baseline" --dry-run
# → make -C "$DONOR" -f "$WORKTREE/Makefile.native" -j4 RGDS_ROMFREE=1 RGDS_ASSET_PLAN="$PLAN" \
#       TARGET_PAGE_SIZE=4096 RGDS_PRIVATE_AUTOSAVE=0 CC=<gcc bootlin> OBJCOPY=<objcopy> \
#       SDL_CFLAGS="-I$SDK/SDL2/include" \
#       SDL_LIBS="-L$SDK/rootfs/usr/lib -Wl,-rpath-link,$SDK/rootfs/usr/lib -l:libSDL2-2.0.so.0" \
#       native-romfree-player

# Experimental (plan novo preparado sem rede; default $P3_ROOT/work/romfree-plan-exp-<ts>)
bash tools/phase3/build-experimental.sh --worktree "$PWD" --dry-run

# Sequência completa
bash tools/phase3/build-all.sh --dry-run --worktree "$PWD" --plan-exp /tmp/... --ref-worktree "$PWD" \
  --plan-ref "$P3_ROOT/work/romfree-plan-baseline"
```

Resultado: `bash -n` OK nos 9 scripts (`common.sh` + 8 wrappers); `--help` exit 0; dry-runs mostram o comando make exato acima. **Build real não foi rodado** porque o donor compartilhado tem modificações de outra frente e não queremos escrever em `P3/repo/donor/build` (ver `KNOWN_ISSUES.md` §1–2). A referência baseline existente permanece preservada e conferida por hash (`reports/BASELINE_REPORT.md`).

## 3. Testes executados neste worktree

| Verificação | Resultado | Evidência |
|---|---|---|
| `make test` | **exit 0**; 543 linhas, 173 `PASS`, 0 `FAIL`/`ERROR` | `P3/logs/p3-tooling-make-test.log` |
| `python3 tools/check_phase3_coverage.py --tracker IMPLEMENTATION_TRACKER.md --reports-dir reports` | **PASS** 325/325, 0 erros, 0 avisos | `reports/PHASE3_COVERAGE.{md,json,csv}` |
| `python3 tests/phase3_tooling_fixture.py` | **PASS** (positivo/negativo, tracker real, scripts `bash -n`/`--help`) | execução direta; `tests/phase3_tooling_fixture.py` |
| `bash tools/phase3/run_fidelity_gate.sh --worktree "$PWD"` | **exit 0**: 21 PASS, 0 FAIL, 4 SKIP | `P3/logs/fidelity-gate-20261225-132511.log/.json` |
| `bash tools/phase3/run_audio_gate.sh --worktree "$PWD" --log /tmp/opencode/audio-gate-test.log` | **PASS**: `make test-audio` OK | `P3/logs/p3-tooling-audio-gate-test.log` |
| `make test-shaders` | **OK** (parity 2×, material key refs, alpha proof; `SKIP` para `tests/phase3_*shader*` ausentes) | `P3/logs/p3-tooling-t-shaders.log` |
| `make test-audio` | **OK** (audio pump clock, runtime audio, phase3 suspend/input/audio; `SKIP` fixtures `phase3_*audio*` ausentes) | `P3/logs/p3-tooling-t-audio.log` |
| `make test-replay` | **OK** (`SKIP` fixtures `phase3_*replay*`) | `P3/logs/p3-tooling-t-replay.log` |
| `make test-presentation` / `make test-renderer` | **OK** (compositor/alvos/panel/GLES; `SKIP` extras) | `P3/logs/p3-tooling-t-present.log`, `p3-tooling-t-render.log` |
| `make test-sanitizers` | **OK** (UBSan clock/identity/audio-clock/settings/overlay) | `P3/logs/p3-tooling-t-san.log` |
| `make test-kms-mock` | **exit 0 com SKIP claro** (nenhum `tests/phase3_*kms*`) | `P3/logs/p3-tooling-t-kms.log` |
| `make shader-isa-report` / `make shader-diff` | **exit 2 com mensagem clara** (scripts das equipes shader ausentes) | `P3/logs/p3-tooling-t-isa.log`, `p3-tooling-t-diff.log` |
| `bash tools/phase3/package.sh --dry-run --runtime ... --link-report ...` | **OK** (fallback `tools/native_romfree_package.py`; sem `pack_phase3.py`) | `/tmp/opencode/...` |
| `bash tools/phase3/verify-package.sh` (referência baseline) | **PASS** (ZIP `acfa94e5…`, ELF `23e3520b…`, runtime `0ffc4f60…`; p19 archive gate OK antes dos commits) | executado antes dos commits; após commits o p19 é SKIP com aviso |

### Detalhe do gate de fidelidade (`fidelity-gate-20261225-132511`)

- PASS (21): coverage-tracker, make-test, shader-source-parity, p110_mote_alpha_probe, p110_clip_depth_probe, p110_visual_report `--self-test`, native_architecture_fixture, native_workspace_delta_fixture, native_build_contract_fixture, native_external_auth_fixture, romfree-auth, romfree-package (com `AARCH64_CC=$CC`), p0-package-boundary, p0-candidate, p1-validation-gate, tool_fixtures, phase1_prep_fixtures, native_architecture_gate, native-overlay-gate, native_save_ownership, phase3_tooling_fixture.
- SKIP (4): `p1_depth_reference.py`, `p1_fog_clip.py`, `p1_combiner_key.py`, `test-donor-renderer.sh` — motivo: donor compartilhado modificado além da `BASE_TREE` `97f23445…` (FID-16 em staging). Se donor estiver limpo, o gate executa e falha normalmente em regressão.
- O primeiro run (`132421`) falhou em `romfree-package.py` por falta de `AARCH64_CC` (corrigido no wrapper com `AARCH64_CC="$CC"`) e em `test-donor-renderer.sh` pelo donor sujo; ambos tratados, sem alterar testes originais.

## 4. Pendências de build/pacote

1. Rodar `build-reference.sh --clean` num checkout baseline limpo (não no worktree com commits de tooling) e confirmar `runtime.fixed` = `0ffc4f60…` e `link-report` idêntico; preservar `reference/baseline-player`.
2. Rodar `build-experimental.sh --worktree "$PWD" --clean` com donor limpo (BASE_TREE) e plan novo; anexar `link-report.json` e sha256 do runtime.
3. Integrar `tools/pack_phase3.py` (outra equipe) ou confirmar fallback; empacotar e rodar `verify-package.sh` no pacote gerado (com `source_commit == HEAD` para p19).
4. Receber fixtures/scripts das outras equipes (`tests/phase3_*`, `shader_isa_report`, `shader_diff`, fuzz/PCM golden) e rodar `make test-all`/`run_fidelity_gate --strict`.
5. Executar campanha física futura somente com autorização (G7/`NEEDS_HARDWARE`).
