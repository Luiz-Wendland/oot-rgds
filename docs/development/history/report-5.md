# RG DS Plus P2: áudio falha e imagem pisca quando o alvo de FPS não se sustenta

Historical physical/development report 5. Recorded 2026-12-05. Imported from the earlier development tracker; original results and limitations retained. This is not a current release test.

## Teste físico

RG DS Plus, BananaOS 0.6.0.1, jogo P2 `7db4f8c` e preparador `049977d`. O jogador alternou resoluções e alvos de FPS durante a sessão. **1024×768 com alvo de 30 FPS já ficou jogável**, segundo o relato, mas ainda abaixo do ideal. Ao escolher um alvo mais alto e o desempenho cair, o áudio começa a falhar/distorcer e a imagem apresenta piscadas (flicker).

[Log da sessão física](../../../evidence/oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log). O jogo reutilizou o cache, inicializou as duas telas e saiu com código 0. As quedas aparecem na telemetria; como a sessão foi livre, o log não permite atribuir cada queda a um preset específico nem confirmar FPS físico, áudio audível ou a causa do flicker.

| Janela (tick final) | Swaps/s do host | Lógica (Hz) | Maior intervalo entre pumps de áudio | Observações acumuladas de fila vazia |
|---|---:|---:|---:|---:|
| 600 | 58,11 | 19,70 | 37,90 ms | 8 |
| 700 | 37,09 | 12,45 | 67,36 ms | 13 |
| 800 | 39,07 | 13,24 | 181,73 ms | 89 |
| 900 | 35,95 | 12,11 | 240,50 ms | 122 |

A sessão terminou com **251 observações de fila vazia e zero drops**. `drops` conta submissões rejeitadas, não esvaziamentos. Os intervalos longos e as observações de fila vazia fazem da cadência de alimentação do áudio a primeira hipótese a testar; não demonstram a origem das piscadas.

## Próximos testes e correções

- Repetir o mesmo trecho em 1024×768, com alvo de 30 e depois com o alvo mais alto, mantendo as demais opções. Registrar cada troca de preset com tick/timestamp e sincronizar log, áudio e vídeo das duas telas.
- **Áudio:** verificar se render/swap atrasam os pumps. Testar alimentação mais independente da apresentação e margem de fila moderada; medir latência além das observações de fila vazia. Ao perder prazo, avaliar descartar uma apresentação interpolada e manter a lógica e o áudio em dia. Aumentar o buffer sozinho pode esconder atrasos curtos, mas não resolve saturação sustentada.
- **Flicker:** reproduzir na troca de modo e em sobrecarga sem trocar modo. Conferir se algum passe apresenta um framebuffer incompleto e testar manter o último frame completo quando o prazo estourar. Validar nos dois painéis.
- **Performance:** continuar o trabalho do gargalo de fragmentos com A/B controlado e deltas do Panfrost; usar #3 como baseline físico e #4 para as limitações do profiling por passe.

