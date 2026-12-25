# Revisão adversarial 10/10 — licença, proveniência e empacotamento

**Data:** 2026-12-25  
**Alvo:** repo integrado `/home/luiz/dev/oot-rgds-phase3/repo`, `HEAD=1f1ae8140d4a22f55e1d216a033f6b8f74c7a5a1`, base `187bb92e49466f5586a6da11594ab156d599702b`.  
**Método:** leitura estática e inspeção offline dos artefatos pedidos. Nenhuma alteração foi feita no código, donor, sistema ou auditorias; este relatório é o único arquivo escrito. Não é parecer jurídico nem teste em hardware.

## Parecer executivo

**G6 permanece bloqueado; não aprovar release público nem distribuição física.** O ZIP de teste Phase 3 tem closure controlada e não apresentou ROM/save/cache/log/arte/credencial óbvios; o verificador aceitou-o e os modos internos são coerentes. Isso não corrige a falta de licença ampla, a presença das quatro funções do donor não liberadas no ELF empacotado, nem resolve a proveniência privada do recipe. O arquivo `dist/oot-rgds-plus-phase3-reference.zip` é um artefato anterior, do formato legado, e não passou no verificador da nova closure — não confundir essa incompatibilidade de formato com adulteração.

## Achados

### R10-01 — Quatro funções do donor não liberadas continuam no ELF empacotado

- **Severidade:** Crítica — bloqueio de release.
- **Requisito:** LIC-03 / G6; funções não liberadas no ELF.
- **Evidência:** `reports/LICENSE_AND_PROVENANCE_STATUS.md:21` registra as quatro funções e a nota de proveniência em `docs/development/native-monolith.md:788-822`. Inspecionei `work/player-integration-3/runtime.fixed` e extraí `oot-rgds-plus-1024-phase3/game.elf` de `work/test-pack-integration-3.zip`; `nm -a` encontrou em ambos:
  `Camera_Normal1`, `Camera_Unique1`, `Minimap_Draw` e `EnEncount1_SpawnStalchildOrWolfos`.
  O `runtime.fixed` também está unstripped e contém debug info; portanto a presença não é apenas uma referência textual no recipe.
- **Impacto:** O pacote de teste atual incorpora as funções identificadas pela própria documentação como sem autorização de redistribuição. Selar o ELF e excluir ROM não concede permissão.
- **Correção/teste:** obter autorização documentada dos titulares ou substituir/reimplementar essas funções e revisar proveniência; depois repetir análise de símbolos/código, paridade e os gates G6/G7. Até isso, manter o binário restrito à revisão interna e sem distribuição.
- **Veredito:** **Reprovado para release público/físico.**

### R10-02 — Não há licença ampla, e o pacote não leva `LICENSE`

- **Severidade:** Crítica — bloqueio de release.
- **Requisito:** LIC-01, LIC-02, LIC-06, LIC-08 / G6; avisos e licença.
- **Evidência:** `LICENSE:1-3` apenas remete a notices e nega licença/permissão global. `THIRD_PARTY_NOTICES.md:13-20` identifica upstreams sem licença ampla encontrada e componentes SDL2/stb; não há grant para o conjunto. `THIRD_PARTY_NOTICES.md:315` também exclui arte/capturas da licença de código. O empacotador (`tools/phase3/pack_phase3.py:102-110`) inclui `THIRD_PARTY_NOTICES.md`, mas não `LICENSE`; a closure esperada de `verify_phase3_zip.py:74-90` tampouco inclui LICENSE. Inspeção do ZIP de teste confirma a ausência.
- **Impacto:** O aviso presente é importante, mas não outorga redistribuição nem fecha LIC-02/LIC-06. A ausência do `LICENSE` deixa de acompanhar o próprio texto que explica a limitação, embora incluí-lo, por si só, também não resolva direitos.
- **Correção/teste:** decisão humana/jurídica de direitos do conjunto; matriz componente→origem→trecho→titular/licença e revisão de avisos faltantes (incluindo Dobra conforme o relatório de status). Só após decisão, definir notice/licença apropriada, atualizar closure e verificar que o texto distribuído corresponde à decisão. Não rotular como “open source” ou “licensed” antes disso.
- **Veredito:** **G6 não satisfeito.** Não há correção puramente técnica que substitua a decisão de direitos.

