# DECISIONS — Fase III Tooling/Tracker/Build/Cobertura

Registro das decisões desta entrega (branch `p3/tooling`, base `187bb92`). Decisões de arquitetura da Fase 2 são **preservadas** e não reabertas sem evidência nova.

## D-TOOL-01 — Tracker em duas colunas de estado (contrato × operacional)

- **Decisão:** manter `status` estritamente nos 10 estados permitidos pelo contrato (`PREEXISTING`, `IMPLEMENTED`, `IMPLEMENTED_EXPERIMENTAL`, `VERIFIED_OFFLINE`, `PARTIALLY_VERIFIED`, `NEEDS_HARDWARE`, `BLOCKED_EXTERNAL`, `REJECTED`, `SUPERSEDED`, `NOT_APPLICABLE`) e adicionar `status_fase3` (`PENDENTE`, `EM_ANDAMENTO`, `CONCLUIDO`, `AGUARDA_INTEGRACAO`, `NAO_SE_APLICA`) para o andamento da Fase III. Não existe estado contratual "PENDING"; não usar `NOT_APPLICABLE` como sentinela de pendência.
- **Motivo:** o prompt exige somente os estados permitidos, mas itens ainda não implementados não podem ser falsamente rotulados como `IMPLEMENTED`/`NOT_APPLICABLE`. A coluna operacional + `Justificativa/decisão` resolve isso sem inventar estado contratual. Itens físicos usam `NEEDS_HARDWARE`; bloqueios externos (licença/oráculo/firmware/upstream/decisão do lead) usam `BLOCKED_EXTERNAL`; pendências offline de outras equipes ficam `PREEXISTING` (quando há base) ou `NEEDS_HARDWARE`/`BLOCKED_EXTERNAL` conforme a condição real, sempre com `status_fase3=PENDENTE`.
- **Governança:** o tracker inicial foi gerado por `tools/phase3/generate_tracker.py` a partir das auditorias; **o lead fará a atualização final** de estados/commits/evidências após integrar as equipes.

## D-TOOL-02 — Cobertura exaustiva e regras de consistência

- **Decisão:** `tools/check_phase3_coverage.py` cobre 325 IDs em 11 universos (R2 130, OP 47, FID 16, EQ 8, ADV 11, RT-I 13, RT-P 12, RT-C 27, LIC 8, U2 45, G 8). `RT-P-00` é a síntese arquitetural (não um dos 52 achados RT) e não entra como ID obrigatório. `ADV-01..11` vêm da Fase 1; `EQ-01..08` são achados extras de fidelidade.
- **Regras:** ausência/duplicata/desconhecido; estado inválido; campos obrigatórios; implementação/integração/compilação declaradas sem commit/evidência/teste; experimento sem flag/ativação/limitação; pendência sem justificativa; `NEEDS_HARDWARE` sem validação física; `BLOCKED_EXTERNAL` sem dependência; `REJECTED`/`SUPERSEDED`/`NOT_APPLICABLE` sem alegação de implementação.
- **Saída:** Markdown + JSON + CSV em `reports/`; exit 1 em falha. Fixture `tests/phase3_tooling_fixture.py` cobre positivos/negativos, tracker real e sintaxe/`--help` dos scripts.

## D-TOOL-03 — Build reproduzível sem rede (SDK local, donor pinado, plan novo)

- **Decisão:** todos os scripts usam apenas `$P3_ROOT/sdk/toolchain` (Bootlin GCC 14.3.0, binutils 2.43.1, glibc 2.41), `sdk/SDL2/include`, `sdk/rootfs/usr/lib`; `--help`/`--dry-run`/override por args e `P3_ROOT`/env; `-j` default **4** (máximo padrão 6; `ALLOW_HIGH_JOBS=1` libera).
- **Comando de build (reconstruído do log/workflow):** o build roda a partir do **donor** com `-f "$WORKTREE/Makefile.native"` (o `Makefile.native` usa `NATIVE_ROOT`=worktree e `CURDIR`=donor, gravando objetos em `$DONOR/build/rgds-romfree`):
  `make -C "$DONOR" -f "$WORKTREE/Makefile.native" -j4 RGDS_ROMFREE=1 RGDS_ASSET_PLAN="$PLAN" TARGET_PAGE_SIZE=4096 RGDS_PRIVATE_AUTOSAVE=0 CC="$CC" OBJCOPY="$OBJCOPY" SDL_CFLAGS="-I$SDK/SDL2/include" SDL_LIBS="-L$SDK/rootfs/usr/lib -Wl,-rpath-link,$SDK/rootfs/usr/lib -l:libSDL2-2.0.so.0" native-romfree-player`
