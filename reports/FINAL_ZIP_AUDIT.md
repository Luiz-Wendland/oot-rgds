# Auditoria independente final do ZIP experimental Phase 3 (revisão 2)

**Data:** 2026-12-25  
**Worktree:** `/home/luiz/dev/oot-rgds-phase3/work/wt-finalverify`  
**Branch:** `p3/finalverify` (base `501cdf5c3cd3e0ab99edd2f1f0f11ed42d5a32a9`, auditoria anterior em `3a98dcf`)  
**Escopo:** auditoria estática/offline, somente leitura, sem hardware, SSH, rede ou execução de jogo; nenhum arquivo em `dist/` ou no repo principal foi alterado. Novos arquivos: apenas este relatório e `reports/evidence/final_zip_audit.json`. A verificação usou `tools/phase3`/docs do snapshot read-only de `c7e7a` extraído via `git archive` em `/tmp/opencode/finalzip-audit2/src` (o branch `p3/finalverify` permanece em `501cdf5` + relatórios).  
**Substitui:** auditoria anterior do ZIP `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`.

**Veredito:** **candidato de revisão offline** (`offline review candidate`). O ZIP reconstruído está estruturalmente íntegro, fechado e vinculado por hash ao runtime/link-report de `c7e7a`, com as correções de launcher/docs confirmadas, mas **não é release público nem aprovado fisicamente**: **G6 está bloqueado** (licença/proveniência, incluindo as 4 funções LIC-03 compiladas) e **G7 não foi executado** (campanha física pendente). `runtime_reconstruction_verified=false`, `package_approved=false`, `physical_test=false`, `public_release_approved=false` no report.

## 1. Hashes e vínculos

| Artefato | Bytes | SHA-256 |
|---|---:|---|
| `dist/oot-rgds-plus-1024-phase3-experimental.zip` | 17.114.875 | `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85` |
| `work/player-final-2/runtime.fixed` | 58.944.728 | `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb` |
| `work/player-final-2/link-report.json` | 751 | `a71914a00b0947f85e11b6e0ceade4a3085a6cb2f28cf611ac89f781a7b6aefc` |
| `reports/evidence/final-package-report.json` | 2.600 | `b33a9c8065d39e98b43d0fac945f612746c797bf7a3c273b92290224bf9a8080` |
| `dist/oot-rgds-plus-phase3-reference.zip` | 16.873.512 | `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4` |
| `game.elf` selado dentro do ZIP | 11.207.800 | `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf` |
| `recipe.json` dentro do ZIP | 5.541.780 | `4ca1126405d709f5fb0bbdb12f12c19e4905bb868ad1d1c467e2020e1c1f067a` |

Conferências:

- ZIP: hash e tamanho iguais aos do `final-package-report.json` e ao `logs/final-pack-2.log`.
- `runtime.fixed`: hash/tamanho iguais a `link-report.runtime_sha256`/`runtime_bytes` de `work/player-final-2`; é **unsealed**, com `debug_info` e `not stripped` (não é o ELF distribuído). O diretório antigo `work/player-final-1` continua com os artefatos da revisão anterior e não foi usado nesta auditoria.
- `link-report.json`: SHA `a71914a0...` igual a `report.link_report_sha256` e à cópia `logs/build-experimental-20261225-144806.link-report.json`.
- `game.elf`: SHA igual a `report.elf_sha256`, `report.audit.runtime.elf_sha256` e `recipe.runtime_sha256`.
- `recipe.json`: SHA igual a `report.recipe_sha256` e `report.audit.runtime.recipe_sha256`; `reference_contract_sha256=95ee1f7a518d27f6bc7ecd4ffd1e7f34fca54b06539470d78f973462de853c7d` igual em recipe e report.
- `source_commit` `c7e7a1574c3e2b415ad1a7e50c8057823bbc7c70` igual em report e link-report.
- `dist/oot-rgds-plus-phase3-reference.zip`: `sha256sum -c reference/BASELINE_SHA256SUMS` → **5/5 SUCESSO**; o relatório de referência também casa seu `zip_sha256` (`source_only_zip_review_candidate`, `187bb92e...`).