### R10-03 — O recipe distribui metadados derivados de contratos privados ainda não aprovados

- **Severidade:** Alta — bloqueio até revisão/aprovação de proveniência.
- **Requisito:** LIC-04 / G6; metadados privados no recipe.
- **Evidência:** `reports/LICENSE_AND_PROVENANCE_STATUS.md:11,22` documenta que os contratos têm `public_release_approved:false` e classifica o recipe como derivado de referência privada. O ZIP de teste contém `recipe.json` com 1.179 ranges; seus campos incluem endereços, nomes e hashes, além de `reference_contract_sha256=95ee1f7a…`. A closure e o `verify_phase3_zip.py:188-200` verificam integridade/rebinding, não a autorização para divulgar a proveniência. `work/test-pack-integration-3-report.json` marca `public_release_approved:false`.
- **Impacto:** Não encontrei bytes de ROM no recipe (a auditoria estrutural e o empacotamento indicam payload ROM-free), mas isso não prova que hashes/layouts derivados de uma execução privada possam ser publicados.
- **Correção/teste:** revisão explícita de cada contrato e dos campos do recipe pelo responsável de proveniência; aprovar por escrito ou regenerar com fonte/referência cuja divulgação tenha sido aprovada. Guardar a decisão no gate e verificar o novo recipe/ZIP.
- **Veredito:** **Não liberar enquanto não houver decisão documentada.**

### R10-04 — O snapshot do repositório contém arte/capturas e evidências históricas sem auditoria completa de privacidade

- **Severidade:** Alta para publicação do repositório/snapshot; não constatada no ZIP Phase 3 testado.
- **Requisito:** LIC-05 e LIC-07; arte, capturas, logs e privacidade.
- **Evidência:** `git ls-files` confirma `branding/icon.webp`, SVGs em `branding/readme/`, cinco `docs/screenshots/*.png`, além de arquivos em `evidence/` (ZIPs/logs) e `docs/development/history/`. `reports/LICENSE_AND_PROVENANCE_STATUS.md:10,25-26` registra que a arte retrata conteúdo original e que evidências/logs não foram integralmente auditados; `THIRD_PARTY_NOTICES.md:313-315` avisa que branding/capturas não estão cobertos. Já o ZIP `test-pack-integration-3.zip` não contém entradas de imagem, evidence ou logs.
- **Impacto:** Um ZIP de runtime limpo não torna o snapshot fonte, anexos ou evidências apropriados para publicação. A presença no Git também exige cuidado com qualquer exportação/release do repo, não apenas com o pacote de jogo.
- **Correção/teste:** manter esses materiais fora da publicação até triagem arquivo/membro a membro; obter autorização ou substituir arte/capturas; sanitizar/remover dados privados onde necessário. Reauditar o artefato de publicação efetivo, não inferir sua segurança pelo ZIP do jogo.
- **Veredito:** **Bloqueia publicação do snapshot/evidências; não é falha de closure do ZIP atual.**

### R10-05 — Estados de aprovação existem no relatório, mas não são metadados verificáveis dentro do ZIP

