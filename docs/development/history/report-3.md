# P2.1.1: benchmark no RG DS Plus — seis presets em três mapas

Historical physical/development report 3. Recorded 2026-12-05. Imported from the earlier development tracker; original results and limitations retained. This is not a current release test.

[Baixar o ZIP com os 18 logs](../../../evidence/oot-p21.1-rgds-plus-logs.zip)

O pacote contém um `launch.log`, `options.txt`, `route.txt` e `panfrost.jsonl` por passagem, além do `summary.json` e do protocolo. SHA-256 do ZIP: `5226d386e09e742a9b87556f46f921dda20780bb13c505b6f4a3cad257c3c1be`.

## Protocolo

- RG DS Plus, BananaOS 0.6.0.1, build de benchmark derivada da P1.10 (`b525845`). ELF SHA-256: `ef4e6e53fc50a3912c80ce0ece29d77f7af9bad40f3fc16522cd9a1ad5452907`.
- 6 presets × 3 mapas, com entrada direta e replay sincronizado por atualização. Foram medidas 400 atualizações por passagem (~20 s nominais; o tempo real aumenta quando a lógica não sustenta 20 Hz).
- Duas telas ativas, overlay ligado, filtros desligados, dithering ligado, `simple_ondemand` e profiling Panfrost ativo durante a medição.

## Resultado — swaps/s solicitados pelo host

| Preset | Kakariko | Domínio dos Zoras | Campo de Hyrule |
|---|---:|---:|---:|
| 320×240 / 60 | 59.33 | 59.46 | 59.48 |
| 480×360 / 60 | 58.32 | 55.03 | 59.05 |
| 640×480 / 60 | 53.48 | 39.82 | 52.79 |
| 1024×768 / 60 | 31.36 | 18.76 | 28.24 |
| 640×480 / 30 | 29.88 | 27.65 | 29.79 |
| 1024×768 / 20 | 19.89 | 17.32 | 19.90 |

Swaps do host não medem o FPS físico do painel. O resumo separa a taxa de lógica, os quadros canônicos/interpolados, os slots perdidos e os percentis de intervalo de swap.

A 640×480/60, Kakariko e Hyrule ficaram perto de 53 swaps/s; Zoras ficou em 39,82 swaps/s com lógica a 13,29 Hz. O tempo dentro do swap merece investigação na P2.1.2/P2.1.5; a duração da chamada ainda não separa custo de GPU e sincronização.

O usuário relatou que o aparelho desligou após a suite. As 18 passagens já tinham terminado e os logs foram copiados; causa não confirmada. A percepção de menus a 20 FPS também ficou registrada para teste separado.

