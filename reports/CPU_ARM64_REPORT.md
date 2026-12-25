# Relatório CPU ARM64 / Flags / Oportunidades — Fase 3

**Data:** 2026-12-25  
**Branch/worktree:** `p3/cpu` em `/home/luiz/dev/oot-rgds-phase3/work/wt-cpu`  
**Base:** `repo@187bb92` (worktree limpo; `Makefile.native` **não editado** — dono é outro agente)  
**Donor de referência (leitura apenas):** `donor-exp@2e5f586` + diff nativo da Fase 2, em
`/home/luiz/dev/oot-rgds-audit-phase2-20261225/repos/donor-exp`  
**Escopo:** análise e experimentos **offline** de flags AArch64/Cortex-A55, tamanho/estrutura
de código, ISA/ABI, LTO parcial, microkernels de paridade e levantamento de oportunidades
CPU/áudio restantes. **Nada foi executado no RG DS Plus; nenhum FPS foi medido.**

**Classes de evidência:** C2 = inspeção de código; C3 = compilação/teste offline; C6 = hipótese
que depende do aparelho. **Tags:** D1 = paridade bit-a-byte/byte-exata demonstrada; D3 = redução
estática de bytes/instruções; D5 = dependente de compilador; D7 = dependente de hardware
(A55/caches/branch predictor). **Tamanho de objeto/instrução não é tempo de execução.**

---

## 1. Resumo executivo

1. **`-mtune=cortex-a55` é seguro como candidato experimental/default de compilação, sem
   promessa de ganho físico.** Com a mesma `-march=armv8-a -O2`: macros ARM idênticas às do
   baseline, nenhum símbolo indefinido novo, nenhuma instrução fora do conjunto ARMv8-A nesses
   TUs, `.data/.bss` idênticos, `.text` dos 9 módulos-núcleo `+0,60%` (129.512→130.284 B;
   `size_text` 154.593→155.397 B, `+0,52%`). Funções gigantes do GBI encolhem um pouco
   (`gfx_sp_tri1_impl` 12.540→12.396 B, `-1,1%`, 3.136→3.100 instruções, mesmas 62 chamadas);
   `rgds_panel_draw` cresce 2,6%. A mudança é de scheduling/codegen (D5), sem medição de
   ciclos A55 (C6/D7).
2. **`-Os` aumenta o número de chamadas nas funções quentes e altera inlining; não é default.**
   Reduz muito o código (total `.text` dos núcleos `-23,65%`; painel `-32,48%`, donor GBI
   `-20,09%`, áudio microcode `-16,76%`), mas `gfx_run_dl` passa de 58→79 `bl`, `rgds_panel_draw`
   115→153, `rgds_record_append` 6→23, `Port3ds_AudioSubmit` 7→10; `gfx_sp_tri1_impl` é
   inlinado/renomeado para `gfx_sp_tri1` e `gfx_texture_cache_lookup` desaparece como símbolo.
   Pode virar experimento **seletivo** só em TUs frias depois de perfil no aparelho; não há
   evidência de ganho de tempo.
3. **`-O3` é inflação de i-cache:** `.text` dos núcleos `+59,15%`; donor `gfx_pc` `+68,59%`,
   painel `+87,79%`, áudio microcode `+146,99%`. Não adotar.
4. **LTO/ThinLTO/PGO seguem não viáveis offline.** O link parcial `-flto=auto -shared -fPIC`
   de 8 TUs host ficou **maior** que o controle não-LTO (`size_text` 101.878 vs 101.190 B;
   soma de funções 63.908 vs 62.748 B) porque símbolos exportados são preservados; sem
   ELF/assets/ROM não há link de produção offline. ThinLTO não existe neste GCC; PGO exige
   workload real no aparelho.
5. **Paridade offline revalidada (C3/D1) em `qemu-aarch64`** para decoders NEON (8 formatos),
   pack de vértices (header real, `RGDS_P6_VERTEX_PACK=0/1`), memoização de material (200 mil
   estados), kernels de áudio (mix/ADPCM/EnvMix + fallback de alias) e cache de ranges
   (200 mil validações). `qemu-aarch64` 11.2.0 é TCG; não mede A55.
6. **`RGDS_P6_VERTEX_PACK=1` continua P4:** o caminho reference já é vetorizado; em `-O2` base
   o wrapper real tem 104 B/26 instruções (a55: 96 B/24), o specialized tem 200 B/50 (a55:
   184 B/46) — praticamente o dobro do código para deixar de comparar UV após a primeira
   divergência. O macro default 0 deve ficar.
7. **Oportunidades restantes são de código (não de flag):** gate único de telemetria
   (`measure_signal`/`note_geometry`/`REPLAY_GL`/`PROF_SET`, `stderr` `_IONBF`), cache de ranges
   de áudio em `port/banana_game_loop.c` (com fallback em miss), cache de
   `rgds_settings_default_path()` (`stat("config")` 20 Hz), coalescer polls, e — só com
   perfil/censo — hot/cold de `gfx_run_dl`/`gfx_sp_tri1_impl` (donor) e NEON de áudio (donor).
   O port desta fase **não implementou** áudio nem tocou produção; arquivos do donor vs repo
   estão mapeados na §6. Ganhos de CPU/áudio são **headroom/pacing**, não throughput de GPU.

