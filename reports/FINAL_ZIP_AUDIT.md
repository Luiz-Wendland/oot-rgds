# Auditoria independente final do ZIP experimental Phase 3

**Data:** 2026-12-25  
**Worktree:** `/home/luiz/dev/oot-rgds-phase3/work/wt-finalverify`  
**Branch:** `p3/finalverify` (base/HEAD `501cdf5c3cd3e0ab99edd2f1f0f11ed42d5a32a9`)  
**Escopo:** auditoria estática/offline, somente leitura, sem hardware, SSH, rede ou execução de jogo; nenhum arquivo em `dist/` foi gerado ou alterado. Novos arquivos: apenas este relatório e `reports/evidence/final_zip_audit.json`.

**Veredito:** **candidato de revisão offline** (`offline review candidate`). O ZIP experimental está estruturalmente íntegro, fechado e vinculado por hash ao runtime/link-report de `9f0ce05`, mas **não é release público nem aprovado fisicamente**: **G6 está bloqueado** (licença/proveniência, incluindo as 4 funções LIC-03 compiladas) e **G7 não foi executado** (campanha física pendente). `runtime_reconstruction_verified=false`, `physical_test=false`, `public_release_approved=false`; `package_approved=false` consta no link-report.

## 1. Hashes e vínculos

| Artefato | Bytes | SHA-256 |
|---|---:|---|
| `dist/oot-rgds-plus-1024-phase3-experimental.zip` | 17.114.224 | `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec` |
| `work/player-final-1/runtime.fixed` | 58.944.728 | `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54` |
| `work/player-final-1/link-report.json` | 751 | `6474c71f64af592a46c3fe3aa22ef2cdf962e78078b23a45e1418b2e7cdcfabe` |
| `reports/evidence/final-package-report.json` | 2.571 | `cff5a4134a6fdeef38046dc11ea379f2ab0471f80915087974a013c569148330` |
| `dist/oot-rgds-plus-phase3-reference.zip` | 16.873.512 | `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4` |
| `game.elf` selado dentro do ZIP | 11.207.800 | `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5` |
| `recipe.json` dentro do ZIP | 5.541.780 | `f61656b0bc124ecf46677f82f2dd6171546df494274393f09599a6b4df21374a` |

Conferências:

- ZIP: hash e tamanho iguais aos do `final-package-report.json` e ao artefato construído em `logs/final-pack.log`.
- `runtime.fixed`: hash/tamanho iguais a `link-report.runtime_sha256`/`runtime_bytes`; `runtime.fixed` é **unsealed**, com `debug_info` e `not stripped` (não é o ELF distribuído).
- `link-report.json`: SHA `6474c71f...` igual a `report.link_report_sha256` e à cópia `logs/build-experimental-20261225-143213.link-report.json`.
- `game.elf`: SHA igual a `report.elf_sha256`, `report.audit.runtime.elf_sha256` e `recipe.runtime_sha256`.
- `recipe.json`: SHA igual a `report.recipe_sha256` e `report.audit.runtime.recipe_sha256`; `reference_contract_sha256=95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d` igual em recipe e report.
- `source_commit` `9f0ce0520948d056e16cdc16dbcf228f30b6c48d` igual em report e link-report.
- `dist/oot-rgds-plus-phase3-reference.zip`: `sha256sum -c reference/BASELINE_SHA256SUMS` → **5/5 SUCESSO** (`runtime.fixed`, `link-report.json`, `baseline-package-report.json`, ZIP de referência e `oot-rgds-baseline-187bb92.tar.gz`); o relatório de referência também casa seu `zip_sha256` (`source_only_zip_review_candidate`, `187bb92e...`).

## 2. Comandos executados e RC