## 2. Comandos executados e RC

| Comando | RC | Resultado |
|---|---:|---|
| `sha256sum` dos artefatos e `sha256sum -c reference/BASELINE_SHA256SUMS` | 0 | todos os hashes conferem |
| `python3 <snapshot c7e7a>/tools/phase3/verify_phase3_zip.py <ZIP> --json` | 0 | `status=phase3_archive_verified`; `files=40`, `directories=2`, 6 launchers; saída **idêntica** a `logs/final-verify-phase3-zip.json` e a `report.audit` |
| `P3_ROOT=... bash <snapshot c7e7a>/tools/phase3/verify-package.sh --zip <ZIP> --report reports/evidence/final-package-report.json --link-report work/player-final-2/link-report.json --runtime work/player-final-2/runtime.fixed` | 0 | `PASS: ZIP/ELF/runtime/report Fase 3 auditados`; `PASS: verify-package OK ... [phase3_experimental_zip_built; p19 legado não se aplica]` |
| `python3 <snapshot c7e7a>/tools/phase3/audit_compat.py <ZIP> --sdk <sdk> --json-out /tmp/... --md-out /tmp/...` | 0 | `status=warn`, 1 alvo, **0 erros**, 1 warning (`LICENSE` ausente/não amplo, G6), 55 checks; difere da evidência existente só nos caminhos temporários `/tmp/rgds-compat-p3-*` |
| `bash -n` nos 6 launchers extraídos + `phase3-launch.sh` | 0 | 7/7 sintaxe válida |
| `python3 -m py_compile` em `phase3_coexist.py` + 26 módulos `prep/*.py` | 0 | 27/27 compilam |
| `python3 <snapshot c7e7a>/tests/p3_profiles_launcher_fixture.py` | 0 | PASS; smoke com `game.elf` **mock** em diretório temporário (sem jogo real): perfis/env, KMS→SDL fallback único, diagnóstico e coexistência |
| `python3 <snapshot c7e7a>/tests/p3_profiles_module_fixture.py` | 0 | PASS; tabela C de perfis iguala tabela Python/launchers |
| Extração e `verify_phase3_zip.py` (snapshot c7e7a) em `/tmp/opencode/...` com espaços no caminho | 0 | PASS; modos 755/644 preservados |

`logs/final-verify-phase3-zip.json`, `logs/final-verify-package.log` e `logs/final-audit-compat.log` reproduzem os resultados acima. A evidência `reports/evidence/audit_compat_final_zip.json` também casa (status `warn`, 0 erros, 1 warning), descontando caminhos temporários.

## 3. ELF selado (`game.elf` do ZIP)

`file`: `ELF 64-bit LSB executable, ARM aarch64, version 1 (SYSV), dynamically linked, interpreter /lib/ld-linux-aarch64.so.1, for GNU/Linux 3.7.0, not stripped`.

Comandos `LC_ALL=C readelf -hW/-lW/-dW/-VW/-sW`:

- **ELF64, little-endian, `ET_EXEC`, AArch64**, entry `0x20004480`, 1.651 seções, 9 program headers, `e_flags=0`.
- **Interpreter:** `/lib/ld-linux-aarch64.so.1`.
- **NEEDED exatamente 4 permitidos:** `libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1`.
- **Sem** `RPATH`/`RUNPATH`/`SONAME`/`TEXTREL`; `BIND_NOW` + `GNU_RELRO`; sem referências Vulkan (`libvulkan`/`vkCreate`: 0).
- **GLIBC:** exigências `2.17`, `2.27`, `2.33`, **máximo `2.34`**.
- **Sem paths de host** (`/home`, `/tmp`, `/root`, `/Users`, `/mnt`, `/opt`, `/workspace`) no ELF selado: 0 hits; sem seções de debug.
- Sealed ROM-free: 1006 `asset sections` NOBITS (1152 seções NOBITS no total), 173 overlay spans, 1179 ranges no recipe (format 2, unresolved `[]`), page size 4096, `romfree=true`.

