# BASELINE_REPORT — Baseline `187bb92` (Fase III)

**Gerado:** 2026-12-25 · **Fontes (somente leitura):** `logs/baseline-build.log`, `logs/baseline-host-test.log`, `reference/baseline-player/*`, `reference/baseline-package-report.json`, `reference/BASELINE_SHA256SUMS`, `dist/oot-rgds-plus-phase3-reference.zip`.
**Nada foi recompilado/alterado para este relatório**; os dados abaixo são a baseline real observada.

## 1. Identidade

| Campo | Valor |
|---|---|
| Commit baseline | `187bb92e49466f5586a6da11594ab156d599702b` (`Measure GPU composition and effective sampler filters; cover 30 Hz swap stalls`, 2026-12-22 10:23:18 -0300) |
| Donor pin | `2e5f586466b95fd64eb82914a1fc5e83e3de3f94` (HEAD de `P3/repo/donor`; árvore preparada `BASE_TREE=97f23445d370e9279d7ff03d760adc7039143870`; no checkpoint o donor compartilhado tem modificações adicionais de FID-16 fora da BASE_TREE — ver `KNOWN_ISSUES.md`) |
| Toolchain | Bootlin `aarch64-buildroot-linux-gnu-gcc` 14.3.0 / binutils 2.43.1 / glibc 2.41-70 (SDK local `sdk/toolchain`) |
| SDL | headers `sdk/SDL2/include`; libs `sdk/rootfs/usr/lib` (`libSDL2-2.0.so.0.3200.10`) |
| Plan baseline | `work/romfree-plan-baseline` (`plan.json` sha256 `68586a5d…3fd0`; contratos `declarations 2904b5e1…cbaa`, `layout de89cd68…8c11`, `payload 090d66c4…ffec`, `tables 02d67bf6…a75f`) |
| Page size / build | `TARGET_PAGE_SIZE=4096`, `RGDS_ROMFREE=1`, `RGDS_PRIVATE_AUTOSAVE=0`, `-j4` (workflow) |

## 2. Build baseline (ROM-free native player)

| Métrica | Valor |
|---|---|
| Comando reproduzível | `make -C "$DONOR" -f "$WORKTREE/Makefile.native" -j4 RGDS_ROMFREE=1 RGDS_ASSET_PLAN="$PLAN" TARGET_PAGE_SIZE=4096 RGDS_PRIVATE_AUTOSAVE=0 CC="$CC" OBJCOPY="$OBJCOPY" SDL_CFLAGS="-I$SDK/SDL2/include" SDL_LIBS="-L$SDK/rootfs/usr/lib -Wl,-rpath-link,$SDK/rootfs/usr/lib -l:libSDL2-2.0.so.0" native-romfree-player` (worktree `P3/repo`, donor `P3/repo/donor`) |
| Resultado (log) | `BUILD_RC=0`; `Source-only object audit: 766 code objects; 175 inline; 173 overlay reservations`; `Source-only full ARM64 link verified (unsealed)` |
| Tempo (log) | real `0m41,081s`; user `5m25,885s`; sys `0m37,719s` |
| Log | `logs/baseline-build.log` (158.962 B, 1275 linhas) |

### Artefatos preservados em `reference/baseline-player/`

| Arquivo | Tamanho | SHA-256 |
|---|---:|---|
| `runtime.fixed` | 58.349.312 B | `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b` |
| `runtime.map` | 10.157.345 B | `8559654696d586a10c6adfd2ea573ae8377ddc4c1d42372fbf87ab28acea5ebe` |
| `link-report.json` | 751 B | `247a5108c077673af7e9e8722a1c365a233fef078cd3da73009882c0c5e0887f` |

`link-report.json` (conteúdo real):
- `status`: `source_only_full_link_verified_unsealed`
- `source_commit`: `187bb92e49466f5586a6da11594ab156d599702b`
- `contracts`: `declarations 2904b5e1…`, `layout de89cd68…`, `payload 090d66c4…`, `tables 02d67bf6…`
- `runtime_sha256`: `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b`; `runtime_bytes`: 58.349.312
- `reservations`: 1006; `checked_code_gfx_records`: 15
- `runtime_reconstruction_verified`: false; `package_approved`: false; `physical_test`: false

## 3. Pacote/ZIP baseline

| Campo | Valor |
|---|---|
| ZIP | `/home/luiz/dev/oot-rgds-phase3/dist/oot-rgds-plus-phase3-reference.zip` (17 MiB; 33 membros) |
| SHA-256 ZIP | `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4` |
| `reference/baseline-package-report.json` | 684 B; SHA-256 `acc2ae481093f670997db69e3116ef65b303732d7348101854e8fd6c326b1aaa` |
| `status` / `source_commit` | `source_only_zip_review_candidate` / `187bb92e49466f5586a6da11594ab156d599702b` |
| `elf_sha256` (`oot-rgds-plus/game.elf`, 10.999.200 B) | `23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553` (conferido extraindo o membro do ZIP) |
| `needed` | `ld-linux-aarch64.so.1`, `libSDL2-2.0.so.0`, `libc.so.6`, `libm.so.6` |
| `audit` | `asset_sections=1006`, `overlay_spans=173`, `prep_modules=26`, `recipe_format=2`, `recipe_ranges=1179`, `page_size=4096`, `overlay_provenance=true` |
| `reference_contract_sha256` | `95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d` |
| Flags de segurança | `physical_test=false`, `runtime_reconstruction_verified=false`, `public_release_approved=false` |

`reference/BASELINE_SHA256SUMS` (conferido): `runtime.fixed`, `link-report.json`, `baseline-package-report.json`, ZIP e `oot-rgds-baseline-187bb92.tar.gz` (`7e24f6f56fbb2d41ff3f2532939d8240ac05dedc8244fec6c4b3b09bb9fd74ef`).
`tools/phase3/verify-package.sh` na referência: **PASS** (ZIP/ELF/runtime/report e `tests/p19_archive_gate.py` antes dos commits de tooling; ver `reports/BUILD_REPORT.md`).

## 4. Testes host baseline (`logs/baseline-host-test.log`)

| Métrica | Valor |
|---|---|
| Linhas / `PASS` / `FAIL` / `ERROR` | 542 / 173 / 0 / 0 |
| Cobertura | fixtures C (SDL/GLES offscreen, GLES/clock/panel/áudio/replay/render targets/compositor/settings/input/saves) + scripts Python (`phase1_prep_fixtures.py`, `tool_fixtures.py`, `native-overlay-gate.py`, `p0-package-boundary.py`, `p0-candidate.py`, `p1-validation-gate.py`) |
| Log | `logs/baseline-host-test.log` (46.258 B) |

> O `make test` reexecutado neste worktree (branch `p3/tooling`, mesmos fontes de teste + alvos aditivos não incluídos no `test`) terminou **exit 0, 173 linhas `PASS`, 0 `FAIL`**; ver `reports/BUILD_REPORT.md`.

## 5. Limites

- Baseline é um link **não selado/não aprovado para pacote** (`unsealed`, `package_approved=false`, `physical_test=false`).
- Nenhuma medição física/FPS foi feita; o ZIP é "private review candidate" e `LIC-01..08` continuam bloqueando release público.
- `runtime_reconstruction_verified=false` no link-report baseline.