- **Referência:** `build-reference.sh` usa o plan baseline (`work/romfree-plan-baseline`) e preserva `reference/baseline-player/{runtime.fixed,runtime.map,link-report.json}`; se já existir, compara byte-a-byte e não sobrescreve (novo rebuild vai para `rebuild-<ts>`; `--update-reference` faz backup antes).
- **Experimental:** `build-experimental.sh` prepara **plan novo** (timestamped ou `--plan DIR` inexistente) via `tools/native_romfree_build.py prepare --donor --plan --cc` antes de compilar; reutilizar plan existente exige `--reuse-plan`. Sem rede.
- **Limpeza:** o alvo `native-romfree-player` falha se `$DONOR/build/rgds-romfree/player` existir; `--clean` remove somente `$DONOR/build/rgds-romfree` (artefatos de build), nunca fontes. **Não executamos build completo nesta entrega** porque o donor é compartilhado e foi modificado por outra frente (ver `KNOWN_ISSUES.md`).

## D-TOOL-04 — Gate de fidelidade offline com SKIP explícito (sem mascarar regressão)

- **Decisão:** `run_fidelity_gate.sh` executa `coverage`, `make test`, `tests/shader_source_parity.py`, probes `p1_*` (donor), `p110_*` (offline), `test-donor-renderer.sh` (donor+SDL host), auditorias offline e todo `tests/phase3_*.py|.sh`. Dependência ausente vira `SKIP` registrado no log/JSON; se donor está utilizável e o teste falha, é `FAIL` e exit 1. `--strict` transforma SKIP em falha.
- **Donor:** só é considerado utilizável se HEAD == `2e5f5864…` **e** a árvore está limpa contra `BASE_TREE=97f23445…` (o script original de donor renderer exige isso). Donor modificado além da BASE_TREE (ex.: FID-16 em staging) → SKIP com motivo explícito, não resultado falso.
- **Shader parity:** `tests/shader_source_parity.py` usa `git show 0330e221fa0593c9c4409f3602e3d77121cb3ae8:port/gfx_rgds_gles.c`; se o objeto não existe no clone local, o gate faz SKIP com aviso (sem alterar o teste original), ou tenta `git fetch --no-tags --depth=1 origin <sha>` somente com `--fetch-baseline`. Neste clone o objeto existe e o teste passa.
- **Archive gate p19:** `verify-package.sh` roda `tests/p19_archive_gate.py` quando `source_commit` do relatório == HEAD do worktree (exigência do teste original). Após commits sobre a baseline, `verify-package.sh` na referência faz SKIP do p19 com aviso, mas continua validando independentemente SHA/ELF/runtime/report/ZIP; `--require-archive-gate` torna o skip falha.

## D-TOOL-05 — Makefile aditivo e hooks de integração

- **Decisão:** `make test` não foi modificado. Novos alvos são aditivos; cada alvo de subsistema descobre condicionalmente `tests/phase3_*<área>*.py|.sh`, imprime `SKIP` claro quando não há fixture e falha com `PHASE3_STRICT=1`. `shader-isa-report`/`shader-diff` procuram scripts em `tools/phase3/shader_isa_report.{py,sh}` e `tools/phase3/shader_diff.{py,sh}` (ou `SHADER_*_SCRIPT=...`) e falham com mensagem clara se ausentes.
- **Makefile.native:** hooks vazios `RGDS_NATIVE_EXTRA_MODULES`, `RGDS_NATIVE_EXTRA_HOST_FLAGS`, `RGDS_NATIVE_EXTRA_GAME_FLAGS` (append em `NATIVE_MODULES`, `HOST_FLAGS`, `GAME_FLAGS`); nenhum comportamento muda sem defini-los. Ver `reports/INTEGRATION_FLAGS.md`.
- **Flags de build atuais preservadas:** `ARCH := -march=armv8-a`, `OPT := -O2 -g -fno-strict-aliasing -funsigned-char -fno-pie`; sem `-mcpu`/`-O3`/LTO; `TARGET_PAGE_SIZE=4096`; `RGDS_PRIVATE_AUTOSAVE=0`.

## D-TOOL-06 — Empacotador: `pack_phase3.py` tem prioridade, fallback `native_romfree_package.py`

- **Decisão:** `package.sh` procura `PACK_PHASE3`/`--packer`, depois `tools/pack_phase3.py`, `tools/phase3/pack_phase3.py`, `pack_phase3.py`, e usa `tools/native_romfree_package.py` se nenhum existir. Interface esperada (também documentada em `reports/INTEGRATION_FLAGS.md`): `python3 <packer> --runtime FILE --link-report FILE --strip PATH --output ZIP --report JSON`. Por padrão chama `verify-package.sh` ao final (`--no-verify` desliga).
- **Política:** relatório deve manter `physical_test=false`, `public_release_approved=false`, `runtime_reconstruction_verified=false` (gate de release físico/licença separado). `verify-package.sh` valida ZIP/CRC/membros proibidos/executável/ELF hash/launcher `bash -n`/runtime sha.

## D-TOOL-07 — Decisões arquiteturais da Fase 2 preservadas (não reabertas)