### Bloqueio G6 — símbolos LIC-03 presentes

Presentes no `.symtab` do `game.elf` selado (ELF não-stripped) e também em `work/player-final-2/runtime.fixed`:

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
- **Defaults internos de `phase3-launch.sh` corrigidos:** a tabela `case "$profile"` agora bate com `profile_table.py` em todos os 6 perfis (ex.: `optimized` `d_shader=0 d_texture=0`, `experimental_gles` `d_shader=1 d_texture=1`), eliminando o WARN da auditoria anterior. O arquivo empacotado é byte-idêntico ao de `c7e7a`.
- **Docs empacotados atualizados:** `INSTALL.md`, `README-PHASE3.md` e `THIRD_PARTY_NOTICES.md` são byte-idênticos ao repo em `c7e7a`; o `INSTALL.md` **não é mais template**—não contém “hash a preencher”/“não contém o ZIP final”, referencia o ZIP experimental, os relatórios/`SHA256SUMS`, G6 bloqueado/G7 não executado e que 60 Hz não é promessa de 60 FPS.
- `THIRD_PARTY_NOTICES.md`: cobre libultraship/Miyoo/DejaVu e tabela de projetos, mas **não** contém atribuição/texto de Dobra, nem texto completo de stb/MIT ou zlib da SDL2 (LIC-06, G6).
- **Licença:** `LICENSE` não está no ZIP; o `LICENSE` do repo (186 B) não é licença ampla e remete a notices (G6). `audit_compat` registra apenas esse warning.

## 5. `source_commit` e relação com o worktree

- ZIP/report/link-report: `source_commit=c7e7a1574c3e2b415ad1a7e50c8057823bbc7c70`; o link-report descreve `source_only_full_link_verified_unsealed` com `runtime_sha256=eb6ed3b5...` e `runtime_bytes=58.944.728`.
- `c7e7a15` é descendente de `501cdf5` (7 commits no intervalo, vindos de relatórios/tracker/auditoria e do próprio `c7e7a15`); nesse intervalo mudaram apenas arquivos de raiz (docs), 24 `reports/` e 5 `tools/` (`INSTALL_PHASE3.md`, `make_deliverables.py`, `pack_phase3.py`, `phase3-launch.sh`, `README_PHASE3.md`). **Nenhuma fonte em `port/` mudou** entre `9f0ce05` e `c7e7a` (`port-diff-count=0`).
- O branch `p3/finalverify` deste worktree está em `3a98dcf` (base `501cdf5` + auditoria anterior) e **não contém** `c7e7a`; por isso a verificação rodou com snapshot read-only de `c7e7a`, sem merge/edição de código. Isso registra a relação pacote→fonte; **não** declara runtime reconstruído/verificado (`runtime_reconstruction_verified=false`) nem validação física.

## 6. Entregáveis finais em `dist/`

Estado na auditoria e complemento pós-auditoria:

- **Auditados aqui:** `dist/oot-rgds-plus-1024-phase3-experimental.zip` (`d963cd75...`, modo `0600`) e `dist/oot-rgds-plus-phase3-reference.zip` (`acfa94e5...`, `0644`), mais locks vazios.
- **Gerados pelo lead após a auditoria (em `dist/`, não em `dist/final/`):**
  - `oot-rgds-phase3-debug-symbols.zip` (hash final em `dist/SHA256SUMS`);
  - `oot-rgds-phase3-review.zip` (hash final em `dist/SHA256SUMS`);
  - `INSTALL.md` — `4a5eeebb82b11239cf97544c9f8193d8358eb9849ef58cd7c768bca0e6d4fc77`;
  - `SHA256SUMS` — cobre os cinco artefatos (`sha256sum -c` 5/5 SUCESSO).
- Essa geração foi conferida por `sha256sum -c` e `unzip -t` (CRC íntegro), mas os ZIPs de debug/revisão não passaram por uma segunda auditoria de conteúdo nesta rodada.

## 7. Tabela de checks