| Comando | RC | Resultado |
|---|---:|---|
| `sha256sum` dos artefatos e `sha256sum -c reference/BASELINE_SHA256SUMS` | 0 | todos os hashes conferem |
| `python3 tools/phase3/verify_phase3_zip.py <ZIP> --json` | 0 | `status=phase3_archive_verified`; `files=40`, `directories=2`, 6 launchers; saída **idêntica** a `logs/final-verify-phase3-zip.json` e a `report.audit` |
| `bash tools/phase3/verify-package.sh --zip <ZIP> --report reports/evidence/final-package-report.json --link-report work/player-final-1/link-report.json --runtime work/player-final-1/runtime.fixed` | 0 | `PASS: ZIP/ELF/runtime/report Fase 3 auditados`; `PASS: verify-package OK ... [phase3_experimental_zip_built; p19 legado não se aplica]` |
| `python3 tools/phase3/audit_compat.py <ZIP> --sdk <sdk> --json-out /tmp/... --md-out /tmp/...` | 0 | `status=warn`, 1 alvo, **0 erros**, 1 warning (`LICENSE` ausente/não amplo, G6), 55 checks; difere da evidência existente só nos caminhos temporários `/tmp/rgds-compat-p3-*` |
| `bash -n` nos 6 launchers extraídos + `phase3-launch.sh` | 0 | 7/7 sintaxe válida |
| `python3 -m py_compile` em `phase3_coexist.py` + 26 módulos `prep/*.py` | 0 | 27/27 compilam |
| `python3 tests/p3_profiles_launcher_fixture.py` | 0 | PASS; smoke com `game.elf` **mock** em diretório temporário (sem jogo real): perfis/env, KMS→SDL fallback único, diagnóstico e coexistência |
| `python3 tests/p3_profiles_module_fixture.py` | 0 | PASS; tabela C de perfis iguala tabela Python/launchers |
| Extração e `verify_phase3_zip.py` em `/tmp/opencode/...` com espaços no caminho | 0 | PASS; modos 755/644 preservados |
| `python3 tools/audit_package.py <ZIP>` (legado, extra) | 1 | rejeita layout Phase 3 (`unexpected or duplicate ZIP member: 'Ocarina of Time - Diagnostic.sh'`); ferramenta antiga do pacote de referência, superada por `verify_phase3_zip.py`/`audit_compat.py` |

`logs/final-verify-phase3-zip.json`, `logs/final-verify-package.log` e `logs/final-audit-compat.log` reproduzem os resultados acima. A evidência `reports/evidence/audit_compat_final_zip.json` também casa (status `warn`, 0 erros, 1 warning), descontando caminhos temporários.

## 3. ELF selado (`game.elf` do ZIP)

`file`: `ELF 64-bit LSB executable, ARM aarch64, version 1 (SYSV), dynamically linked, interpreter /lib/ld-linux-aarch64.so.1, for GNU/Linux 3.7.0, not stripped`.

Comandos `LC_ALL=C readelf -hW/-lW/-dW/-VW/-sW`:

- **ELF64, little-endian, `ET_EXEC`, AArch64**, entry `0x20004480`, 1.651 seções, 9 program headers, `e_flags=0`.
- **Interpreter:** `/lib/ld-linux-aarch64.so.1`.
- **NEEDED exatamente 4 permitidos:** `libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1`.
- **Sem** `RPATH`/`RUNPATH`/`SONAME`/`TEXTREL`; `BIND_NOW` + `GNU_RELRO`; sem referências Vulkan (`libvulkan`/`vkCreate`/`vk*`: 0 em `readelf -s` e bytes).
- **GLIBC:** exigências `2.17`, `2.27`, `2.33`, **máximo `2.34`**.
- **Sem paths de host** (`/home`, `/tmp`, `/root`, `/Users`, `/mnt`, `/opt`, `/workspace`) no ELF selado: 0 hits (scan de bytes + `audit_compat`: `no_host_paths` pass, debug=0); sem seções de debug.
- Sealed ROM-free: 1006 `asset sections` NOBITS (1152 seções NOBITS no total), 173 overlay spans, 1179 ranges no recipe (format 2, unresolved `[]`), page size 4096, `romfree=true`.

### Bloqueio G6 — símbolos LIC-03 presentes

Presentes no `.symtab` do `game.elf` selado (ELF não-stripped) e também em `work/player-final-1/runtime.fixed`:

| Símbolo | Endereço | Tamanho | Tipo |
|---|---:|---:|---|
| `Camera_Normal1` | `0x20005da0` | 2600 | FUNC GLOBAL |
| `Camera_Unique1` | `0x20006910` | 1104 | FUNC GLOBAL |
| `Minimap_Draw` | `0x20008cd0` | 2044 | FUNC GLOBAL |
| `EnEncount1_SpawnStalchildOrWolfos` | `0x2000d410` | 972 | FUNC GLOBAL |

Conforme `reports/LICENSE_AND_PROVENANCE_STATUS.md` e `docs/development/native-monolith.md:788-822`, essas 4 funções completas do doador não estão liberadas para redistribuição; o empacotador não as remove. Isso **bloqueia G6/release público**.

## 4. Closure, permissões, segurança e conteúdo

