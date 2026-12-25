# experiments/phase3_cpu — flags AArch64, métricas estáticas e paridade offline

Fase 3, frente CPU ARM64/flags. **Nada aqui foi executado no RG DS Plus.**
`qemu-aarch64` valida paridade de bytes, não microarquitetura/caches/tempo de Cortex-A55.
Os originais da Fase 2 em `oot-rgds-audit-phase2-20261225/experiments/{cpu2,audio2}`
não foram modificados; `kernels/` contém cópias preservadas com a proveniência no cabeçalho.

## Conteúdo

- `../../tools/phase3/cpu_flags_report.py` — compila 9 módulos-núcleo + 16 módulos frios
  com GCC 14.3 Buildroot AArch64 em 9 variantes de flags; gera
  `size_matrix.csv`, `key_functions.csv`, `isa_abi.json`, `summary.json`, `summary.md`,
  `compile_commands.txt`. Objetos e logs ficam em `build/` (ignorado).
- `run_microkernels.sh` — reproduz paridade em `qemu-aarch64` dos protótipos copiados
  (decoders NEON, pack, material memo, kernels de áudio, ranges cache) com `-O2` base
  e `-mtune=cortex-a55`; roda o benchmark de `ranges_cache` no host x86-64 (apenas razão
  algorítmica) e mede o objeto real de `port/rgds_replay_vertices.h` (`pack_header_probe.c`).
  Saída: `microkernel_results.txt`.
- `lto_probe.sh` — tenta link parcial compartilhado com `-flto=auto -fPIC` contra controle
  sem LTO (8 TUs host), sem ELF de produção; saída em `lto_results.txt`.
- `kernels/` — cópias dos protótipos da Fase 2 + `pack_header_probe.c` novo (usa o header
  real do repo).
- `microkernel_results.txt`, `lto_results.txt` — saídas da última execução.

## Reproduzir

Pré-requisitos offline: toolchain em
`/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin` (ou `RGDS_TOOLCHAIN`), donor worktree
 somente leitura em
`/home/luiz/dev/oot-rgds-audit-phase2-20261225/repos/donor-exp` (ou `RGDS_DONOR`) e
`qemu-aarch64` no PATH (ou `QEMU_AARCH64`).

```bash
python3 tools/phase3/cpu_flags_report.py --jobs 8
./experiments/phase3_cpu/run_microkernels.sh
./experiments/phase3_cpu/lto_probe.sh
```

Observação: `ranges_cache` imprime o rótulo histórico `host_bench` também sob QEMU; os
tempos de QEMU são TCG (tradução binária), não Cortex-A55. `size_text` é o campo `text`
do GNU `size` (inclui `.rodata*` e `.eh_frame`); `text` é a soma de `.text*` via `size -A`.
