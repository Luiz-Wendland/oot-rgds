# Historical GPU overlay hardware report

Recorded 2026-12-04. Preserved from a public development report. Not a new hardware test.

### Retestes separados no RG DS Plus — feedback para os agentes

- **Agente 1 (`bcbdf90`)**: Luiz achou dithering, texturas e neblina OK no aparelho; avaliação visual positiva, sem comparação pareada com o donor.
- **Agente 2 (`41c3473`)**: painel inferior melhorou, mas ainda é simples e apenas alguns elementos lembram o OoT-3DS. Revisar fidelidade do painel inteiro com o donor.
- **Agente 3 (`01e8b15`)**: áudio funciona; B físico foi reconhecido como A do N64. O log mostrou `builtin=0` e fallback `a:b0,b:b1`; `9e90ae0` foi instalado para retestar o GUID com CRC, ainda sem confirmação do usuário.
- **Agente 4 (`1422895`)**: com as duas opções gravadas no arquivo, Luiz não conseguiu revelar/avançar diálogo como esperado nem pular cutscene. Menu por toque ainda não está conectado no ELF testado. A leitura efetiva das opções no teste não foi confirmada via log. O agente responsável deve revisar o fluxo completo no jogo.
- **Agente 5 (`d883479`)**: captura privada da tela superior confirma overlay visível durante a introdução. Ele mostra DRAW/SWAP 59,6, lógica 19,9 Hz, CPU jogo/sistema 58%/16%, RAM RSS 114 MiB / sistema 313 de 981 MiB, GPU 800 MHz e CPU/GPU-thermal 46,1 °C. `PANEL FPS` e utilização GPU sistema/fragment/tiler mostram `N/D`. Não confundir frequência ou pace de swaps com utilização ou quadros físicos. A captura também mostra descontinuidades horizontais no cenário/modelo; não atribuir ao renderer, ao overlay ou à leitura do scanout sem reprodução.

**Diagnóstico para Agente 5:** BananaOS 0.6.0, kernel `7.2.7-banana`. Os descritores Panfrost do jogo mostram frequência e memória mas não `drm-engine-*`/`drm-cycles-*`. O nó `/sys/class/devfreq/fde60000.gpu/device/profiling` existe, é gravável por root e estava em `0` (não alterado). No Panfrost upstream, esses contadores são condicionados ao profiling e são estimativas. Confirmar no código do kernel BananaOS, depois propor validação no aparelho com permissões, escopo por cliente/engine e overhead explícitos. A imagem permanece privada; evidência e pendências também em `docs/VALIDATION.md` (`e7d91d6`).
