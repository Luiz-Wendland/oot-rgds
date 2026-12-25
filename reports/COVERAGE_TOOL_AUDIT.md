# Auditoria da ferramenta de cobertura e governança do tracker

**Escopo:** revisão estática de `tools/check_phase3_coverage.py`,
`tools/phase3/generate_tracker.py`, `tests/phase3_tooling_fixture.py` e dos
documentos de governança solicitados. A análise foi feita no worktree
`wt-cov-audit`, base `6a83f30`. Nenhuma ferramenta, tracker, auditoria-fonte,
outro worktree, donor ou sistema foi alterado.

## Resultado executivo

O checker é útil como verificador de forma e consistência local, mas seu
`PASS` não constitui prova de cobertura das auditorias nem de verdade das
alegações de commit/teste/evidência. O universo é codificado no checker; o
scanner das fontes não influencia o resultado. Além disso, várias combinações
contraditórias de estado passam, e há defeitos de robustez/relatório em casos
de erro e `--strict-warnings`.

**Execução observada:** o tracker atual retorna `PASS — 325/325, 0 erros,
0 avisos` com relatório gravado em `/tmp/opencode/cov-audit-baseline`.
Nenhuma suite que escreve no `reports/` do checkout foi executada. Cenários
adversariais foram exercitados em memória ou com saídas exclusivamente em
`/tmp/opencode`.

## Achados

### COV-01 — Alto — Fontes de auditoria são varridas, mas não auditadas

**Referência:** `tools/check_phase3_coverage.py:256-284`, especialmente
`279-284`; `PHASE3_README.md:23-36`; `DECISIONS.md:11-15`.

**Problema:** `scan_audit_sources()` extrai IDs para um `set`, mas `evaluate()`
não compara esse conjunto ao tracker nem ao universo esperado: o loop de
`279-284` termina em `pass`. Portanto `--audit-dir` não detecta ID de fonte
omitido, fonte sem leitura, IDs novos/desconhecidos em fonte, nem cobertura
dos documentos. A saída pode dizer que auditorias foram verificadas mesmo
quando só verificou a forma do tracker.

**Contraexemplo:** acrescente `R2-131` ou `OP-48` a um Markdown no diretório de
auditoria sem mexer no tracker; ou retire um achado da fonte mantendo o tracker.
O checker não reporta diferença. A mesma cobertura fixa passa com
`--no-audit-sources`.

**Correção sugerida:** comparar IDs de cada fonte com o inventário canônico,
reportando faltantes, extras e arquivos esperados não lidos; distinguir no
relatório cobertura do tracker de cobertura contra fontes. Falha de leitura
de fonte deve ser erro ou aviso que impede PASS estrito.

### COV-02 — Alto — Commit/evidência/teste são verificações de aparência

**Referência:** `tools/check_phase3_coverage.py:120-128`, `167-207`;
`generate_tracker.py:392-411`; `IMPLEMENTATION_TRACKER.md:3-7`.

**Problema:** `COMMIT_RE` valida apenas formato e aceita hashes que não existem
no repositório, `base:<hash>` e `p3/branch@hash` sem verificar árvore, branch,
alcance ou vínculo com o item. Evidência só precisa não ser placeholder e ter
oito caracteres; não se verifica se o caminho existe, se o teste foi executado,
se há resultado reproduzível ou se a evidência corresponde ao commit. Assim,
texto plausível pode satisfazer os gates sem lastro.

**Contraexemplo:** `Commit=abcdef0`, `Teste/evidência=prova falsa`,
`testes=OK` são sintaticamente aceitos para `IMPLEMENTED` se os demais campos
passarem. `abcdef0` não precisa ser um objeto Git local nem conter a mudança
descrita.

**Correção sugerida:** definir evidência tipada e rastreável (referência a
arquivo/artefato, comando/resultado e classificação host/ARM64/físico);
resolver commit contra o checkout/base autorizado, com caminho explícito para
commits externos; não transformar verificações offline em certificação física.

### COV-03 — Alto — Estados contratuais e operacionais aceitam combinações impossíveis

**Referência:** `tools/check_phase3_coverage.py:180-253`; contrato em
`DECISIONS.md:5-15` e `PHASE3_README.md:34-36`.