- ZIP: 42 membros (40 arquivos + 2 diretórios), CRC válido, nomes canônicos sem traversal/symlink/duplicatas, timestamps normalizados em `2026-01-01 00:00:00`.
- Permissões: 6 launchers `.sh` **755**; `game.elf`, `phase3-launch.sh`, `phase3_coexist.py` **755**; `INSTALL.md`, `README-PHASE3.md`, `THIRD_PARTY_NOTICES.md`, `profiles.json`, `recipe.json` e 26 `prep/*.py` **644**.
- **Sem** ROM (`*.z64/.n64/.v64`/magias ROM), saves (`.sav/.srm/.sra/.rtc`), cache, logs, `options.txt`, imagens/artes, credenciais/segredos; 0 hits em nomes, magias ROM e padrões de segredo.
- `profiles.json` é **byte-exato** ao esperado por `tools/phase3/profile_table.py`; os 6 launchers também. Perfis: `reference`, `optimized` (recomendado), `experimental_gles`, `direct_kms`, `max_experimental`, `diagnostic`. `optimized`: shader/texture/KMS off (`RGDS_P3_SHADER_EXACT=0`, `RGDS_P3_TEXTURE_CONST=0`, `RGDS_DISPLAY_KMS=0`), audio-first=1, budget=0; `experimental_gles`/`max_experimental`: `SHADER_EXACT=1` + `TEXTURE_CONST=1`; `direct_kms`/`max_experimental`: KMS=1 com `sdl_fallback=true`; `diagnostic`: coleta logs + traces.
- `INSTALL.md`, `README-PHASE3.md` e `THIRD_PARTY_NOTICES.md` presentes e byte-idênticos ao repositório; o README e o INSTALL afirmam corretamente que G6 bloqueia, G7 não foi executado e 60 Hz não é promessa de 60 FPS.
- `THIRD_PARTY_NOTICES.md`: cobre libultraship/Miyoo/DejaVu e tabela de projetos, mas **não** contém atribuição/texto de Dobra, nem texto completo de stb/MIT ou zlib da SDL2 (LIC-06, G6).
- **Licença:** `LICENSE` não está no ZIP; o `LICENSE` do repo (186 B) não é licença ampla e remete a notices (G6). `audit_compat` registra apenas esse warning.

## 5. `source_commit` e HEAD

- ZIP/report/link-report: `source_commit=9f0ce0520948d056e16cdc16dbcf228f30b6c48d` (também o commit que alterou `port/banana_main.c`, `port/banana_platform.c/.h`).
- HEAD atual `501cdf5c3cd3e0ab99edd2f1f0f11ed42d5a32a9` é descendente de `9f0ce05` (1 commit depois); o diff `9f0ce05..HEAD` altera somente `tools/native_architecture_gate.py` (gate de arquitetura) e `tools/phase3/golden_expected.json` (goldens de teste revisados). **Nenhum fonte de runtime em `port/` mudou depois de `9f0ce05`.**
- Isso registra a relação pacote→fonte; **não** declara que o runtime foi reconstruído a partir de `501cdf5` nem que há validação física. `verify-package.sh` aceita `phase3_experimental_zip_built` sem rodar o archive gate p19 legado.

## 6. Entregáveis finais em `dist/`

Estado atual de `dist/` (sem alterações):

- **Presentes:** `dist/oot-rgds-plus-1024-phase3-experimental.zip` (modo `0600`) e `dist/oot-rgds-plus-phase3-reference.zip` (`0644`), mais arquivos `.lock` vazios.
- **Ausentes (não gerados; `dist/final/` não existe):**
  - `dist/final/oot-rgds-phase3-debug-symbols.zip`
  - `dist/final/oot-rgds-phase3-review.zip`
  - `dist/final/SHA256SUMS`
  - `dist/final/INSTALL.md`
- O pacote top-level `INSTALL.md` (guia de instalação/rollback gerado por `tools/phase3/make_deliverables.py`) também não foi produzido em `dist/`. O `INSTALL.md` **dentro** do ZIP é o guia interno `tools/phase3/INSTALL_PHASE3.md`, que ainda contém texto obsoleto (“não contém o ZIP Phase 3 final... Hash do ZIP final: a preencher no build final”).

## 7. Tabela de checks

