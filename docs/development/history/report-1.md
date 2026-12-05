# RG DS Plus: logo da Nintendo invertida, segunda tela inoperante e saída antes do gameplay

Historical physical/development report 1. Recorded 2026-12-03. Imported from the earlier development tracker; original results and limitations retained. This is not a current release test.

## Ambiente

- RG DS Plus físico, BananaOS 0.6.0, AArch64
- Mali-G52 r1 / Panfrost
- Build `experimental/native-abi` em `2d19d71`, iniciado pelo atalho `OoT-RGDS-Native-Test` no menu Ports

## Resultado observado

A logo da Nintendo apareceu invertida na tela superior. A segunda tela não funcionou. O jogo fechou antes do gameplay. O log termina sem mensagem de erro ou stack trace; os contadores abaixo são do software e não comprovam FPS visíveis no aparelho.

## `launch.log` completo

```text
[platform] stacked drawable 1024x1536 renderer=Mali-G52 r1 (Panfrost)
[audio] SDL queued PCM16 stereo 32000 Hz (device buffer 512)
[dma] rom image loaded: 55046144 bytes
[shim] thread 2 created (entry 0x2002d200) — not scheduled
[shim] thread 19 created (entry 0x2002f948) — not scheduled
[shim] thread 10 created (entry 0x200250a8) — not scheduled
[shim] thread 7 created (entry 0x20031ae0) — not scheduled
[shim] thread 4 created (entry 0x2002f368) — not scheduled
[vi] frame 1 (fb 0x40000020)
[vi] frame 61 (fb 0x40000020)
[native-frame] logic=100 canonical=100 interpolated=198 swaps=298 dropped=2 late=0 host_draw_interval_p95_ms=17.875 p99_ms=18.197 audio_tasks=301
[vi] frame 121 (fb 0x40000020)
[vi] frame 181 (fb 0x40000020)
[native-frame] logic=200 canonical=200 interpolated=398 swaps=598 dropped=2 late=0 host_draw_interval_p95_ms=17.854 p99_ms=18.083 audio_tasks=604

```