**Problema:** regras por `status` são incompletas e não definem uma matriz
coerente com `status_fase3` e componentes. `IMPLEMENTED_EXPERIMENTAL` não exige
`impl=EXPERIMENTAL`/`OK`; `VERIFIED_OFFLINE` exige teste OK, mas não exige
`impl` nem fase concluída; `PARTIALLY_VERIFIED` pode coexistir com fase pendente
sem regra semântica; estados `REJECTED`/`SUPERSEDED`/`NOT_APPLICABLE` só vetam
`impl=OK` ou `testes=OK`, não `EXPERIMENTAL`. O checker também não exige que
`CONCLUIDO` signifique que o estado contratual foi fechado nem que os campos
de componente correspondam ao status.

**Reprodução:** chamada em memória de `validate_row()`:
`IMPLEMENTED_EXPERIMENTAL`, `impl=PENDENTE`, `testes=OK`, commit e evidência
não-placeholder, ativação opt-in e limitação preenchida retorna `[]`.
`BLOCKED_EXTERNAL` com `impl=OK`, `testes=OK`, commit/evidência válidos e fase
`PENDENTE` também retorna `[]`.

**Correção sugerida:** formalizar tabela de transições/implicações (status,
fase e cada componente) baseada no contrato, cobrindo casos permitidos e
proibidos; tratar exceções de forma explícita, não por ausência de regra.

### COV-04 — Alto — `BLOCKED_EXTERNAL` e `NEEDS_HARDWARE` podem aparentar promoção

**Referência:** `tools/check_phase3_coverage.py:218-229`, `238-253`.

**Problema:** `BLOCKED_EXTERNAL` valida dependência e justificativa, mas não
impede `impl=OK/EXPERIMENTAL`, `testes=OK`, integração/compilação OK ou fase
`EM_ANDAMENTO`; pode descrever um item implementado como bloqueado sem explicar
o escopo do bloqueio. `NEEDS_HARDWARE` aceita `validação física=PENDENTE` ou
`HARDWARE` sem exigir referência verificável; só rejeita a combinação exata
`impl=OK` + `CONCLUIDO`, deixando outras combinações sem semântica clara.

**Contraexemplo:** a reprodução de COV-03 para `BLOCKED_EXTERNAL` passa sem
erro. Para hardware, mudar `validação física` para `HARDWARE` e deixar
`Teste/evidência` como prosa genérica satisfaz a regra, sem campanha ou
artefato.

**Correção sugerida:** exigir consistência entre bloqueio e avanço; separar
“implementação offline pronta, certificação física bloqueada” em campos/status
com significado explícito. Para validação física concluída, pedir evidência
identificável; `HARDWARE` não deve ser aceito como a evidência em si.

### COV-05 — Alto — Linhas com IDs malformados são ignoradas; tracker ausente derruba o checker

**Referência:** `tools/check_phase3_coverage.py:77-118`, `103-110`.

**Problema:** só linhas cujo primeiro campo casa com um prefixo regex entram no
parser. Uma linha candidata a item com ID tipográfico ou formato inválido é
silenciosamente ignorada; pode gerar “ausente” para o esperado, mas não acusa
a linha inválida nem a causa. Para tracker inexistente, `parse_tracker()`
retorna erro como string (`80`), mas `write_reports()` trata todo erro como
dict (`317-318`), causando `TypeError` antes de gerar relatório/exit code
contratual.

**Reprodução:** `python3 tools/check_phase3_coverage.py --tracker
/tmp/opencode/no-such-tracker --no-audit-sources --reports-dir
/tmp/opencode/cov-audit-missing` termina em traceback
`TypeError: string indices must be integers`, em vez de erro de uso/dados
controlado.

**Correção sugerida:** emitir erro estruturado por linha suspeita; normalizar
o tipo de erro e tornar ausência/leitura inválida do arquivo um caso tratado,
com relatório e exit code documentados.

### COV-06 — Alto — Duplicatas/quantidade no gerador não provam identidade do universo

**Referência:** `tools/phase3/generate_tracker.py:104-142`,
`145-167`, `170-210`, `237-267`, `270-288`, `291-327`, `330-354`,
`895-897`; checker `264-292`.