| Check | Status | Detalhe |
|---|---|---|
| SHA-256 ZIP ↔ report ↔ log de build | PASS | `6bc16bd3...`, 17.114.224 bytes |
| Hash runtime ↔ link-report; hash link-report ↔ report | PASS | `9a60dbd1...`; `6474c71f...` |
| ZIP de referência ↔ `BASELINE_SHA256SUMS` | PASS | `acfa94e5...`; 5/5 arquivos conferem |
| `elf_sha256`/`recipe_sha256`/`reference_contract_sha256`/`source_commit` | PASS | todos casam entre report, ZIP, recipe e link-report |
| `verify_phase3_zip.py --json` | PASS | RC 0, `phase3_archive_verified`, 40 arquivos/2 dirs |
| `verify-package.sh` | PASS | RC 0, PASS; p19 legado não se aplica |
| `audit_compat.py` regenerado | PASS | RC 0, status `warn`, 0 erros, 1 warning (licença/G6) |
| ELF AArch64 ELF64 ET_EXEC, `e_flags=0` | PASS | entry `0x20004480`, 1.651 seções |
| Interpreter e NEEDED | PASS | `/lib/ld-linux-aarch64.so.1`; exatamente os 4 permitidos |
| Sem RPATH/RUNPATH/SONAME/TEXTREL/Vulkan | PASS | confirmado `readelf` + scan de bytes |
| GLIBC máx 2.34 | PASS | 2.17/2.27/2.33/2.34 |
| Sem paths `/home`/`/tmp` etc. no ELF selado | PASS | 0 hits; sem debug sections |
| Sealed ROM-free (1006 assets/173 spans/1179 ranges/page 4096) | PASS | recipe format 2, unresolved `[]` |
| Closure exata e permissões 755/644 | PASS | 42 membros; todos os modos corretos |
| Sem ROM/saves/cache/logs/options/imagens/credenciais | PASS | 0 hits de nome/magia/segredo |
| `bash -n` (7 scripts) e `py_compile` (27 módulos) | PASS | todos RC 0 |
| `profiles.json` e launchers vs `profile_table.py` | PASS | byte-exatos; perfis/flags corretos |
| Docs empacotados vs repo | PASS | INSTALL/README-PHASE3/THIRD_PARTY_NOTICES byte-idênticos |
| Smoke de launcher (mock) e extração com espaços | PASS | RC 0; mock em temp, sem jogo real |
| Relação `9f0ce05` → HEAD `501cdf5` | PASS | só gate tooling + golden de teste mudaram |
| Flags de não-aprovação | PASS | `runtime_reconstruction_verified=false`, `physical_test=false`, `public_release_approved=false`; `package_approved=false` no link-report |
| **G6 — licença/proveniência / LIC-03** | **FAIL (bloqueio G6)** | `LICENSE` ausente/não amplo; 4 símbolos LIC-03 compilados; LIC-04 privado; avisos LIC-06 incompletos |
| **G7 — campanha física** | **WARN (não executado)** | `physical_test=false`; nenhuma alegação de 60 Hz/scanout físico |
| `INSTALL.md` empacotado com texto obsoleto | WARN | ainda diz “não contém o ZIP final; hash a preencher” |
| Defaults internos de `phase3-launch.sh` vs perfil | WARN | `d_shader`/`d_texture` de fallback aparecem invertidos vs `profile_table`; launchers exportam os valores corretos, então o fluxo normal não diverge |
| `package_approved` ausente no report | WARN | valor `false` consta no link-report; report só tem os outros três flags |
| Drift documental em `reports/PHASE3_PROFILES_AND_PACKAGING.md` | WARN | tabela §2 diverge de `profile_table.py`/`README-PHASE3.md` para `optimized`/`experimental_gles` |
| Entregáveis finais em `dist/final/` | WARN | debug-symbols/review/SHA256SUMS/INSTALL ausentes; não gerados nesta auditoria |

## 8. Bloqueios e limitações

- **G6 — bloqueado:** decisão humana de licença/proveniência; `LICENSE` não é licença ampla e não acompanha o ZIP; **as 4 funções LIC-03 (`Camera_Normal1`, `Camera_Unique1`, `Minimap_Draw`, `EnEncount1_SpawnStalchildOrWolfos`) seguem compiladas no ELF**; `recipe.json` é metadado derivado de referência privada (LIC-04); avisos de terceiros incompletos (LIC-06); arte/capturas e logs privados permanecem no repo (LIC-05/LIC-07), embora fora do ZIP.
- **G7 — não executado:** sem hardware/SSH/rede/teste físico; nada aqui comprova boot, 60 imagens distintas/s, scanout KMS, áudio, touch, suspend ou térmica. O SDK local é subset rootfs v0.5.0 incompleto; `glibc` do toolchain (2.41) não substitui BananaOS 0.8.1 real.
- Auditoria estática não executa o jogo; o “smoke” foi apenas fixture com `game.elf` mock em diretório temporário.
- Artefatos de `dist/final/` e o `INSTALL.md` top-level ainda precisam ser gerados pelo lead após decisão de curadoria; esta auditoria não alterou `dist/`.

**Conclusão:** o ZIP experimental é adequado como **candidato de revisão offline** com cadeia de hashes e closure verificadas. **Não** é release público, não é aprovado para redistribuição e não substitui a campanha física (G7) nem a decisão humana de licença/proveniência (G6).
