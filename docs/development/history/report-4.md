# P2.1.2/P2.1.3: fragmentos como gargalo e validação de timer queries no RG DS Plus

Historical physical/development report 4. Recorded 2026-12-05. Imported from the earlier development tracker; original results and limitations retained. This is not a current release test.

[Baixar o ZIP com os 12 logs físicos e os resumos](../../../evidence/oot-p213-rgds-plus-perfil-logs.zip) · Baseline de 18 passagens: #3

SHA-256 do ZIP: `040699e192ed9d3a79f04b3e64f9aff230240734f46ab31319f7736266b500fd`.

## P2.1.2 — O que a baseline sustenta

No Domínio dos Zoras, a 60 FPS, a atividade estimada do motor de fragmentos do cliente DRM subiu de **49,5% para 88,1%, 94,7% e 97,2%** ao passar de 320×240 para 480×360, 640×480 e 1024×768. O vertex/tiler ficou abaixo de 7% de atividade média. A 640×480, o host pediu **39,82 swaps/s** e a lógica caiu para **13,29 Hz**, ante os 20 Hz esperados. O custo de record/GBI mudou pouco; draw na CPU e tempo dentro do swap não medem execução GPU isoladamente. O conjunto aponta para o caminho de fragmentos, mas ainda não separa shader, overdraw/transparência e largura de banda. Nas janelas da baseline não houve readbacks de profundidade, pausa ou preview.

## P2.1.3 — O que foi implementado e testado

- Build de teste baseada na P1.10 (`b525845`), BananaOS 0.6.0.1, Mali-G52 / Panfrost, duas telas, overlay ativo, filtros desligados, dithering ligado, `simple_ondemand` e profiling Panfrost ativo. Mesmos checkpoints da baseline.
- Instrumentação opcional: canônico 320×240, poses intermediárias 1 e 2, replay canônico em resolução superior e composição das duas telas. Mede o host separadamente. Usa `GL_EXT_disjoint_timer_query` quando disponível; amostra uma atualização a cada 17, sem `glFinish` ou `glFlush` no código do porte.
- Foram **3 passagens de piloto inicial, 6 de calibração e 3 de piloto corrigido**, todas a 640×480/60. Cada passagem mede 400 atualizações, que podem levar mais que os 20 s nominais. Logs, perfil por passe, contadores brutos Panfrost, presets e rotas estão no ZIP.

### Calibração em Zoras — primeira build, duas passagens por modo

| Modo | Mediana de swaps/s do host | Mediana de lógica (Hz) | Tempo real mediano |
|---|---:|---:|---:|
| Sem profiling por passe | 39,84 | 13,312 | 30,047 s |
| Só host | 39,83 | 13,304 | 30,066 s |
| Host + timer queries | 39,82 | 13,306 | 30,061 s |

A diferença de throughput foi inferior a 0,05% neste par de rodadas por modo. Isso não demonstra ausência de custo em outros cenários nem mede o overhead da revisão corrigida. ELF desse piloto/calibração: `aa24d6a8de36101ffc8a9a2cbc6c7758d0fb2698363a54fbe976ce3d786dd834`.

### Piloto corrigido — retorno de amostras confirmado, atribuição ainda inválida

A revisão coloca os timestamps com o framebuffer do passe ligado e só consulta disponibilidade depois de uma fence sinalizar com timeout zero e sem flag de flush. No [Mesa 25.0.7](https://archive.mesa3d.org/mesa-25.0.7.tar.xz), o Panfrost cria os timestamps no batch do framebuffer corrente, e o caminho de consulta de tempo pode esperar pelo BO mesmo quando chamado com `wait=false` (`src/gallium/drivers/panfrost/pan_context.c`). ELF corrigido: `d0ebfc122dd6429045c90c086586f8d7bc36fda1d9c27bac48d9071b03e75dbd`.

| Mapa | Host swaps/s | Lógica (Hz) | P95 do intervalo de swap do host |
|---|---:|---:|---:|
| Kakariko | 53,23 | 17,74 | 25,93 ms |
| Domínio dos Zoras | 39,82 | 13,31 | 33,26 ms |
| Campo de Hyrule | 52,49 | 17,50 | 25,94 ms |

O driver retornou **23–24 amostras por passe de geometria** e **71–72 de composição por mapa**, sem descarte ou perda por fila cheia. Mas em Zoras a leitura bruta atribuiu **19,934 ms** ao canônico 320×240, **0,031–0,035 ms** às duas intermediárias e ao replay em 640×480, e **3,051 ms** à composição. O desequilíbrio já existia no primeiro piloto e continuou após a correção. **Esses números não são uma decomposição confiável do tempo de fragmentos por passe.** As taxas do host não são FPS físico medido no painel.

## Próximo experimento

Comparar A/B no mesmo trecho dos Zoras, alterando um único componente por vez: replay canônico extra, alvo das poses intermediárias e composição. Usar deltas de `drm-engine-fragment`, taxa de lógica e cadência do host como referências. Primeiro validar a atribuição com uma carga conhecida; não escolher o passe a otimizar pela tabela bruta de timer queries.

O piloto corrigido encerrou e o dispositivo voltou ao governador `powersave` e ao profiling `0`. O desligamento relatado após a P2.1.1 continua sem causa confirmada.