---

## 2. Ferramenta, versões e comandos

- **GCC:** `aarch64-buildroot-linux-gnu-gcc.br_real (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0`
- **Binutils/LD:** `GNU ld (GNU Binutils) 2.43.1` (`aarch64-buildroot-linux-gnu-size/nm/objdump/readelf`)
- **Toolchain:** `/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin/`
- **QEMU:** `qemu-aarch64 version 11.2.0` (paridade apenas)
- **Escrita/leitura:** worktree `wt-cpu`; headers do donor lidos de `donor-exp` (somente leitura).
- **Sem ELF completo:** ROM/assets privados não estão disponíveis offline; os objetos são
  compilados isoladamente com os flags de `Makefile.native` (universo host/`HOST_FLAGS` e
  universo game/`GAME_FLAGS` conforme o módulo).

Comandos principais (também gravados em `experiments/phase3_cpu/compile_commands.txt`):

```bash
# Matriz de flags + funções-chave + ISA/ABI + totais (9 núcleo + 16 frios)
python3 tools/phase3/cpu_flags_report.py --jobs 8

# Paridade/benchmarks offline (QEMU/host)
./experiments/phase3_cpu/run_microkernels.sh

# Sondagem de LTO parcial (não é ELF de produção)
./experiments/phase3_cpu/lto_probe.sh
```

O script compila com `-march=armv8-a -O2 -g -fno-strict-aliasing -funsigned-char -fno-pie`
(exato de `Makefile.native`) e variantes que trocam/adicionam:

| Variante | Flags efetivas além do comum |
|---|---|
| `base_o2` | baseline `-march=armv8-a -O2 -g ...` |
| `mtune_a55_o2` | `+ -mtune=cortex-a55` |
| `mcpu_a55_o2` | `-mcpu=cortex-a55` (substitui `-march`) |
| `base_os` / `mtune_a55_os` | `-Os` (com/sem tune) |
| `base_o3` / `mtune_a55_o3` | `-O3` (com/sem tune) |
| `mtune_a55_o2_sections` | `-mtune=cortex-a55 -ffunction-sections -fdata-sections` |
| `mtune_a55_o2_min` | `-mtune=cortex-a55 -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-ident` |

Módulos-núcleo (9): `rgds_panel`, `rgds_replay_record`, `rgds_replay_state`,
`gfx_rgds_gles`, `banana_game_loop`, `banana_audio` (host); `native_audio` (game);
`donor_gfx_pc`, `donor_audio_microcode` (donor). Módulos frios adicionais (16):
`rgds_settings_store`, `rgds_settings_panel`, `platform_ui`, `platform_identity`,
`platform_settings`, `banana_platform`, `runtime_telemetry`, `runtime_audio`, `perf_overlay`,
`native_sram`, `frame_clock`, `dobra_frame`, `rgds_compositor`, `rgds_render_targets`,
`rgds_shader_source`, `rgds_texture_resources`.

Métricas: `size_text` = campo `text` do GNU `size` (inclui `.rodata*` e `.eh_frame`);
`text`/`rodata`/`eh_frame`/`data`/`bss` = soma de seções via `size -A`; `func_sum` = soma de
símbolos `T/t/W/w` via `nm --print-size`; instruções e chamadas (`bl`/`blr`) por função via
`objdump -d --no-show-raw-insn`.

---

## 3. Resultados offline de flags (C3, D3/D5)

### 3.1 Tamanho dos módulos-núcleo (bytes; `size_text`)

| Módulo | `base_o2` | `mtune_a55_o2` | Δ tune | `mtune_a55_os` | Δ `-Os` | `mtune_a55_o3` | Δ `-O3` |
|---|---:|---:|---:|---:|---:|---:|---:|
| `rgds_panel` | 35.866 | 36.414 | +1,53% | 24.218 | -32,48% | 67.354 | +87,79% |
| `rgds_replay_record` | 5.810 | 5.850 | +0,69% | 4.622 | -20,45% | 6.002 | +3,30% |
| `rgds_replay_state` | 5.280 | 5.308 | +0,53% | 3.748 | -29,02% | 5.308 | +0,53% |
| `gfx_rgds_gles` | 35.901 | 36.021 | +0,33% | 29.613 | -17,51% | 37.709 | +5,04% |
| `banana_game_loop` | 9.661 | 9.557 | -1,08% | 6.916 | -28,41% | 9.489 | -1,78% |
| `banana_audio` | 3.782 | 3.798 | +0,42% | 3.383 | -10,55% | 4.750 | +25,59% |
| `native_audio` | 5.454 | 5.414 | -0,73% | 4.727 | -13,33% | 6.534 | +19,80% |
| `donor_gfx_pc` (GBI) | 44.324 | 44.440 | +0,26% | 35.419 | -20,09% | 74.728 | +68,59% |
| `donor_audio_microcode` | 8.515 | 8.595 | +0,94% | 7.088 | -16,76% | 21.031 | +146,99% |
| **TOTAL núcleo** | **154.593** | **155.397** | **+0,52%** | **119.734** | **-22,55%** | **232.905** | **+50,66%** |

Totais por seção dos 9 módulos-núcleo:

