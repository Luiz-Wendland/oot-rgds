# INTEGRATION_FLAGS — O que outras equipes/lead precisam no Makefile

Este worktree **não editou código de outros subsistemas**. Abaixo está o contrato para o lead integrar os módulos/flags/testes das equipes sem quebrar `make test` nem o build ROM-free.

## 1. `Makefile.native` — hooks já preparados (vazios por padrão)

```make
RGDS_NATIVE_EXTRA_MODULES ?=
RGDS_NATIVE_EXTRA_HOST_FLAGS ?=
RGDS_NATIVE_EXTRA_GAME_FLAGS ?=
HOST_FLAGS += $(RGDS_NATIVE_EXTRA_HOST_FLAGS)
GAME_FLAGS += $(RGDS_NATIVE_EXTRA_GAME_FLAGS)
NATIVE_MODULES += $(RGDS_NATIVE_EXTRA_MODULES)
```

- **Novos módulos `port/p3_*.c` (KMS/lower/display/runtime/etc.)**: adicionar o nome-base (sem `port/` e sem `.c`) em `NATIVE_MODULES` (via `RGDS_NATIVE_EXTRA_MODULES` durante integração ou editando a lista final). Ex.: `RGDS_NATIVE_EXTRA_MODULES="p3_kms_display p3_kms_lower"`; o objeto vai para `$(BUILD)/native/<nome>.o`.
- **Headers novos**: incluir caminhos via `RGDS_NATIVE_EXTRA_HOST_FLAGS`/`RGDS_NATIVE_EXTRA_GAME_FLAGS` (ex.: `-Iport/p3_kms`), ou `HOST_FLAGS`/`GAME_FLAGS` no Makefile.native se a equipe justificar. Evitar alterar `GAME_FLAGS`/`HOST_FLAGS` em regras por-arquivo sem necessidade.
- **Dependências de headers**: o Makefile já usa `-MMD -MP` e `-include $(OBJS:.o=.d)`; headers em `port/` entram automaticamente se incluídos pelos fontes. Headers novos fora de `port/` precisam de include flag.
- **KMS/libdrm**: headers/libs do SDK local `sdk/rootfs/usr/lib` e `sdk/libdrm` (se aplicável) devem entrar em `SDL_CFLAGS`/`HOST_FLAGS`/`SDL_LIBS` (ex.: `-I$SDK/libdrm/...`, `-L$SDK/rootfs/usr/lib -ldrm`). O link final do player usa `$(SDL_LIBS)`; adicionar `-ldrm`/`-lgbm` ali se o backend KMS precisar (não há `libdrm`/`libgbm` no link atual; bibliotecas existem no sysroot).
- **KMS/EGL/GLES**: `SDL_CFLAGS`/`SDL_LIBS` atuais apontam para `sdk/SDL2/include` e `sdk/rootfs/usr/lib` (`libSDL2-2.0.so.0`). Se novos objetos hospedados usarem EGL/GBM/GLES diretamente, adicionar `-lEGL -lGLESv2 -lgbm -ldrm` em `SDL_LIBS` (ou variável separada `PHASE3_KMS_LIBS`) e revisar `readelf -d` (sem RPATH host).
- **Flags de build atuais (preservar):** `ARCH := -march=armv8-a`; `OPT := -O2 -g -fno-strict-aliasing -funsigned-char -fno-pie`; `-std=gnu90` (GAME) e `-std=gnu11` (HOST); **não** adicionar `-mcpu`, `-O3`, LTO, `-ffast-math` sem A/B/D1; `TARGET_PAGE_SIZE=4096`; `RGDS_PRIVATE_AUTOSAVE=0`.
- **Novos switches experimentais**: usar macros `RGDS_P3_*`/`RGDS_P2_*` default OFF quando condicionados; documentar ativação no tracker e nunca ativar default sem A/B/D1/D2; manter `RGDS_P2R_BUDGET=0`, `RGDS_P6_VERTEX_PACK=0`, `PACKED_DITHER=1`, `FILTER_BOUNDS=1`.

## 2. Testes e alvos Makefile (top-level `Makefile`)

Alvos aditivos já existem (não alteram `make test`):

