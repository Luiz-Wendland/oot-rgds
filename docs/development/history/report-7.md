# P2.R no RG DS Plus: admissão preditiva derruba a cadência; desativá-la recupera o desempenho anterior percebido

Historical physical/development report 7. Recorded 2026-12-05. Imported from the earlier development tracker; original results and limitations retained. This is not a current release test.

## Resultado no aparelho

RG DS Plus, BananaOS 0.6.0.1, candidato `af161d3` (historical reference), ELF SHA-256 `7d5a7d427569ee2718fa46d3eb8d49c5d6377df4815ea8ce9777616ea884f134`. O teste foi feito numa instalação isolada. Com o orçamento ligado, o port perdeu cadência; com `RGDS_P2R_BUDGET=0`, o jogador relatou que voltou ao nível que tinha **antes da longa sequência de otimizações**, sem ganho perceptível sobre aquele nível. Nos dois modos, `RGDS_P2R_AUDIO_FIRST=1`.

[Logs das duas sessões, reprodução sintética e print da primeira abertura](../../../evidence/oot-p2r-af161d3-rgds-plus-evidence.zip) · SHA-256 do ZIP: `a5b489b269b21d50601f2a876b545b54b1a6587ffdcf4e451906a923a7e94d79`.

### O que caiu com o orçamento ligado

- **1024×768/60, ticks 601–1100:** em 500 atualizações, houve **977 swaps** de até 1.500 e **497 interpolações rejeitadas por orçamento**, com **zero** expirações depois do desenho. Na última dessas janelas, **30,37 swaps/s** com **18,98 Hz de lógica**.
- **320×240/60, ticks 1801–1900:** **220 swaps** em 100 atualizações, **80 rejeições de orçamento**, nenhuma expiração; **43,37 swaps/s** com **19,71 Hz de lógica**. As rejeições explicam o déficit dessa janela.
- No trecho de **480×360/60** com resultado mais baixo, houve também supressão por captura/preview canônico (144 por 100 atualizações). Essa janela não isola o orçamento.

### Orçamento desligado — última sessão completa

Cache reaproveitado, 237 s de sessão, saída normal, zero rejeições por orçamento. Medianas das janelas completas de cada modo:

| Resolução / alvo | Janelas | Swaps/s do host | Lógica (Hz) |
|---|---:|---:|---:|
| 320×240 / 60 | 9 | 58,65 | 19,59 |
| 480×360 / 60 | 3 | 58,12 | 19,37 |
| 640×480 / 60 | 12 | 55,79 | 18,63 |
| 1024×768 / 60 | 4 | 44,15 | 16,34 |
| 1024×768 / 30 | 1 | 29,34 | 19,69 |

O áudio computou **21 observações de fila vazia e zero submissões rejeitadas**. Os testes foram sessões livres, não um A/B com a mesma rota; a sessão com orçamento ligado nem passou por 640×480. As taxas são do host, não FPS físico. Ainda falta identificar o ELF antigo que o jogador usava como referência para medir ganho sobre ele (#3 é a referência física histórica, não um substituto para essa comparação).

## Falha isolada no código

`admit_optional()` e aprendizado do custo em `af161d3` (historical reference): o estimador de desenho visível é compartilhado entre quadro canônico e intermediárias. Um canônico mais caro pode rejeitar uma intermediária que caberia no prazo, e a pose rejeitada não gera amostra para corrigir a estimativa. No teste sintético com o `frame_clock.c` exato (registro 9 ms, intermediária 2 ms, canônico 10 ms, swap 2 ms), os mesmos 100 updates em cinco segundos produziram **201 swaps com orçamento** e **300 sem**; nenhum expire pós-draw. Isso demonstra a falha da política, sem medir a Mali-G52.

## Aceitação proposta

1. Deixar a política preditiva e a expiração de quadros opcionais desligadas por padrão; manter opt-in explícito para diagnóstico. Preservar inicialmente audio-first, renderer, interpolação e correções funcionais.
2. Comparar no RG DS Plus o mesmo trecho em **640×480/60**, com orçamento ligado/desligado e audio-first fixo. Medir cadência, lógica, swaps, tempos de gravação/desenho/swap e fila de áudio. Depois isolar audio-first, se a lógica ainda ficar aquém de 20 Hz. Relacionado a #5.
3. Se a política voltar a ser candidata, estimar canônico e intermediárias separadamente e repetir o teste físico antes de torná-la padrão.

O feedback visual da primeira abertura é separado: o painel inferior foi reativado, mas o progresso foi duplicado nos dois painéis. Ver #6 e o print no ZIP.


## Additional report — 2026-12-05

### Triagem física dos modos gráficos — `9c4ae40`

Subi os [três logs completos](../../../evidence/oot-p2-9c4ae40-gpu-probe-rgds-plus-logs.zip): `normal-exact.log`, `isolated-flat-rgb.log` e `isolated-exact.log`. Mesmo ELF `825a3a82f912bb06be189edabb4965a04c0ec988c06097f0cbd222a2ee0d1e94`, BananaOS 0.6.0.1, orçamento preditivo desligado e audio-first ligado. Os três encerraram com status 0. As duas entradas isoladas compartilharam o mesmo cache e perfil e o segundo lançamento reutilizou o cache.

Apenas como triagem, medianas de janelas completas de 100 updates em modo fixo, excluindo a primeira janela e as que atravessaram troca de preset:

| Sessão / preset | Janelas | Swaps/s do host | Lógica (Hz) |
|---|---:|---:|---:|
| `flat-rgb` isolado, 640×480/60 | 12 | 59,09 | 19,73 |
| `exact` normal, 640×480/60 | 2 | 48,49 | 17,55 |
| `flat-rgb` isolado, 1024×768/60 | 1 | 58,20 | 19,73 |
| `exact` isolado, 1024×768/60 | 13 | 49,78 | 17,09 |

**Não é um A/B pareado:** cenas, navegação e perfis não foram iguais, e não houve janela isolada em `exact` a 640×480. Em `flat-rgb`, a tela superior quase uniforme dificultou navegar pelo menu e chegar à mesma cena. Esses números não provam ganho real de renderer nem FPS físico; profiling por motor do Panfrost estava desligado. `dec-alias` e `dec-main` não foram executados nesta rodada.