| Métrica | `base_o2` | `mtune_a55_o2` | `mtune_a55_os` | `mtune_a55_o3` | `mtune_a55_o2_sections` | `mtune_a55_o2_min` |
|---|---:|---:|---:|---:|---:|---:|
| `.text*` | 129.512 | 130.284 | 98.888 | 206.112 | 130.168 | 130.284 |
| `.rodata*` | 12.313 | 12.337 | 10.414 | 13.249 | 12.067 | 12.337 |
| `.eh_frame*` | 12.768 | 12.776 | 10.432 | 13.544 | 12.936 | 0 |
| `.data*` | 281 | 281 | 285 | 284 | 278 | 281 |
| `.bss*` | 3.127.369 | 3.127.369 | 3.127.253 | 3.127.369 | 3.127.190 | 3.127.369 |
| `func_sum` | 128.708 | 128.776 | 98.888 | 204.656 | 130.168 | 128.776 |

Leitura:
- `-mtune=cortex-a55` altera tamanho em faixa pequena (`-1,08%` a `+1,53%` por módulo),
  mantém `.data/.bss` idênticos e não mexe em símbolos indefinidos. É consistente com
  scheduling/realocação de registradores, não com nova ISA.
- `-Os` reduz muito `.text`/`.rodata`, mas também `.eh_frame`; o ganho de i-cache é hipótese
  (D3/D5; sem PMU/L1I A55 medido). `-Os` em módulos frios reduz `text` 3,1%–30,7% (tabela
  completa em `experiments/phase3_cpu/summary.md`, exs.: `platform_identity` 1.876→1.300,
  `platform_ui` 7.420→5.264, `rgds_settings_panel` 2.136→1.588, `frame_clock` 5.096→3.916,
  `rgds_render_targets` 6.104→4.732). Mesmo módulos "frios" podem rodar no tick (ex.:
  `platform_ui`/`frame_clock`): qualquer `-Os` seletivo exige perfil/A-B pareado antes.
- `-ffunction-sections -fdata-sections` sem `--gc-sections` não fornece evidência de ganho
  (muda padding/particionamento; precisa de link completo e mapa de tamanho). 
- `-fno-asynchronous-unwind-tables -fno-unwind-tables -fno-ident` zera `.eh_frame` (economia
  de imagem/`size_text` -7,74%), **sem mudar `.text`**; não é ganho de execução e não foi
  adotado (pode afetar diagnóstico/backtrace; validar antes de qualquer uso).
- `mcpu_a55_o2` produziu os mesmos tamanhos/instruções de `mtune_a55_o2` nestes TUs, mas
  expõe macros de recursos ARMv8.2 (`__ARM_FEATURE_ATOMICS`, `CRC32`, `DOTPROD`,
  `FP16_*`, `RCPC`, `QRDMX`); `-mtune` mantém o contrato `-march=armv8-a`.

### 3.2 Funções-chave (tamanho B / instruções / chamadas `bl+blr`)

| Módulo/função | `base_o2` | `mtune_a55_o2` | `mtune_a55_os` | `mtune_a55_o3` |
|---|---:|---:|---:|---:|
| `donor_gfx_pc/gfx_run_dl` | 13.020 / 3.255 / 58 | 13.012 / 3.256 / 58 | 10.640 / 2.660 / 79 | 16.056 / 4.016 / 37 |
| `donor_gfx_pc/gfx_sp_tri1_impl` | 12.540 / 3.136 / 62 | 12.396 / 3.100 / 62 | 11.280* / 2.820 / 73 | 23.260 / 5.816 / 72 |
| `rgds_replay_state/rgds_replay_apply` | 4.932 / 1.233 / 41 | 4.956 / 1.239 / 41 | 3.040 / 760 / 47 | 4.956 / 1.239 / 41 |
| `rgds_replay_record/rgds_record_append` | 3.192 / 798 / 6 | 3.188 / 800 / 6 | 2.116 / 529 / 23 | 3.404 / 852 / 8 |
| `gfx_rgds_gles/draw_recorded_impl` | 2.908 / 728 / 52 | 2.884 / 724 / 52 | 1.904 / 476 / 52 | 3.052 / 764 / 55 |
| `rgds_panel/rgds_panel_draw` | 12.380 / 3.096 / 115 | 12.708 / 3.180 / 115 | 9.932 / 2.483 / 153 | 19.268 / 4.820 / 46 |
| `banana_game_loop/logic_record` | 2.172 / 544 / 78 | 2.108 / 528 / 78 | 1.244 / 311 / 61 | 2.112 / 528 / 78 |
| `banana_game_loop/refresh_ranges` | 440 / 112 / 8 | 432 / 108 / 8 | 368 / 92 / 7 | 432 / 108 / 8 |
| `banana_audio/Port3ds_AudioSubmit` | 908 / 227 / 7 | 900 / 228 / 7 | 704 / 176 / 10 | 1.748 / 440 / 7 |
| `donor_audio_microcode/PortAudio_RunTask` | 1.048 / 262 / 24 | 1.040 / 260 / 24 | 828 / 207 / 24 | 7.300 / 1.825 / 31 |
| `donor_audio_microcode/mix_scalar` | 300 / 78 / 0 | 300 / 76 / 0 | 180 / 45 / 2 | 2.164 / 544 / 0 |
| `donor_audio_microcode/adpcm_dec_scalar` | 552 / 141 / 1 | 564 / 144 / 1 | 456 / 114 / 2 | 868 / 220 / 1 |
| `donor_audio_microcode/envmix_scalar` | 392 / 98 / 1 | 388 / 100 / 1 | 324 / 81 / 3 | 484 / 124 / 1 |
| `donor_audio_microcode/aResampleImpl` | 568 / 144 / 7 | 576 / 144 / 7 | 520 / 130 / 8 | 1.552 / 388 / 7 |
| `donor_audio_microcode/aFilterImpl` | 628 / 160 / 12 | 628 / 160 / 12 | 524 / 131 / 11 | 952 / 240 / 13 |
| `rgds_settings_store/rgds_settings_default_path` | 136 / 34 / 2 | 136 / 36 / 2 | 132 / 33 / 2 | 136 / 36 / 2 |