- **Núcleo:** manter GBI + record/replay imutável; **não** construir IR/render graph runtime, rewrite de renderer ou backend Mali-only (R2-011, RT-C-01/03/04, R2-117).
- **Fidelidade:** `highp` obrigatório; `mediump`/FP16 refutado; filtro manual/N64 (sem bilinear/bicubic de hardware ou VOP2); sem upscale 320→1024; BLEND-03 atual rejeitado; sem prepass/occlusion/HZ/MSAA/coverage real (R2-103/104/107/108/110/112/113/114/115, RT-C-11/12/22).
- **FID-16:** corrigir bounds OOB (**F**) e buffer de pausa próprio 153.600 B (**E**) são determinísticos/baratos; probe pontual (**C**) é experimental; **B/D rejeitados** (readback por frame mata lazy canonical) — R2-006/123/127, OP-09/FID-16.
- **KMS/scanout:** backend 1:1 + lower independente é hipótese opt-in condicional a A/B físico, sem somar com clear/invalidate e sem prometer 60 Hz — R2-019..030, RT-P-01..10.
- **Pacing/áudio:** `RGDS_P2R_BUDGET=0` default OFF; fila >1/`glFinish`/fences no hot path NO-GO; worker de áudio adiado; cache de shader default-on não é requisito — R2-089/112/113/114/115/128, OP-28/33/45/46/47.
- **CPU/headroom:** otimizações de CPU/áudio/NEON são secundárias à meta de fragmentos; `RGDS_P6_VERTEX_PACK=0` mantido; `PACKED_DITHER=1`/`FILTER_BOUNDS=1` mantidos — R2-075/102/105, RT-C-27.
- **Licença:** LIC-01..08 e G6 bloqueiam release público; ROM-free ≠ licença; não alterar `LICENSE`/artefatos sem decisão humana.

## D-FINAL-01 — Estado integrado prevalece sobre snapshots de frente

- **Estado consolidado (2026-12-25, snapshot `501cdf5`):** seis perfis/launchers, KMS integrado opt-in e flags de shader/textura/censo com consumidores integrados; SDL permanece caminho normal/fallback. Perfis em `tools/phase3/profile_table.py`.
- **Build/pacote final disponíveis:** runtime linkado em `9f0ce05`, 58.944.728 B, SHA-256 `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`; ZIP Phase 3 SHA-256 `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`; ELF selado SHA-256 `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`.
- **Verificação:** `make test-all` final RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS`, 0 FAIL/ERROR (make test isolado: 175 PASS) (`logs/final-test-all-2.log`); ZIP e `audit_compat` finais sem erros estruturais. O log anterior tinha falhas; ambas as execuções permanecem evidência histórica separada.
- **Limite:** G6 bloqueado e G7 não executado. Build/fixtures não provam equivalência global, execução em rootfs 0.8.1 ou 60 FPS. `reports/FINAL_ENGINEERING_REPORT.md` é a referência de estado.

## D-FINAL-02 — Instalação e coexistência do pacote experimental

- **Decisão:** documentar instalação lado a lado da árvore estável, com ROM do usuário colocada apenas na pasta experimental, preservação de saves/config existentes e rollback por launcher estável. A semeadura inicial é permitida apenas se os dados experimentais ainda não existem; nunca sincronizar ou sobrescrever estado experimental automaticamente.
- **Estado de distribuição:** há ZIP Phase 3 experimental identificado por SHA nos docs de instalação. Não chamar o ZIP baseline de pacote Phase 3; o ZIP não é release público, pois G6 está bloqueado.
- **Reversão:** SDL e os perfis Reference/Optimized permanecem rotas controláveis; KMS, shader/textura e censo não são habilitados indiscriminadamente. Não sugerir remover saves/cache para resolver falhas.

## D-FINAL-03 — Claims de desempenho e evidência

- **Decisão:** 1024×768, alvo 60 Hz e três poses são configuração solicitada; não chamar de 60 FPS obtidos. Relatórios offline de ISA, timings de host, counters estimados/modelados e testes fixtures são evidência das respectivas classes, não benchmark do RG DS Plus.
- **Limites:** SDK/rootfs local é subset v0.5.0 incompleto; validação completa requer rootfs v0.8.1 e aparelho. G7 futuro precisa distinguir flip físico por CRTC de host swap rate e incluir as condições listadas em `reports/GATES_G0_G7_STATUS.md`.


## D-FINAL-04 — Identidade do build e resultados finais (2026-12-25)

- Baseline `187bb92e49466f5586a6da11594ab156d599702b`; runtime linkado em
  `9f0ce05`, 58.944.728 B, SHA-256
  `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`.
- ZIP Phase 3 experimental SHA-256
  `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`; ELF selado
  `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`. O ZIP
  reference legado `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`
  não é Phase 3 instalável.
- `make test-all` final registra RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS`, 0 FAIL/ERROR (make test isolado: 175 PASS). Não apaga o histórico de
  falhas do run anterior nem fecha equivalência ampla, G6 ou G7.
- Perfis: shader exact e texture const OFF em optimized/reference/direct_kms/diagnostic;
  ambos ON em experimental_gles/max_experimental. KMS retry de SDL somente no exit
  dedicado `77`, uma vez.
- G6 segue BLOCKED; G7 NEEDS_HARDWARE/não executado. O pacote é experimental, não
  release. Referência canônica: `reports/FINAL_ENGINEERING_REPORT.md`.
