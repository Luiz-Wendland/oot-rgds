# OFFLINE_PERFORMANCE_REPORT — estado final, sem alegação de FPS

Data: 2026-12-25 · snapshot integrado. Nenhum benchmark no RG DS Plus foi executado.
ISA, bytes, mocks e contadores são evidência offline/estática, não tempos de execução.

| Métrica | Baseline | Final/variante | Conclusão válida |
|---|---|---|---|
| Runtime linkado | 58.349.312 B; SHA-256 `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b` | 58.944.728 B; SHA-256 `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb` | +595.416 B / +1,02%; tamanho, não RAM/FPS. |
| ELF / ZIP final | Baseline ZIP `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4` | ELF `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`; ZIP `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85` | ELF ET_EXEC AArch64; glibc máx 2.34; NEEDED SDL2/libm/libc/loader; structural audit pass. |
| `-mtune=cortex-a55` | sem tune | `.text` medido +0,60% | custo de tamanho estático; sem ciclos A55. |
| Bifrost (34 shaders) | baseline harness | `point` −40; `final` −72; `all` −112 instruções FS | 32 regs, 0 spills/fills; Mesa offline, não Mali em execução. |
| GLES | 2 chamadas `ActiveTexture` em compose de 2 layers | 1 por escopo | −1 chamada estática nesse caso. |
| Pass census | sem instrumento Phase 3 | fixtures mock/GLES passaram | contagem sintética; nenhuma prevalence real de cena. |
| PCM | referência da fixture | hash PCM determinístico bit-exato no fixture | não é validação ALSA/output físico. |
| Testes | `make test`: 173 PASS, 0 FAIL no baseline | `make test-all`: RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS`, 0 FAIL/ERROR (make test isolado: 175 PASS) no `final-test-all-2.log` | suites/logs não idênticos; execução anterior teve falhas corrigidas. |

## Interpretação

KMS pode evitar composição superior somente em caminho elegível; não há medição
física de custo ou flips. O census e os bytes D4 são fixtures/modelos, não tráfego
DDR. Não foi quantificado trabalho CPU redundante em ms. Nenhum render pass geral
foi removido no SDL default. Não somar métricas heterogêneas.

1024×768/60 continua alvo experimental: não foi provada impossibilidade nem
viabilidade, e não há evidência de 60 imagens distintas/s. Gargalos reais ainda
incluem raster/compose, throughput de fragmentos, banda/cache, sincronização e
pacing.

## Próximas medições (dependem de autorização e hardware)

A/B pareado SDL/KMS com `DRM_EVENT_FLIP_COMPLETE` por CRTC e poses distintas;
pixels/dim/overlay/lower/touch; custo shader e Panfrost; banda/cache/térmica;
suspend/resume/áudio; cenas FID-16. Não converter `host_swap_hz` em FPS físico.