\* Em `-Os`, `gfx_sp_tri1_impl` deixa de existir como símbolo e o chamador/alias `gfx_sp_tri1`
fica com 11.280 B; `gfx_texture_cache_lookup` também desaparece (inlining). A tabela completa
está em `experiments/phase3_cpu/key_functions.csv`.

### 3.3 I-cache de `gfx_run_dl` / `gfx_sp_tri1_impl`

Os dois maiores símbolos do GBI (`donor gfx_pc.c`, não versionados no repo) somam
**25.560 B** no base e **25.408 B** com `-mtune=cortex-a55` (-0,6%). Com `-Os` a soma cai para
21.920 B (-14,2%), mas com **+32 chamadas** nos dois e mudança de inlining. A hipótese de
alívio de L1I (~32 KiB típica no A55, não medida neste aparelho) permanece C6/D7; sem censo de
opcodes/perf no aparelho não se justifica trocar layout/forçar `-Os` nesses TUs. `PROF_SET`
(§6) continua executando por comando mesmo sem profiling (`port_prof.h:45` grava
`gPortProf` sempre; `gfx_pc.c:4030-4032, 5499, 6041` etc.).

---

## 4. Compatibilidade ISA/ABI

- **Formato:** todos os objetos são `ELF64`, `REL`, `Machine: AArch64`, `Flags 0x0`.
- **`.ARM.attributes`:** o toolchain Buildroot 14.3 usado **não emite** a seção
  `.ARM.attributes` (`readelf -A` vazio) para os objetos compilados; portanto a validação de
  ISA usou (a) macros do compilador, (b) comparação do conjunto de mnemônicos desmontados e
  (c) símbolos indefinidos, além de (d) `_Static_assert`s do header de `ReplayVertex`.
  Isso é uma **limitação de evidência** a registrar (não é ausência de ABI; é ausência do
  atributo no objeto).
- **Macros (base e `-mtune=cortex-a55` idênticas):** `__ARM_ARCH 8`, `__ARM_ARCH_8A 1`,
  `__ARM_ARCH_ISA_A64 1`, `__ARM_ARCH_PROFILE 65`, `__ARM_NEON 1`, `__ARM_FP 14`,
  `__ARM_FEATURE_FMA/IDIV/CLZ/NUMERIC_MAXMIN/UNALIGNED`. `-mcpu=cortex-a55` adiciona
  `__ARM_FEATURE_ATOMICS`, `CRC32`, `DOTPROD`, `FP16_SCALAR/VECTOR_ARITHMETIC`, `RCPC`,
  `QRDMX` (A55 é ARMv8.2-A, mas isso amplia o contrato além de `-march=armv8-a`).
- **Mnemônicos novos vs base:** `-mtune`/`-mcpu` só introduziram instruções ARMv8-A de base
  (`ands`, `lsl`, `msub`, `neg`, `sbfx`, `sshll`, `tst`-equivalentes), sem `ldadd/cas/swp`
  (LSE), `crc32*`, `sdot/udot` ou `fcmla`; um varredura dos 9 núcleos não achou famílias
  v8.2-only. `-Os` mudou bastante o conjunto (`udiv`, `sdiv`, `smaddl`, `umaddl`, `ldurb`,
  `sturb`, `fcsel`, `tbz`, `b.al` etc.), ainda ARMv8-A.
- **Símbolos indefinidos:** `-mtune=cortex-a55`, `-mcpu`, `-ffunction-sections` e `-min`
  mantiveram **o mesmo conjunto** de símbolos indefinidos em todos os módulos-núcleo (ABI de
  chamada/helpers preservada). `-Os` mudou o conjunto: ex. `banana_audio` passou a precisar de
  `fputs/memcpy/strcmp` (antes `fwrite`), `donor_gfx_pc` `atoi/fputs/sqrtf/strcmp`
  (antes `fwrite/strtol`), `gfx_rgds_gles` `fputs/memcmp`, `rgds_replay_record` `memcpy`,
  `rgds_replay_state` `memcmp` — indício de outlining/chamadas extras no caminho quente.
- **Layout/ABI de dados:** `size(data/bss)` idêntico entre base e `-mtune` nos núcleos; o
  probe com o header real confirma `sizeof(struct ReplayVertex)==80`, offsets 0/48 e
  `sizeof(float)==4` (`rgds_replay_vertices.h:9-12`), e `pack_header_probe` passa paridade
  byte-a-byte em `qemu-aarch64` para macro 0 e 1.