| Check | Status | Detalhe |
|---|---|---|
| SHA-256 ZIP ↔ report ↔ log de build | PASS | `d963cd75...`, 17.114.875 bytes |
| Hash runtime ↔ link-report; hash link-report ↔ report | PASS | `eb6ed3b5...`; `a71914a0...` |
| ZIP de referência ↔ `BASELINE_SHA256SUMS` | PASS | `acfa94e5...`; 5/5 arquivos conferem |
| `elf_sha256`/`recipe_sha256`/`reference_contract_sha256`/`source_commit` | PASS | todos casam entre report, ZIP, recipe e link-report |
| `verify_phase3_zip.py --json` (tools c7e7a) | PASS | RC 0, `phase3_archive_verified`, 40 arquivos/2 dirs |
| `verify-package.sh` (tools c7e7a) | PASS | RC 0, PASS; p19 legado não se aplica |
| `audit_compat.py` regenerado (tools c7e7a) | PASS | RC 0, status `warn`, 0 erros, 1 warning (licença/G6) |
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
| Defaults de `phase3-launch.sh` vs `profile_table.py` | PASS | corrigidos; os 6 perfis batem (era WARN na revisão 1) |
| Docs empacotados vs repo c7e7a / sem template | PASS | byte-idênticos; `INSTALL.md` atualizado, sem placeholder (era WARN na revisão 1) |
| Smoke de launcher (mock) e extração com espaços | PASS | RC 0; mock em temp, sem jogo real |
| Relação `c7e7a` → worktree `501cdf5`/`3a98dcf` | PASS | `c7e7a` descendente; só docs/reports/tools mudaram; 0 diff em `port/` |
| Flags de não-aprovação no report | PASS | `runtime_reconstruction_verified=false`, `package_approved=false`, `physical_test=false`, `public_release_approved=false` |
| **G6 — licença/proveniência / LIC-03** | **FAIL (bloqueio G6)** | `LICENSE` ausente/não amplo; 4 símbolos LIC-03 compilados; LIC-04 privado; avisos LIC-06 incompletos |
| **G7 — campanha física** | **WARN (não executado)** | `physical_test=false`; nenhuma alegação de 60 Hz/scanout físico |
| Entregáveis finais em `dist/` | PASS (pós-auditoria) | debug-symbols/review/INSTALL/SHA256SUMS gerados pelo lead; `sha256sum -c` 5/5 e `unzip -t` OK; conteúdo não reauditado |

## 8. Bloqueios e limitações

- **G6 — bloqueado:** decisão humana de licença/proveniência; `LICENSE` não é licença ampla e não acompanha o ZIP; **as 4 funções LIC-03 (`Camera_Normal1`, `Camera_Unique1`, `Minimap_Draw`, `EnEncount1_SpawnStalchildOrWolfos`) seguem compiladas no ELF**; `recipe.json` é metadado derivado de referência privada (LIC-04); avisos de terceiros incompletos (LIC-06); arte/capturas e logs privados permanecem no repo (LIC-05/LIC-07), embora fora do ZIP.
- **G7 — não executado:** sem hardware/SSH/rede/teste físico; nada aqui comprova boot, 60 imagens distintas/s, scanout KMS, áudio, touch, suspend ou térmica. O SDK local é subset rootfs v0.5.0 incompleto; `glibc` do toolchain (2.41) não substitui BananaOS 0.8.1 real.
- Auditoria estática não executa o jogo; o “smoke” foi apenas fixture com `game.elf` mock em diretório temporário.
- Os ZIPs de debug/revisão e `SHA256SUMS`/`INSTALL.md` foram gerados pelo lead em `dist/` após esta auditoria (seção 6); não alteram o veredito offline/G6/G7.

**Conclusão:** o ZIP experimental reconstruído é adequado como **candidato de revisão offline** com cadeia de hashes, closure e correções de launcher/docs verificadas. **Não** é release público, não é aprovado para redistribuição e não substitui a campanha física (G7) nem a decisão humana de licença/proveniência (G6).
