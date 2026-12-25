# Nota de handoff — CPU ARM64 / flags (Fase 3, branch `p3/cpu`)

**Data:** 2026-12-25 · **worktree:** `/home/luiz/dev/oot-rgds-phase3/work/wt-cpu` (base `187bb92`)
**Relatório completo:** `reports/CPU_ARM64_REPORT.md` · **Artefatos:** `experiments/phase3_cpu/`
**Nada executado no aparelho; nada de produção alterado; `Makefile.native` intacto.**

## Ferramenta
GCC `aarch64-buildroot-linux-gnu-gcc.br_real (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0`;
GNU ld/Binutils `2.43.1`; toolchain em `sdk/toolchain/bin`; donor lido de
`oot-rgds-audit-phase2-20261225/repos/donor-exp@2e5f586` (working tree nativo da Fase 2).
O toolchain não emite `.ARM.attributes`; ISA foi validada por macros + disassembly + símbolos.

## Números-chave (9 módulos-núcleo, bytes; C3/D3/D5, não ms/FPS)
- `base_o2` (`-march=armv8-a -O2`): `size_text` 154.593; `.text` 129.512; `.rodata` 12.313;
  `.eh_frame` 12.768; `func_sum` 128.708.
- `-mtune=cortex-a55`: `size_text` 155.397 (+0,52%); `.text` 130.284 (+0,60%);
  por módulo -1,08%..+1,53%; `.data/.bss` idênticos; **0 símbolos indefinidos novos**;
  macros ARM idênticas; nenhuma instrução v8.2-only nesses TUs.
  `gfx_sp_tri1_impl` 12.540→12.396 B (-1,1%; 3.136→3.100 insn; 62 calls);
  `gfx_run_dl` 13.020→13.012 B (3.255→3.256 insn; 58 calls);
  `rgds_panel_draw` 12.380→12.708 B (+2,6%, 3.096→3.180 insn; 115 calls).
- `-Os -mtune=a55`: `size_text` 119.734 (-22,55%); `.text` 98.888 (-23,65%);
  painel -32,48%, donor GBI -20,09%, áudio microcode -16,76%; MAS `gfx_run_dl` calls 58→79,
  `rgds_panel_draw` 115→153, `rgds_record_append` 6→23, `Port3ds_AudioSubmit` 7→10;
  `gfx_sp_tri1_impl` vira `gfx_sp_tri1` (11.280 B) e `gfx_texture_cache_lookup` desaparece
  como símbolo (inlining). Não default; seletivo só em TUs frias após perfil/A-B.
- `-O3`: `size_text` 232.905 (+50,66%); painel +87,8%, donor GBI +68,6%, áudio microcode
  +147,0%. Não adotar.
- `-mcpu=cortex-a55`: mesmos tamanhos de `-mtune`, mas expõe macros v8.2
  (`ATOMICS/CRC32/DOTPROD/FP16/RCPC/QRDMX`); não default.
- `-ffunction-sections` sem link: sem evidência de ganho. `-fno-unwind-tables` zera
  `.eh_frame` (142.621 `size_text` total, -7,74%) mas `.text` igual; não é performance.
- LTO parcial 8 TUs host: `size_text` 101.878 vs 101.190 não-LTO; `func_sum` 63.908 vs 62.748
  (pior). Sem ELF completo/ThinLTO/PGO offline → não adotar.

## Microkernels (`qemu-aarch64` 11.2.0 TCG; só paridade)
PASS base e `-mtune=a55`: `decode_neon` 8 formatos; `pack_bench` 64 trials;
`pack_header_probe` (header real, macro 0/1) 64 trials; `material_memo` 200k estados;
`audio_kernels` mix/ADPCM/EnvMix+alias; `ranges_cache` 200k validações.
Pack real: base ref 104 B/26 insn vs specialized 200 B/50; a55 ref 96 B/24 vs 184 B/46;
`-Os` 136 B/34 vs 252 B/63 → `RGDS_P6_VERTEX_PACK=1` dobra código; manter 0 (P4).
`ranges_cache` host: reparse+linear ~26,0 µs/task vs cache ~3,2 ns vs fast 0,5 ns
(razão algorítmica; qemu não é A55).

## Recomendação de flag + diff exato (propor ao lead; NÃO editar)
Aprovado como **default experimental** `-mtune=cortex-a55` (rollback por `TUNE=`/revert; rebuild
limpo obrigatório ao mudar flags). Diff em `Makefile.native` (testado com `patch` em cópia):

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

Rollback: `git revert` do hunk, ou build A/B com `TUNE=` / `TUNE=-mtune=generic` em diretório
`BUILD` separado; sempre rebuild limpo (Makefile não rastreia flags como dependência).

## Oportunidades restantes (arquivos/funções; sem implementar nesta fase)
- **Repo:** telemetria sempre-on (`banana_audio.c:22-31,100-138` `measure_signal`/`report_signal`;
  `banana_main.c:61` `_IONBF`; `gfx_rgds_gles.c:328-379` `note_geometry`; `rgds_replay_state.c:23`
  `REPLAY_GL`; `runtime_telemetry.c` relatórios sem gate) → **P1** gate único; ranges cache em
  `banana_game_loop.c:166-193` (`refresh_ranges`/`PortRgds_AudioRangeOk`, chamado por donor
  `audio_microcode.c:127-130,921-929`) → **P1** com fallback em miss+strict+flag; `stat("config")`
  `rgds_settings_store.c:33-36` via `platform_ui.c:114,187,203` → **P1** cachear; polls
  `banana_platform.c:168-180,210,249,397` + `platform_lifecycle.c:18-30,98` + `banana_game_loop.c:202-239`
  → **P2** coalescer/`ppoll` com A/B.
- **Donor (não tocar sem dono/lead):** `gfx_pc.c` `gfx_run_dl:5435`/`gfx_sp_tri1_impl:4036` +
  `PROF_SET` (`port_prof.h:45`) → censo opcodes/perfil A55 antes de hot/cold; `audio_microcode.c`
  SIMD só sob `__3DS__ && __ARM_ARCH_6K__` (`:65,...`) → NEON AArch64 P3 após split do pump/hash
  PCM; `gPortAudioSimd=1` sem caminho NEON em AArch64.
- **Repo P4:** `RGDS_P6_VERTEX_PACK=1` (`rgds_replay_vertices.h:13-15`, dispatch
  `rgds_replay_record.c:135`) já vetorizado; manter 0.

## Limitações / pendências
Sem ROM/assets → sem ELF completo; sem `.ARM.attributes`; sem perf/PMU/A55 físico; nenhum FPS ou
ganho ms alegado. Promoção de `-mtune` a ganho comprovado exige ELF completo + A/B pareado no
aparelho (320/480/640/1024, p95/p99, pixels/áudio fixtures). Artefatos para revisão:
`reports/CPU_ARM64_REPORT.md`, `tools/phase3/cpu_flags_report.py`, `experiments/phase3_cpu/*`.
