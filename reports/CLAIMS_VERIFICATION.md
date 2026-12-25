# Fase III — verificação independente de números e alegações

Data: 2026-12-25. Revisão read-only da árvore em `p3/claims` (`6a83f30`),
documentos `reports/`, `IMPLEMENTATION_TRACKER.md`, `experiments/phase3_cpu/summary.json`,
logs da Fase III, `reference/`, `dist/` e `work/player-integration-3`. Não houve
SSH, rede, acesso a hardware, build ou alteração fora deste relatório. `reports/TEST_INFRASTRUCTURE.md`
não existe nesta árvore; não foi presumido conteúdo para esse nome.

## Resultado executivo

Os números mais importantes são consistentes quando se mantém o universo de
medição separado: runtime baseline vs runtime experimental, tamanho de seção
vs tamanho reportado pelo `size`, fixture host vs dispositivo, e descrição
estática/modelada vs tráfego ou desempenho medido. Não encontrei um número
`+d`/`+D` usado como placeholder em Markdown de `reports/`.

Há, porém, documentação e inventário operacional desatualizados: o tracker
continua dizendo zero implementações e vários relatórios de integração ainda
chamam flags/módulos de “inertes” ou “não integrados”, embora o HEAD integrado
já os consuma/compile. Isso torna conclusões sobre estado atual e contagens de
coverage não confiáveis sem uma atualização coordenada.

## Achados CF-xx

### CF-01 — Tracker não reflete a integração corrente

- **Severidade: Alta.**
- **Evidência:** `IMPLEMENTATION_TRACKER.md:3-5, 11-28` declara ser checkpoint
  inicial de `p3/tooling` na base `187bb92`, registra **0** `IMPLEMENTED`,
  `IMPLEMENTED_EXPERIMENTAL` e `VERIFIED_OFFLINE`, e diz que o lead fará a
  atualização após integrar equipes. Mas o HEAD auditado é `6a83f30`; há
  módulos P3 compilados em `Makefile.native:106` (`p3_profile`, `p3_diag`,
  `p3_present`, `p3_kms`, `p3_pass_census`), e código/fixtures/logs integrados.
  `reports/PHASE3_COVERAGE.md:3-7` também aponta para `wt-tooling` e reporta
  coverage válida para esse snapshot, não para o conteúdo integrado atual.
- **Impacto:** estados e o resumo de 325 itens não descrevem o HEAD; o “PASS
  325/325” é validação de consistência sintática daquele tracker, não prova de
  completude nem de estado final da integração.
- **Correção sugerida:** gerar novamente tracker e coverage na árvore integrada,
  mapear IDs afetados a commits/testes específicos, manter `NEEDS_HARDWARE` /
  `BLOCKED_EXTERNAL` quando cabível e registrar claramente o commit do snapshot
  validado.

### CF-02 — “Inert / não integrado” contradiz o código integrado

- **Severidade: Alta.**
- **Evidência:** `reports/PHASE3_PROFILES_AND_PACKAGING.md:65-67, 208-212`
  chama `RGDS_P3_SHADER_EXACT`, `RGDS_P3_TEXTURE_CONST` e `RGDS_DISPLAY_KMS`
  inertes e diz que `p3_profile.c` não está no Makefile. No HEAD, o shader lê
  `RGDS_P3_SHADER_EXACT` em `port/gfx_rgds_gles.c:1227`, as settings leem as
  duas flags em `port/rgds_settings.c:150-151`, `platform_display.c` consome
  KMS e `Makefile.native:55,106` define/compila a integração e inclui
  `p3_profile`/`p3_pass_census`. `reports/GLES_AND_RENDER_PASSES.md:266-283`
  ainda pede adicionar `p3_pass_census`; esse pedido é anterior à integração
  em `a1928d8` e ao HEAD.
- **Limite importante:** KMS não é sinônimo de backend efetivamente ativo:
  permanece opt-in, depende de `RGDS_P3_KMS`, runtime/plataforma e hardware.
  O census é opt-in; shader exato é default OFF. “Integrado” descreve build/
  consumo de código, não validação no aparelho.
- **Correção sugerida:** marcar esses trechos como histórico do worktree
  específico ou substituí-los por uma tabela “estado neste commit” com
  default, compilado, flag consumida e validação física separadamente.