- **Conclusão de compatibilidade:** `-march=armv8-a -mtune=cortex-a55` preserva o baseline ISA
  AArch64 e a ABI de função/dados observada; é seguro como default **experimental** de
  compilação, com a ressalva de só promover desempenho após A/B no ELF completo + aparelho.
  `-mcpu=cortex-a55` não é recomendado como default (amplia macros/recursos e não tem
  evidência de ganho sobre `-mtune`).

---

## 5. LTO/ThinLTO — sondagem offline

`experiments/phase3_cpu/lto_probe.sh` compila 8 TUs host (`gfx_rgds_gles`,
`rgds_shader_source`, `rgds_texture_resources`, `rgds_replay_record`, `rgds_replay_state`,
`rgds_compositor`, `rgds_render_targets`, `frame_clock`) com `-flto=auto -fPIC` e linka um
`.so` parcial com `-Wl,--unresolved-symbols=ignore-all -Wl,--no-gc-sections`:

| Caso (8 TUs host, `-mtune=a55 -O2 -fPIC`) | `size_text` (GNU size) | `func_sum` (nm) |
|---|---:|---:|
| `-flto=auto` | 101.878 | 63.908 |
| controle sem LTO | 101.190 | 62.748 |

O LTO parcial ficou **maior** (+688 B de `text`, +1.160 B de funções exportadas): em link
parcial compartilhado, a interposição semântica mantém os símbolos exportados e impede a
eliminação/otimização entre TUs. Não há ELF completo offline (ROM/assets privados), ThinLTO
não está disponível no GCC 14.3 e PGO exigiria coleta no aparelho. **Não adotar LTO/PGO**
(`experiments/phase3_cpu/lto_results.txt`).

---

## 6. Microkernels, paridade e oportunidades restantes

### 6.1 Paridade offline revalidada (`qemu-aarch64`; C3/D1, não tempo A55)

Resultados completos em `experiments/phase3_cpu/microkernel_results.txt`:

| Protótipo | Base `-O2` | `-mtune=cortex-a55 -O2` | Observação |
|---|---|---|---|
| `decode_neon` (RGBA16/IA4/IA8/IA16/I4/I8/CI4-RGB5/CI4-IA16) | PASS 8/8 | PASS 8/8 | 8 formatos × 1024 B por trial |
| `pack_bench` (reference/specialized/NEON) | PASS 64 trials | PASS 64 trials | `same_uv` full/partial/none, alinhamento 4 B |
| `pack_header_probe` (header real, macro 0 e 1) | PASS 64 trials | PASS 64 trials | reference 104 B/26 insn (a55 96 B/24); specialized 200 B/50 (a55 184 B/46); `-Os` 136 B/34 e 252 B/63 |
| `material_memo` (200.000 estados RDP) | PASS | PASS | chama `rgds_material_plan/flags` reais |
| `audio_kernels` (mix 7×6, ADPCM 4×4×64×32, EnvMix 32 trials + alias) | PASS | PASS | paridade bit-a-bit; QEMU |
| `ranges_cache` (200.000 validações) | PASS | PASS | linear=cached=fast, 0 mismatches |

Benchmark de `ranges_cache` (host x86-64; **razão algorítmica, não A55**; última execução em
`microkernel_results.txt`): `maps_reparse+linear = 25.984,3 ns/task`,
`cached_lookup = 3,2 ns`, `fast_lookup = 0,5 ns`, `fast_only_mixed = 2,43 ns/lookup`;
sob QEMU (`base`/`a55`), apenas para paridade: ~214/209 µs/task para reparse+linear,
~33 ns cache e ~22–33 ns fast (TCG; **não é A55**). Os números flutuam entre execuções; o
que importa é a ordem de grandeza da remoção de `fopen/fgets/sscanf` e do scan linear.

### 6.2 Onde estão os candidatos (repo vs donor, com arquivo/função)