**Problema:** os parsers guardam itens em `OrderedDict`, sobrescrevendo ID
duplicado antes do controle de cardinalidade. A verificação final só confere
comprimento, não conjunto exato nem duplicatas. Uma fonte com um ID repetido e
outro ausente pode satisfazer o total; ou um ID fora da faixa substituir um
canônico mantendo a cardinalidade. O checker depois usa um universo fixo e
não confronta as fontes, de modo que a divergência entre gerador, fontes e
tracker não é fechada em ponta a ponta.

**Contraexemplo:** trocar uma linha fonte por uma cópia duplicada e preservar
o número total de linhas permite que `len(sources[k])` continue no valor
esperado caso o parser ainda reúna esse número de chaves via extra/fora de
faixa; não há assert de `set(ids) == expected_ids` nem erro de chave
substituída. Também existem universos sintetizados por loops/overrides:
`ADV` (`623-635`), `RT` (`637-709`), `LIC` (`711-714`), `U2` (`716-737`) e
`G` (`738-749`), não validados como cobertura exata contra todos os IDs lidos.

**Correção sugerida:** manter contagem de ocorrências separada do mapa,
rejeitar duplicatas durante parse e exigir igualdade de conjuntos exatos por
fonte e universo, com ID e caminho/linha no diagnóstico.

### COV-07 — Alto — Regeneração em worktree pode sobrescrever estado manual e atribuir commit incorreto

**Referência:** `tools/phase3/generate_tracker.py:10-11`, `414-418`,
`754-813`, `881-909`; governança `IMPLEMENTATION_TRACKER.md:5`,
`KNOWN_ISSUES.md:13`.

**Problema:** a regeneração é descrita como ponto de partida, mas `--out` por
default escreve diretamente sobre `IMPLEMENTATION_TRACKER.md`, sem proteção
contra alterações manuais/preview/diff. O `tooling_commit` default é o HEAD do
worktree que executa o script (`899-904`), sem conferir que é o commit de
tooling, ancestral da base do item ou o commit que implementou aquele item.
Em worktree de integração (`wt-tracker`) isso pode atribuir HEAD da integração
a todos os itens classificados como tooling. Os overrides fixos também
reaplicam classificação heurística e podem apagar atualização de estado feita
por um lead ao regenerar.

**Contraexemplo:** executar sem `--out` após atualizar manualmente commits,
status ou evidências refaz o tracker com overrides iniciais e grava sobre o
arquivo. A geração não pede confirmação nem preserva a classificação manual.

**Correção sugerida:** tornar preview/stdout ou arquivo novo o default; exigir
opção explícita de overwrite e preservar/reaplicar mudanças humanas de modo
auditável. Tornar commit obrigatório/parametrizado e verificar commit por item,
em vez de usar HEAD implícito global.

### COV-08 — Médio — `--strict-warnings` produz resultado contraditório nos artefatos

**Referência:** `tools/check_phase3_coverage.py:311-334`, `421-450`.

**Problema:** `write_reports()` calcula e grava `ok` antes da política
`--strict-warnings`; `main()` muda somente a variável local depois. Em aviso,
com strict habilitado, CLI imprime `FAIL` e retorna 1, mas JSON e Markdown
continuam `ok=true`/`PASS`.

**Reprodução:** tracker válido + `--audit-dir /tmp/opencode/no-such-audit
--strict-warnings` imprimiu `FAIL — 325/325, 0 erros, 1 avisos`; JSON no
diretório de saída continha `"ok": true`, e o Markdown foi gerado como PASS.

**Correção sugerida:** determinar o resultado final, incluindo política de
warnings, antes de serializar qualquer formato; teste de consistência deve
comparar CLI, Markdown, JSON e exit code.

### COV-09 — Médio — Regras de campos/componentes permitem falsa completude

**Referência:** `tools/check_phase3_coverage.py:138-155`, `167-178`,
`244-253`; `IMPLEMENTATION_TRACKER.md:7`.