### CF-03 — 1024×768/60 é configuração alvo, não resultado de FPS

- **Severidade: Média (risco de leitura enganosa; os relatórios registram as
  ressalvas em outros trechos).**
- **Evidência:** o título `reports/PHASE3_PROFILES_AND_PACKAGING.md:7` diz
  “NATIVE 1024 — 60 FPS fresh-install default”; linhas 13-18 especificam
  preset 1024×768, target 60 Hz, lógica 20 Hz e três poses. Linhas 203-219
  negam validação física/FPS, e `reports/FRAME_PACING_REPORT.md:21-25` explica
  que host swaps não são flips físicos.
- **Correção sugerida:** explicitar já no título/tabela que “60” é target
  configurado e que 1024×768 é resolução solicitada/effective apenas quando
  o backend/plataforma a oferece. Não usar “60 FPS” como desempenho atingido
  sem timestamps de flip físico e campanha.

### CF-04 — Gate PASS tem escopo e skips; não equivale a gate físico/completo

- **Severidade: Média.**
- **Evidência:** `reports/BUILD_REPORT.md:43,55-59` documenta o run
  `132511`: 21 PASS, 0 FAIL, 4 SKIP; os skips incluem três probes e
  `test-donor-renderer.sh`. O JSON posterior
  `logs/fidelity-gate-20261225-140105.json` contém 25 PASS, 0 FAIL, 6 SKIP,
  incluindo `coverage-tracker` e `make-test` explicitamente SKIP por flags,
  além dos quatro testes de donor. `reports/GLES_AND_RENDER_PASSES.md:242-248`
  reporta 148 linhas PASS no `make test` de outro worktree, que para na
  dependência donor ausente. A baseline separada tem 173 PASS em
  `reports/BASELINE_REPORT.md:59-67`.
- **Correção sugerida:** preservar data, worktree/commit, comando, PASS/FAIL/
  SKIP e motivo juntos. Não resumir como “todos os testes passaram” sem
  qualificar o alvo. O gate `140105` é offline; não substitui o `make test`
  ignorado nem os testes donor/retail/físicos.

### CF-05 — “3+2 BOs” e outros bytes não são prova de alocação física/tráfego

- **Severidade: Média.**
- **Evidência:** `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:13-38` descreve
  pools de 3 BOs superiores + 2 inferiores e `:160-165` descreve buffers/FBOs
  inferiores persistentes; o próprio relatório `:5-9, 131-148, 281-313`
  limita os resultados a código/teste offline e mantém validação no aparelho
  pendente. `reports/GLES_AND_RENDER_PASSES.md:134-159, 289-293` identifica
  expressamente os campos D4 como modelo de bytes com 4 B/texel, sem
  compressão/banda medida. `reports/INDEPENDENT_LOWER_SCREEN.md:14-32`
  chama o upscale 3,2× de equivalência C2/C5 e mantém paridade física em C6.
- **Correção sugerida:** manter “implementado no código / fixture” e “modelo”
  nas tabelas-resumo. Não transformar 3+2 em contagem confirmada de BOs
  criados no dispositivo, D4 em tráfego de memória, nem o desenho do caminho
  lower em pixel equivalence física.

### CF-06 — Valores corretos, mas são métricas diferentes

- **Severidade: Informativo; sem erro numérico encontrado.**
- **Baseline:** `reports/BASELINE_REPORT.md:28-40` atribui 58.349.312 bytes e
  SHA-256 `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b`
  a `reference/baseline-player/runtime.fixed`. Recalculei hash/tamanho do
  arquivo preservado: ambos conferem. `reference/BASELINE_SHA256SUMS` também
  é a fonte de integridade declarada.
- **Experimental:** o recibo em
  `logs/build-experimental-20261225-135731.link-report.json` dá 58.854.000
  bytes, SHA-256 `5d56f2f94ac1c84e1a09628bc8a6ef9b7eb8acf3531c65664c115c4cdbaf4177`,
  `source_commit=a1928d8` e `runtime_reconstruction_verified=false`,
  `package_approved=false`, `physical_test=false`. O log de build registra o
  mesmo digest e `BUILD_RC=0`. Rehash independente de
  `work/player-integration-3/runtime.fixed` confirmou digest e 58.854.000
  bytes; o `link-report.json` desse diretório contém o mesmo receipt.
  A diferença para baseline é +504.688 bytes (aprox. +0,865%); isto compara
  dois runtimes/link receipts, não mede desempenho.
