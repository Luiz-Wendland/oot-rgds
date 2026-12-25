# Fase III — Higiene CPU/Config Segura

**Data:** 2026-12-25  
**Branch/worktree:** `p3/hygiene`, `work/wt-hygiene`, base `6a83f30`  
**Escopo:** avaliação e testes host de R2-072/R2-077. Sem hardware, donor,
rede, sistema ou outro worktree. Sem alteração de PCM, mixer, ordem, filas,
telemetria, threads ou `Makefile.native`.

## Resultado

| Item | Antes | Depois nesta branch | Decisão |
|---|---|---|---|
| R2-072, `rgds_settings_default_path()` | Cada chamada executa `stat("config")`; escolhe `config/options.txt` se o caminho existir como diretório, senão `options.txt`. | Sem alteração de produção. Foi acrescentado teste da semântica observável ao criar/remover `config/` durante a execução. | Cache sem syscall de validação não é seguro sem watcher/invalidação garantida: criação, remoção, substituição por symlink ou rename da pasta precisa refletir na chamada seguinte. Revalidar metadata com `stat` a cada chamada não reduz syscalls. Não se introduziu atraso de invalidação. |
| R2-077, ranges de áudio | Atualiza `/proc/self/maps` a cada task; `PortRgds_AudioRangeOk` faz varredura linear na tabela corrente. | Código e ABI intactos. | Cache de ranges não aprovado: uma entrada positiva pode ficar obsoleta após `munmap`/remapeamento, e fallback apenas em miss não detecta essa invalidação. A tabela contínua atual evita essa janela. |

## Evidência e limites

- **C2:** chamada e regra do path observadas em `port/rgds_settings_store.c`;
  refresh e busca de ranges em `port/banana_game_loop.c`. Chamadores de
  settings estão no owner de UI/boot. Ainda assim, execução single-owner não
  impede criação/remoção de diretório por outro processo.
- **C3:** `tests/phase3_settings_path_semantics.c` exercita a resposta atual
  para ausência, criação e remoção de `config/`. Não é teste de cache, pois
  nenhum cache foi incorporado. `rgds_settings.c` e `rgds_settings_store.c`
  também compilaram isoladamente com o GCC AArch64 local e flags base
  ARMv8-A/O2.
- O protótipo da Fase 2 mostrou paridade de consulta no conjunto testado, mas
  não demonstra segurança para `munmap`/mudança de vida útil de mappings nem
  invalidação de filesystem em runtime.
- `strace`/contagem de syscalls não foi usada: a implementação de produção
  não mudou, portanto a contagem esperada continua uma chamada `stat` por
  consulta de default path e parsing de maps por task. Qualquer valor de
  economia seria especulativo.
- **C6:** não houve medição no A55/dispositivo. Impacto de `stat` e ranges em
  latência real permanece não quantificado.

## Condições para reabrir

- **R2-072:** fornecer invalidação síncrona comprovada para alterações
  externas (por exemplo, watcher com tratamento de perda/overflow e fallback
  correto), ou restringir formalmente a vida do cache e provar que o contrato
  não muda resultado observável. Só cachear uma resposta positiva/negativa
  indefinidamente não satisfaz o contrato.
- **R2-077:** definir um ciclo de vida que invalide ranges também em remoção/
  substituição de mappings; fallback em miss sozinho cobre apenas ranges
  recém-adicionados. Exigir testes de range novo, unmap/remap, limites,
  overflow, mapas cheios e fault injection, além de checagem estrita.

## Rollback

Não há alteração de runtime para reverter. Para remover somente a cobertura
de teste, reverter o commit desta entrega (ou retirar o target e
`tests/phase3_settings_path_semantics.c`). O estado de produção fica igual à
base `6a83f30`.

## C3/C6

- **C3:** fixture host PASS; `make test` executou as fixtures baseline até
  `tests/phase3_fid16_fixture.py`, que falhou ao procurar
  `wt-hygiene/donor/src/code/z_play.c` (donor checkout ausente). Portanto a
  suíte completa não passou; testes posteriores nesse target não chegaram a
  executar.
- **C6:** nenhuma alegação de ganho de CPU, áudio, FPS ou comportamento no
  aparelho. Compilação cruzada dos módulos alterados depende de toolchain e
  headers disponíveis neste worktree; o teste novo cobre somente o contrato
  host do path.