| Oportunidade | Estado no HEAD `187bb92` | Arquivo/função e dono | Evidência/nota |
|---|---|---|---|
| **Gate de telemetria + `stderr` buffer** | `measure_signal` em `banana_audio.c:22-31` roda em todo `Port3ds_AudioSubmit` (`:109`); `report_signal` `:39-51`; `banana_main.c:61` `_IONBF`; `note_geometry` `gfx_rgds_gles.c:328-379` por draw (`:391`); `REPLAY_GL` incrementa stats em toda chamada `rgds_replay_state.c:23`; `PROF_SET` em `donor gfx_pc.c` (`port_prof.h:45`) por comando; `runtime_telemetry.c:26,210,289,296` imprime relatórios periódicos sem gate; `RGDS_INPUT_TRACE` só cobre áudio. | **Repo** (`banana_audio.c`, `banana_main.c`, `gfx_rgds_gles.c`, `rgds_replay_state.c`, `runtime_telemetry.c`, `banana_game_loop.c:33` `gPortProf`) + **donor** (`gfx_pc.c`, `port_prof.h`) | R2-071/R2-CPU-08; um único gate cobre áudio/render/GBI; **não somar** ganhos; magnitude em ms C6; `measure_signal` sozinho é pequeno (C1/C2) mas `_IONBF`/relatórios podem gerar jitter em exFAT; manter log de crash via `write()` e schema sob flag. |
| **Cache de ranges de áudio** | `refresh_ranges` repo `banana_game_loop.c:166-178` (fopen/fgets/sscanf `/proc/self/maps`) é chamado por `Port3ds_AudioTaskRun` `:190-193`; `PortRgds_AudioRangeOk` `:180-185` faz scan linear; `audio_microcode.c:127-130,921-929` (donor) só chama a função. | **Repo** (`banana_game_loop.c`; `gAudioHeap` em `native_audio_heap.c:6-7`; arena `native_lowmem.c:40-53`) + donor só como chamador | R2-077/R2-AUD-01; protótipo `ranges_cache` PASS 200k; implementação recomendada P1 com tabela ordenada + fast-path validado + **refresh em miss** + strict build; sem `RGDS_AUDIO_RANGE_CACHE` no HEAD; **não implementado nesta fase**. |
| **Cache de `stat("config")`** | `rgds_settings_default_path` `port/rgds_settings_store.c:33-36` chama `stat("config")` por chamada; chamadores `platform_ui.c:114,187,203` (tick lógico ~20 Hz via `rgds_ui_owns_tick`), `banana_main.c:111`. | **Repo** (`rgds_settings_store.c`, `platform_ui.c`) | R2-072/R2-CPU-09; cachear no boot/revalidar em menu/save; baixo risco; sem ganho em ms medido no aparelho (C6). |
| **Polls/syscalls do owner** | `poll_presentation_owner` `banana_game_loop.c:202-209` é chamado em `wait_until` (`:221-239`), `prepare_canonical` (`:343`); `banana_platform.c:168-180` e `:210,249,397` chamam `poll_events`/`rgds_f2_poll`/`rgds_lifecycle_poll`/`rgds_lifecycle_check_resume` repetidamente; `rgds_lifecycle_check_resume` `platform_lifecycle.c:98` chama `sample_clock_delta` `:18-30` (2× `clock_gettime`). | **Repo** (`banana_game_loop.c`, `banana_platform.c`, `platform_lifecycle.c`, `platform_evdev.c`) | R2-072/R2-CPU-09; coalescer por fronteira é baixo risco; `ppoll(lid_fd,f2_fd)` é P2 com A/B físico; preservar ordem/EINTR/latches de suspend/resume/input. |
| **i-cache `gfx_run_dl` / `gfx_sp_tri1_impl`** | Símbolos no **donor** `port/src/gfx/gfx_pc.c` (`gfx_run_dl:5435`, `gfx_sp_tri1_impl:4036`); `gfx_sp_tri1` wrapper `:4028-4034`; não versionados no repo (`git ls-files` vazio). | **Donor** (`gfx_pc.c`) — exige dono do donor/lead | R2-074/R2-CPU-02; 25,4–25,6 KB no base; `-Os` reduz mas adiciona chamadas; hot/cold só com censo de opcodes/perfil A55; sem `PROF_SET` sempre-on. |
| **NEON de áudio (`mix`/ADPCM/EnvMix)** | Código SIMD no **donor** `port/src/audio_microcode.c` está sob `#if defined(__3DS__) && defined(__ARM_ARCH_6K__)` (`:65,100,213,289,370,473,538,571,603,720,730,791,938`); em AArch64 compila o escalar; `gPortAudioSimd=1` (`:27`) mas sem caminho NEON ativo. | **Donor** (`audio_microcode.c`) | R2-078/R2-AUD-02; protótipo PASS; precisa portar com guarda `__aarch64__`, respeitar `gPortAudioSimd`, hash PCM bit-exato + A/B de `pump_avg_ms` no aparelho; **não implementado nesta fase** (fora do dono). Filtro FIR 64-bit/Resample não prototipados. |
| **Pack de vértices** | `RGDS_P6_VERTEX_PACK` default `0` em `port/rgds_replay_vertices.h:13-15`; dispatch em `rgds_replay_record.c:135`. | **Repo** | R2-075/R2-CPU-03; GCC já vetoriza; macro 1 dobra código (96→184 B no a55) e só evita `memcmp` após divergência; manter 0 (P4), salvo fixture+A/B mostrar ganho > ruído. |
| **Áudio split/worker** | Sem `RGDS_AUDIO_TRACE`/spans por opcode no HEAD; `rgds_runtime_audio_pump` `runtime_audio.c:18-56` mede só pump inteiro; `banana_audio.c:122,140,146,161` faz `SDL_GetQueuedAudioSize` em vários pontos; single-owner sem atômicos. | **Repo** (`runtime_audio.c`, `banana_game_loop.c`, `banana_audio.c`) | R2-079/R2-AUD-04 (instrumentação opt-in é pré-requisito); worker R2-AUD-06 P3 condicional, **não implementar agora**. |
| **Painel/replay/estado** | `rgds_panel.c` `rgds_panel_draw` 12,4 KB base; `memcmp`/pintor dirty R2-062; `ReplayScope`/`memset` e estado em `rgds_replay_state.c`; `bind_scoped` já presente (`:24-30`); `rgds_gles_record_seal`/check `glGetError` em `gfx_rgds_gles.c:106,608,820,912`; `GetIntegerv` em compose/verify `:853-866,953-966` e `rgds_compositor.c:157`. | **Repo** | R2-061/062/066; micro-otimização só após perfil; não somar com gate de telemetria; `-Os` seletivo em painel não recomendado por padrão (chamadas 115→153). |