- **Severidade:** Média — risco de distribuição acidental/ambiguidade operacional.
- **Requisito:** clareza de “não release público/físico” e G6.
- **Evidência:** `pack_phase3.py:153-170` e `verify_phase3_zip.py:304-319` geram `public_release_approved:false`, `physical_test:false` e `runtime_reconstruction_verified:false` nos relatórios externos. Esses relatórios não fazem parte da closure (`verify_phase3_zip.py:74-90`); o ZIP contém docs que o chamam de experimental e negam certificação (`INSTALL_PHASE3.md:97-99`, `README_PHASE3.md:76-82`), mas não traz uma marca de estado/aviso explícito “uso interno — não redistribuir”.
- **Impacto:** O verificador pode dizer “archive verified” enquanto o pacote, isolado do relatório, não carrega os três estados de bloqueio estruturados. A palavra “experimental” é uma advertência, mas é mais fraca que um bloqueio explícito de redistribuição.
- **Correção/teste:** incluir no ZIP um aviso visível e uma declaração de status vinculada ao hash/manifest do artefato; fazer o verificador exigir status interno, não aprovado para publicação e sem teste físico. Isso melhora o controle de distribuição, mas **não** fecha os bloqueios jurídicos anteriores.
- **Veredito:** **Gate operacional insuficiente para distribuição controlada; não é autorização implícita.**

## Verificações sem achado

- `work/test-pack-integration-3.zip`: `verify_phase3_zip.py` concluiu `phase3_archive_verified`; SHA-256 `93240dd401064a643f0880639d079c0717542145199162f89e54d6db09992c41`; 40 arquivos + 2 diretórios, seis launchers, ELF AArch64 selado e recipe/rebinding consistentes. CRC íntegro. Modos: launchers/ELF/core/coexist executáveis; docs, JSON e prep não executáveis. Não observei paths absolutos, traversal, symlinks ou duplicatas.
- A inspeção dos membros do ZIP de teste não encontrou ROM, save, cache, log, captura/arte ou credencial evidente. Há strings “token” nos módulos de código de parsing; não são, por si, segredo. Não encontrei evidência de credencial real.
- O launcher fixa a pasta experimental, recusa aliases/symlinks nos caminhos relevantes antes de preparar e usa nomes citados; coexistência copia somente os saves/config listados e faz rollback de destinos criados. Não encontrei, nesta revisão estática, um escape reproduzível pela invocação empacotada normal. Isso não é garantia contra condições de corrida ou invocação do script com argumentos arbitrários.
- `dist/oot-rgds-plus-phase3-reference.zip`: SHA-256 `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`, CRC íntegro, 33 membros. É o layout legado (`Ocarina of Time.sh`, `oot-rgds-plus/`), não a closure Phase 3 atual; chamar o verificador novo sobre ele resulta em rejeição por membros/pastas inesperados, como seria esperado. Não atribuo isso a falha do ZIP novo.
- `work/player-integration-3/runtime.fixed` não é um pacote final: está unstripped, tem debug info e caminhos locais `/home/luiz/dev/oot-rgds-phase3/...`. O ZIP de teste contém o ELF selado e não as seções debug; contudo mantém `.symtab` e os quatro símbolos de R10-01. Não encontrei um “review/debug ZIP” entre os artefatos indicados; não afirmo ter validado outro arquivo com esse papel.
- Não se verificou execução em BananaOS, first boot com ROM do usuário, teste físico nem comportamento de runtime. Os relatórios mantêm esses estados falsos; compatibilidade estática não equivale a validação no aparelho.

## Bloqueios de release

1. Resolver LIC-01/02/06/08 com decisão de direitos e notices auditados; ausência de ROM não substitui licença.
2. Resolver LIC-03: autorização expressa ou substituição comprovadamente independente das quatro funções no ELF final.
3. Resolver LIC-04: aprovar ou regenerar recipe/contratos de proveniência privada.
4. Triar LIC-05/07 antes de publicar snapshot-fonte, capturas ou evidências.
5. Tornar o estado “não aprovado / sem teste físico / não redistribuir” inequívoco no artefato distribuível e manter gates verificáveis.
6. Separadamente dos direitos, obter validações de reconstrução/runtime e teste físico exigidas pelos gates do projeto antes de qualquer alegação de release/aparelho suportado.

**Veredito final:** closure e higiene estrutural do ZIP Phase 3 de teste são razoáveis para revisão interna; **G6 falha e o pacote não está liberado para release público nem distribuição física**. Nenhuma conclusão de legalidade é inferida.