- **CPU:** `reports/CPU_ARM64_REPORT.md:21-27, 128-139` reporta
  `.text*` dos nove módulos-núcleo de 129.512 para 130.284 B: +772 B =
  +0,596%, arredondado corretamente a **+0,60%**. Isso não é o delta do
  runtime completo. O agregado `size_text` é 154.593→155.397 B, +0,52%;
  são colunas/métricas distintas. `experiments/phase3_cpu/summary.json`
  separa objetos `host` e `donor_host`; resultados não representam execução
  no Cortex-A55.
- **Bifrost:** `reports/BIFROST_ISA_COMPARISON.md:4, 12-24` contabiliza
  34 fragmentos × 4 variantes (baseline/point/final/all). Os deltas de soma
  FS (-40/-72/-112 instruções) conferem por subtração com a linha baseline
  (3594) e as linhas point (3554), final (3522), all (3482). São contagens
  do harness compilador, não instruções executadas/frame nem ciclos Mali.
- **FID-16:** 320×240×2 bytes = **153.600 B**, como
  `reports/FID16_STATUS.md:12,65-76` afirma; os dois PASS citados são
  fixtures host/checagens offline. O relatório também declara explicitamente
  a ausência de depth real, cena retail e prova física (`:23-27,95-102`).
- **Hash do pacote de referência:** SHA-256 `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`
  em `reports/BASELINE_REPORT.md:42-56` confere com o ZIP lido em `dist/`.

## Números/alegações verificados vs não verificados

| Alegação | Estado independente |
|---|---|
| Baseline `runtime.fixed` = 58.349.312 B + SHA acima | **Verificado** no arquivo de referência e no receipt/documentação. |
| Experimental = 58.854.000 B + SHA acima | **Verificado** no bin-report, log e `work/player-integration-3/runtime.fixed`. |
| Delta runtime = +504.688 B / ~0,865% | **Verificado aritmeticamente**; não é delta de FPS. |
| 34 shaders × 4 variantes; -40/-72/-112 inst | **Verificado** na tabela Bifrost; estático/offline, fixture limitado. |
| `.text` +0,60% | **Verificado** (129.512→130.284 B, nove módulos); não generalizar ao ELF/runtime. |
| 153.600 B FID-16 | **Verificado** por dimensão/tamanho e teste host; não é medida de memória residente do aparelho. |
| Pool 3+2, modos 1024×768 e 3 poses | **Verificado como código/contrato/teste offline**; BOs/modo/poses efetivos no RG DS Plus não verificados. |
| PASS 173 baseline; 21/4 no gate 132511; 25/6 no gate 140105 | **Verificado com escopos distintos**; são PASS/SKIP, não evidência física. |
| FPS físico, page flips, timing Mali/A55, consumo/banda, paridade pixel do painel, primeiro boot/reconstrução final | **Não medidos / não verificados** pelos artefatos examinados. |
| Fidelidade retail e licença/publicação | **Não estabelecidas**; ausência de ROM/cenas e flags de aprovação false permanecem bloqueios separados. |

## Cobertura documental e reprodução

Foram examinados os relatórios nomeados no pedido disponíveis em `reports/`,
incluindo FIDELITY/FID16, shader/Bifrost, direct scanout/lower, CPU, áudio,
frame pacing, GLES/render passes, profiles, BananaOS, build, diagnostics e
baseline; também tracker, summary CPU, logs permitidos, referência e ZIP.
`work/player-integration-3` contém `runtime.fixed`, `runtime.map` e
`link-report.json`; não os trato como evidência de jogo executado. A lista de
arquivos do pedido `TEST_INFRASTRUCTURE.md` não está presente; o material
relacionado consultado inclui `reports/BUILD_REPORT.md`, `PHASE3_COVERAGE.md`
e logs de tooling/gates.

Verificações read-only executadas: `sha256sum` sobre baseline runtime e ZIP;
comparação de link receipts/log; aritmética direta das tabelas de bytes e
instruções; contagem de estados PASS/FAIL/SKIP a partir dos JSONs de gate;
busca por `+d`/`+D` em relatórios Markdown. Sem execução do jogo ou do build.