---

## 7. Recomendação acionável para o lead/tooling

### 7.1 Flag aprovada como default **experimental**: `-mtune=cortex-a55`

Critérios preenchidos offline: ISA AArch64 preservada (`-march=armv8-a`), macros e ABI
observadas preservadas, sem símbolos indefinidos novos, efeito estático pequeno e previsível,
e nenhum risco de semântica (só scheduling). **Não** há alegação de ganho de FPS/tempo; a
promoção de performance exige A/B no ELF completo no aparelho (mesma cena/save, 320/480/640/
1024, p95/p99, `record_ms`/`draw_ms`/`pump`, temperatura/clock) e verificação de pixels/áudio
pelas fixtures. Rollback trivial por variável (`TUNE=`) ou `git revert`.

Diff exato proposto para `Makefile.native` (outro agente é dono; **não editado aqui**; testado
com `patch --dry-run` sobre cópia em `/tmp`):

```diff
--- a/Makefile.native
+++ b/Makefile.native
@@ -17,6 +17,7 @@
 LINK_ABI := -no-pie -Wl,-Ttext-segment=0x20000000,-z,max-page-size=65536,--no-undefined
 PYTHON ?= python3
 ARCH := -march=armv8-a
+TUNE ?= -mtune=cortex-a55
 OPT := -O2 -g -fno-strict-aliasing -funsigned-char -fno-pie
 GCC_INC := $(shell $(CC) $(ARCH) -print-file-name=include)
 GEN_INC := -Ibuild/$(VERSION) -I. -Iextracted/$(VERSION)
@@ -47,9 +48,9 @@
 NATIVE_ABI := -I$(NATIVE_ROOT)/port/abi -include $(NATIVE_ROOT)/port/native_platform_abi.h
 GAME_INC := $(NATIVE_ABI) -I$(NATIVE_ROOT)/port/abi/freestanding -I$(BUILD)/generated -nostdinc -isystem $(GCC_INC) $(PLAN_INC) -Iport/include -Iport/src \
  -Iport/src/gfx -Iport/src/gfx/PR -Iinclude -Iinclude/libc -Iinclude/audio -Isrc -I$(NATIVE_ROOT)/port $(GEN_INC)
-GAME_FLAGS := $(ARCH) $(OPT) -std=gnu90 -fno-builtin -fno-toplevel-reorder \
+GAME_FLAGS := $(ARCH) $(TUNE) $(OPT) -std=gnu90 -fno-builtin -fno-toplevel-reorder \
  -Werror=implicit-function-declaration -Wno-multichar $(GAME_DEFS) $(GAME_INC)
-HOST_FLAGS := $(NATIVE_ABI) $(ARCH) $(OPT) -std=gnu11 $(PLAN_INC) $(PLAN_DEFS) -DPORT_RGDS_NATIVE -D_LANGUAGE_C \
+HOST_FLAGS := $(NATIVE_ABI) $(ARCH) $(TUNE) $(OPT) -std=gnu11 $(PLAN_INC) $(PLAN_DEFS) -DPORT_RGDS_NATIVE -D_LANGUAGE_C \
  -DF3DEX_GBI_2 -Iport/src/gfx -Iport/include -Iinclude \
  -I$(NATIVE_ROOT)/port $(GEN_INC) $(SDL_CFLAGS)
 # Private opt-in; clean build required when changing this flag.
```

Notas de aplicação/rollback:
- `TUNE ?=` cobre apenas `GAME_FLAGS`/`HOST_FLAGS` (compilação de jogo e host/nativo); não
  altera `$(ARCH)` usado em link/reserve/`LINK_TABLE`.
- **Rebuild limpo obrigatório** ao mudar flags (objetos existentes não registram flags como
  dependência no Makefile): apagar/renomear `build/rgds-native` (ou usar outro `BUILD`) e
  refazer; senão metade dos objetos fica com flags antigas.
- Rollback sem editar: `make TUNE= ...` (ou `make TUNE=-mtune=generic ...`); rollback
  definitivo: `git revert` do commit do Makefile. A/B pareado no aparelho deve usar dois
  builds em diretórios distintos com `TUNE=` vs default, e só então considerar promover.
- Se o lead preferir não adicionar variável, a alternativa de uma linha
  (`ARCH := -march=armv8-a -mtune=cortex-a55`) também funciona, mas passa `-mtune` a
  invocações de link/assembler do `ARCH`; o diff acima é mais cirúrgico.

### 7.2 O que não adotar agora

- **Não** `-Os` global nem nos módulos quentes (`.text` menor, mas mais chamadas/inlining
  alterado; `rgds_panel_draw` 115→153, `gfx_run_dl` 58→79, `rgds_record_append` 6→23).
  Seletivo apenas em TUs frias (ex.: `platform_identity`, `rgds_settings_panel`,
  `rgds_settings_store`, `native_sram`) **depois** de perfil/A-B; requer regra por objeto e
  rebuild limpo.