**Problema:** validações de componente são rasas: todos só precisam pertencer
ao enum; `OK` em integração não exige build/commit/evidência próprios; `comp`
é quase ignorado; `equivalência`, `pacote` e `validação física` não têm
dependências de estado gerais. `Justificativa/decisão` só tem mínimo de
caracteres, sem proibir texto genérico. `Ativação` e `Risco fidelidade` também
podem ser prosa sem conteúdo verificável. Valores longos como “sem dependência
bloqueante identificada” satisfazem `BLOCKED_EXTERNAL` embora não descrevam
um bloqueador real.

**Contraexemplo:** `integração=OK`, `compilação=PENDENTE`, `testes=OK` e
`impl=PARCIAL` não recebe incoerência. Para `BLOCKED_EXTERNAL`, dependência
com qualquer texto de quatro caracteres passa (`226-227`).

**Correção sugerida:** criar semântica por campo, permitir `N_A` apenas com
justificativa quando apropriado e checar relações mínimas: integração/teste,
build/commit, equivalência/escopo de verificação, pacote/release e física.

### COV-10 — Médio — Varredura de fonte tem limites que o relatório não comunica

**Referência:** `tools/check_phase3_coverage.py:264-271`, `311-355`,
`408-416`; `PHASE3_README.md:13-15`, `70-73`.

**Problema:** mesmo se o scanner fosse usado, lê somente `*.md` no nível
imediato, extrai regex de ocorrências em qualquer contexto (incluindo texto
de referência/código), reduz a IDs únicos e não registra arquivo/linha nem
origem. Um diretório vazio é considerado varredura bem-sucedida. O relatório
lista “universos canônicos e faixas completas” mas essa propriedade vem da
constante interna, não de evidência de fontes.

**Correção sugerida:** declarar o escopo exato (arquivos e revisões fonte),
registrar cobertura por fonte e ocorrências com linha/contexto, distinguir
menções de definição de achado e marcar explicitamente quando a validação de
fontes foi ignorada.

### COV-11 — Médio — Fixture verifica casos escolhidos, mas não regressões das lacunas

**Referência:** `tests/phase3_tooling_fixture.py:21-38`, `71-150`,
`153-181`.

**Problema:** a fixture positiva parte de `valid_row()` e cobre algumas
negações, mas não exercita os estados contraditórios acima, `strict-warnings`,
tracker inexistente, falha/duplicata em fontes, IDs fonte extra/ausente,
colunas com pipes não escapados, commit que não existe, nem comprovação de
paths/evidências. `test_real_tracker()` escreve relatórios no `ROOT/reports`
(`153-159`), portanto rodar a fixture no checkout tem side effect; o caminho
padrão do checker também grava `reports/`.

**Correção sugerida:** ampliar os casos positivos/negativos por tabela de
status; executar todos em `TemporaryDirectory`; redirecionar o teste real para
saída temporária; garantir que um teste de ferramenta não altere a árvore de
trabalho.

### COV-12 — Médio — Tracker agrupa cobertura, mas não mede cobertura real dos gates/domínios

**Referência:** `tools/check_phase3_coverage.py:46-75`, `295-309`,
`359-369`; `IMPLEMENTATION_TRACKER.md:9-34`, linhas de gates `407-414`;
`PHASE3_README.md:95-110`; prompt `/tmp/opencode/phase3-prompt.md:1573-1672`.

**Problema:** o checker gera contagens por ID, `status` e `status_fase3`, mas
não verifica os requisitos internos de cada universo. R2 e OP têm contagem
completa pelo catálogo fixo, não uma métrica de implementações/cobertura; FID
e EQ não verificam equivalência diferenciada; ADV/RT não relacionam cada
achado a uma decisão/ação rastreável; LIC não aplica gates de release; U2 não
verifica se incógnitas têm critério de decisão/evidência; G0–G7 não agregam
subgates nem bloqueiam promoção/release. G6/G7 e demais gates podem aparecer
preenchidos ou “concluídos” sem um modelo de aceitação específico.

**Correção sugerida:** separar “inventário de IDs” de “aceitação de gate”.
Definir para cada família os campos/evidências aplicáveis e um gate derivado
com dependências explícitas; manter G6 como bloqueio de release e G7 como
validação física, sem deixar que um PASS estrutural pareça aprovação global.

## Leitura de cobertura por família