| Alvo | O que procura/roda |
|---|---|
| `test-fidelity` | `tools/phase3/run_fidelity_gate.sh` |
| `test-shaders` | parity + material/alpha/shader pool baseline + `tests/phase3_*shader*.py|.sh` |
| `test-audio` | audio pump/runtime/phase3 suspend baseline + `tests/phase3_*audio*.py|.sh` e `*pcm*` |
| `test-renderer` | GLES/compositor/render_targets/panel baseline + `tests/phase3_*render*.py|.sh` |
| `test-replay` | replay record/state/vertices baseline + `tests/phase3_*replay*.py|.sh` |
| `test-presentation` | compositor/render_targets/panel baseline + `tests/phase3_*present*.py|.sh` |
| `test-kms-mock` | `tests/phase3_*kms*.py|.sh` (SKIP se ausente; `PHASE3_STRICT=1` exige) |
| `test-sanitizers` | UBSan focado baseline + `tests/phase3_*sanitiz*.py|.sh` |
| `test-all` | `test` + todos acima |
| `shader-isa-report` / `shader-diff` | scripts em `tools/phase3/shader_isa_report.{py,sh}` / `tools/phase3/shader_diff.{py,sh}` (ou `SHADER_ISA_SCRIPT`/`SHADER_DIFF_SCRIPT` + `SHADER_*_ARGS`) |
| `check-phase3-coverage` | `tools/check_phase3_coverage.py` |

**Nomes esperados para novas fixtures (descoberta condicional):**
- `tests/phase3_*shader*.py|.sh` (equipe shaders; parity/diff/ISA/testes de shader)
- `tests/phase3_*audio*.py|.sh`, `tests/phase3_*pcm*.py|.sh` (runtime/áudio: hash PCM bit-exato)
- `tests/phase3_*render*.py|.sh`, `tests/phase3_*present*.py|.sh` (shaders/kms)
- `tests/phase3_*replay*.py|.sh` (shaders/donor)
- `tests/phase3_*kms*.py|.sh` (kms; mock/headless)
- `tests/phase3_*sanitiz*.py|.sh` (qualquer equipe)
- `tests/phase3_tooling_fixture.py` já existe (coverage/scripts).
Scripts `.py` rodam com `python3`; `.sh` com `bash`; devem sair 0/não-zero e ser determinísticos/offline (sem donor/ROM quando o alvo é host). Os alvos novos **não** são adicionados a `make test`; o gate unificado é `make test-fidelity`/`test-all`.

## 3. `pack_phase3.py` (outra equipe) — interface e requisitos

`tools/phase3/package.sh` procura `PACK_PHASE3`/`--packer`, depois `tools/pack_phase3.py`, `tools/phase3/pack_phase3.py`, `pack_phase3.py`; se ausente usa `tools/native_romfree_package.py`.

Interface esperada:

```bash
python3 tools/pack_phase3.py --runtime <runtime.fixed> --link-report <link-report.json> \
  --strip <aarch64-buildroot-linux-gnu-strip> --output <ZIP> --report <package-report.json>
```

Requisitos para `tools/phase3/verify-package.sh`:
- `report.status == "source_only_zip_review_candidate"`; `source_commit` igual ao `link-report.source_commit`; `zip_sha256` = sha256 do ZIP; `audit.elf_sha256` = sha256 de `oot-rgds-plus/game.elf` no ZIP; `audit.asset_sections=1006`, `overlay_spans=173`, `page_size=4096`, `recipe_format=2`, `recipe_ranges=1179`, `overlay_provenance=true`; flags `physical_test=false`, `public_release_approved=false`, `runtime_reconstruction_verified=false`.
- ZIP com `Ocarina of Time.sh` e `oot-rgds-plus/game.elf` executáveis (0o111), CRC válido, sem membros duplicados, sem `baserom.z64`/`external-data.bin`/`oot-native.sram`/`.sav`; launcher passa `bash -n`.
- Se `source_commit == HEAD` do worktree, `tests/p19_archive_gate.py ZIP REPORT LINK` também roda (`--require-archive-gate` exige).

## 4. Integrações que o lead deve fazer

1. Rebase/merge de `p3/tooling` na base escolhida (ou cherry-pick dos commits); conferir `Makefile`/`Makefile.native` sem conflito (mudanças aditivas).
2. Aplicar hooks de módulos/flags conforme §1 e revisar `SDL_CFLAGS`/`SDL_LIBS`/`HOST_FLAGS` finais para KMS/libdrm/EGL/GBM.
3. Adicionar um job/etapa CI chamando `bash tools/phase3/run_fidelity_gate.sh` (e `--strict` quando todas as fixtures existirem); o gate já registra `SKIP` de donor/ROM.
4. No CI, garantir clone completo (objeto `0330e221…` presente) ou `--fetch-baseline` explícito.
5. Atualizar `IMPLEMENTATION_TRACKER.md` com commits/evidências finais e rodar `check_phase3_coverage.py` (sem IDs faltantes/duplicados).
6. Não afrouxar `make test` nem `tests/p19_archive_gate.py`/`p0-*`/`p1-validation-gate.py` para fazer o gate passar; resolver causa ou registrar `SKIP` justificado.