- **Não** `-O3` (infla 50,7% o total núcleo; painel +87,8%, donor GBI +68,6%, áudio
  microcode +147,0%).
- **Não** `-mcpu=cortex-a55` como default (expõe macros/recursos v8.2; sem ganho demonstrado
  sobre `-mtune`).
- **Não** LTO/ThinLTO/PGO sem build completo + mapa de tamanho + A/B (parcial ficou maior;
  sem ELF offline).
- **Não** `-ffunction-sections`/`--gc-sections` sem link real; **não** adotar
  `-fno-unwind-tables` como “performance” (só remove `.eh_frame`; validar diagnóstico).
- **Não** ativar `RGDS_P6_VERTEX_PACK=1` por tamanho; é P4 e só com A/B mostrando ganho.

### 7.3 Próximos passos de código (P1/P2 da Fase 2, sem conflitar com esta frente)

1. **Telemetria (P1, repo):** gate único por env/build (`RGDS_TELEMETRY=1`) para
   `measure_signal`/relatórios `runtime_telemetry`/`report_signal`; amortizar/agregar
   `note_geometry`/`REPLAY_GL`/`PROF_SET` (este último requer donor); `setvbuf(stderr,
   _IOFBF)` mantendo `write()` do crash handler; validar schema/parsers sob flag e hash PCM
   on/off idêntico. Não contar ganhos separados de áudio/render/GBI.
2. **Ranges cache (P1, repo):** implementar em `port/banana_game_loop.c` com tabela ordenada
   + fast-path exato validado (`gAudioHeap`/arena) + **refresh em miss** + `RGDS_AUDIO_STRICT`
   + flag de rollback `RGDS_AUDIO_RANGE_CACHE=0`; testes de endereços-limite, overflow
   `addr+len`, range novo após `mmap/brk`, suspend/resume, fault injection; medir `pump_avg_ms`
   A/B no aparelho depois de instrumentar o split (R2-AUD-04).
3. **`stat("config")` cache (P1, repo):** cachear `rgds_settings_default_path()` no boot e
   revalidar em menu/save; remover 20 `stat`/s do tick; testes `rgds_settings_*`.
4. **Polls/coalescing (P2, repo):** medir com timestamps opt-in antes de `ppoll`; manter
   ordem SDL/EINTR/latches lid/F2/resume.
5. **Donor (dono próprio/lead):** `PROF_SET`/censo de opcodes + hot/cold de `gfx_run_dl` só
   após censo no aparelho; NEON de áudio em `audio_microcode.c` só após split do pump e hash
   PCM bit-exato; filtro FIR/resample não prototipados. **Nada disso foi alterado aqui.**

---

## 8. Limitações (C3/D5/D7) e o que só o A55 físico decide

- **Sem ELF completo:** ROM/assets privados e o link de produção não estão disponíveis
  offline; tamanhos são de objetos isolados (inclui `.rodata`/`.eh_frame` no `size_text`), não
  de seções finais após linker/`--gc-sections`.
- **Sem tempo A55:** não houve execução no aparelho nem PMU/perf. `qemu-aarch64` é TCG e só
  valida paridade/bytes; tamanho/instrução/chamada são proxies D3/D5, não ms/FPS.
- **Sem `.ARM.attributes`** neste toolchain: compatibilidade ISA foi inferida por macros +
  desmontagem + símbolos indefinidos, não por atributo ELF.
- **`-mtune=cortex-a55`** só pode ser promovido em desempenho após A/B pareado no ELF
  completo no aparelho (320×240/640×480/1024×768, 60 Hz, mesma cena/save, p95/p99,
  `record_ms`/`draw_ms`/`pump_avg_ms`, clock/temperatura, pixels/áudio das fixtures).
- **`-Os`/i-cache/L1I/PGO/hot-cold:** dependem de perfil/censo real no A55 (miss de i-cache,
  branch predictor, opcodes GBI, divisão do pump por opcode); nenhuma alegação de ganho até
  lá.
- **Áudio NEON** não foi portado nem linkado; só o protótipo escalar-vs-NEON isolado passou
  paridade. Implementação exige dono do donor `audio_microcode.c` + hash PCM por tick +
  A/B de pump no aparelho.
- **Sem alegação de FPS/60 Hz:** reduções de CPU/áudio são headroom de owner/pacing; em
  1024×768 o teto histórico continua GPU/fragmentos/compose (Fase 2).

---

## 9. Artefatos e reprodução

- `tools/phase3/cpu_flags_report.py` — matriz de flags, funções-chave, ISA/ABI e totais; gera
  `experiments/phase3_cpu/{size_matrix.csv,key_functions.csv,isa_abi.json,summary.json,summary.md,compile_commands.txt}`.
- `experiments/phase3_cpu/run_microkernels.sh` + `kernels/` + `microkernel_results.txt`;
  `experiments/phase3_cpu/lto_probe.sh` + `lto_results.txt`;
  `experiments/phase3_cpu/README.md`.
- `notes/cpu-arm64-phase3.md` — nota curta de handoff.
- Objetos/logs de build ficam em `experiments/phase3_cpu/build/` (ignorado por
  `experiments/phase3_cpu/.gitignore`), reproduzíveis com os dois scripts.
- Originais da Fase 2, donor, repo principal e outros worktrees **não foram alterados**.
