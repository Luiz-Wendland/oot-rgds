# Phase III — PCM/áudio bit-exato (G4 / R2-010)

**Data:** 2026-12-25  
**Worktree/branch:** `work/wt-pcm`, `p3/pcm`, base `6a83f30`  
**Classificação:** C3/D1 para o fluxo sintético e para a fronteira SDL submetida; não é uma prova do mixer completo nem de hardware.

## Gate executável

```sh
python3 tests/phase3_pcm_fixture.py
make test-audio
make test
```

`make test-audio` descobre automaticamente `tests/phase3_*pcm*.py`; não é
necessária alteração no Makefile nem no gate `tools/phase3/run_audio_gate.sh`.
O fixture Python compila em diretório temporário com `-std=c11 -O1 -g
-Wall -Wextra -Werror -fsanitize=address,undefined
-fno-sanitize-recover=all`. ASan+UBSan foi usado nesta execução. Não há
artefato persistente de compilação.

O C executa `port/banana_audio.c` e `port/runtime_audio.c` reais. Um wrapper
linker em torno de `SDL_QueueAudio` captura cada payload no ponto de submissão
e encaminha a chamada à SDL2 real (`SDL_AUDIODRIVER=dummy`). O wrapper mantém
o playback pausado para impedir consumo dependente de escalonamento; a fila
SDL recebe os bytes reais e suas observações/capacidade continuam vindo da
implementação em produção. O pump real chama uma fonte PCM sintética
determinística (silêncio, onda inteira, ruído PRNG com envelope/volume) em
blocos de 533/534 frames. Usa relógio falso e os caminhos de pump boundary e
wait em cadências de lógica 20/30/60 Hz, seguido de pause/resume + resync.
Também força rejeição por limite/capacidade e esvaziamento/underrun.

## Resultado observado

As seis execuções (telemetria `0` e `1`, três processos limpos por modo)
produziram o mesmo stream e os mesmos contadores operacionais:

| Métrica | Resultado |
|---|---:|
| SHA-256 do PCM submetido | `d4adf30804d3e100ac8289a50614e3474efa79a50acdb13372294838e0a92bdd` |
| Frames PCM16 estéreo | 7.445 |
| Bytes | 29.780 |
| Frames submetidos / rejeitados | 7.445 / 12.801 |
| Resync / underrun / drops | 1 / 1 / 2 |
| Conclusões de prime | 2 |
| Pumps boundary / wait / total | 11 / 2 / 13 |
| Oportunidades ignoradas | 0 |

`queue_observations` valeu 0 com telemetria desligada e 9 ligada, como
esperado: é distribuição observacional e não um contador de submissão. A
varredura/estatísticas PCM também é deliberadamente omitida com telemetria
desligada. O teste compara bytes/hash, comprimento, contadores de submissão,
rejeição, resync, underrun, drops, prime e ordenação de pumps; não trata
contadores exclusivamente telemétricos como invariantes de produção.

## Limites / o que não foi exercitado

- PCM gerado é sintético; não há golden de áudio de jogo nem sequência/input
  de ROM.
- Não executa o `audio_microcode.c` do donor nem o mixer completo: ADPCM,
  soundfont, reverb/filtro, resample e envelopes de sequência reais ficam
  fora desta evidência e classificados como **C6** para paridade em cenas.
- SDL dummy não comprova audibilidade, conversão/resampling do dispositivo,
  ALSA/firmware, latência/xrun, nem comportamento no RG DS Plus.
- O relógio e cadências são controlados pelo fixture; isso cobre a integração
  de pump/scheduler determinística, não bloqueios de GPU/FS reais.
- Não alterou produção. Se uma diferença funcional for descoberta, registrar
  reprodução separada antes de qualquer mudança em `port/` ou donor.

O gate torna operacional a parte host determinística de G4/R2-010. Campanha
física, teste auditivo/captura real, golden PCM do mixer donor e validação
completa de soundfont/ADPCM permanecem pendentes; não declarar paridade global
do áudio a partir deste relatório.

## Integração / regressão executada

- `make test-audio` — **PASS**, inclusive o novo `phase3_pcm_fixture.py` via
  autodiscovery existente. Os fixtures baseline de pump, runtime e suspend/
  resume também passaram.
- `make test` — o conjunto host anterior passou até `tests/phase3_fid16_fixture.py`;
  então **falhou por donor ausente** (`donor/src/code/z_play.c` não existe no
  worktree). Nenhum donor foi materializado ou acessado. Os testes dependentes
  de donor/ROM não podem ser considerados executados.