| Família | O que o checker realmente confere | Lacuna de governança |
|---|---|---|
| R2, OP | Cada ID esperado consta uma vez e passa as regras genéricas. | Não confirma ID nem semântica contra documentos-fonte; “coberto” não significa implementado ou aceito. |
| FID, EQ | Igual: presença e forma. | Não exige matriz de casos, oráculo, qualidade de equivalência, nem distingue host, QEMU, donor e físico. |
| ADV, RT-I/RT-P/RT-C | Igual; RT-P-00 é excluído por construção do inventário. | Não exige ligação a resposta, decisão, mitigação ou contraexemplo por item. |
| LIC | IDs LIC-01..08 existem e têm valores gerais. | Não garante evidência/proveniência item a item nem bloqueio de artefato/release por G6. |
| U2 | IDs U2-01..45 presentes. | Não valida método/critério de resolução nem se a incógnita pode ser fechada offline/física. |
| G0–G7 | IDs G0..G7 presentes; campos genéricos e status permitido. | Não calcula aceitação/subgates; G7 não tem proteção especial contra aprovação e G6 não atua como gate de release. |

## Checklist de aceitação recomendado

- [ ] Checker compara o conjunto de IDs de cada auditoria fonte, com lista
  explícita de arquivos/revisões; detecta fonte ausente, ID faltante, extra e
  duplicado com linha.
- [ ] Gerador valida conjunto exato de IDs e duplicatas antes de classificar;
  rejeita IDs fora das faixas e não depende apenas de contagens.
- [ ] Matriz documentada de transições/compatibilidade entre `status`,
  `status_fase3` e os sete campos componentes, incluindo todos os dez estados.
- [ ] `IMPLEMENTED_EXPERIMENTAL`, `VERIFIED_OFFLINE`, `BLOCKED_EXTERNAL`,
  `NEEDS_HARDWARE`, `REJECTED`, `SUPERSEDED` e `NOT_APPLICABLE` têm casos
  positivos e negativos sem combinações contraditórias aceitas.
- [ ] Commit é resolvido/verificado no contexto correto; evidências são
  rastreáveis a artefatos e classificadas por perfil (host/ARM64/físico).
- [ ] Evidência física exige registro real; status `HARDWARE` sozinho não
  equivale a uma validação feita.
- [ ] Erros de entrada (arquivo ausente, inválido, fonte sem acesso) viram
  diagnóstico estruturado e exit code documentado, sem traceback.
- [ ] `--strict-warnings` deixa CLI, exit code, JSON e Markdown coerentes.
- [ ] Gerador não sobrescreve tracker manual por padrão; commit não é inferido
  silenciosamente do HEAD de qualquer worktree.
- [ ] Fixture usa saída temporária e cobre os casos acima; execução deixa
  `git status` inalterado.
- [ ] Relatório separa cobertura estrutural do tracker, cobertura contra
  fontes e aceitação de G0–G7; PASS estrutural não é apresentado como
  certificação de fidelidade, hardware ou licença.
- [ ] Verificação final roda no worktree de integração autorizado, com saída
  temporária durante auditoria; depois de revisão explícita, artefatos finais
  são gerados e commitados com o tracker correspondente.

## Validação realizada e limites

1. `python3 tools/check_phase3_coverage.py --tracker IMPLEMENTATION_TRACKER.md
   --no-audit-sources --reports-dir /tmp/opencode/cov-audit-baseline`:
   PASS 325/325, 0 erros, 0 avisos.
2. `validate_row()` em memória reproduziu dois falsos negativos: experimental
   sem implementação declarada e bloqueio externo com implementação/teste OK.
3. `--strict-warnings` com caminho de auditoria inexistente reproduziu
   divergência: CLI FAIL/exit 1, JSON `"ok": true`.
4. Tracker inexistente reproduziu traceback em `write_reports()`.
5. Não foi executado `tests/phase3_tooling_fixture.py`, pois seu teste do
   tracker real grava em `ROOT/reports`; não foram lidas auditorias externas
   nem executada qualquer ação de rede/hardware.

**Conclusão:** tratar o resultado atual como “validação estrutural local do
tracker”, não como auditoria de cobertura ou aprovação de implementação. Os
achados são recomendações para uma revisão da ferramenta; nenhuma correção foi
aplicada nesta branch de auditoria.
