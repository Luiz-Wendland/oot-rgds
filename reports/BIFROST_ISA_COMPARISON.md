# BIFROST_ISA_COMPARISON — Fase III (Shaders Exatos)

Data: 2026-12-25 · Gerado por `tools/phase3/shader_isa.py` · JSON: `/tmp/opencode/p3-shaders-isa.json`.
**Offline, C3/D3/D5/D6-host; NÃO é execução Mali nem FPS.** Compilador real Mesa 25.0.7 Bifrost v7 (`gpu_id=0x7402`) para 34 fragmentos do fixture doador, construído a partir do emissor atual do worktree.

## 1. Método e reutilização dos artefatos da Fase 2
- Fontes geradas pelo emissor do worktree (`rgds_shader_fragment_source_ex`) para `baseline` (0), `point` (bit 0), `final` (bit 1) e `all` (bits 0+1).
- Baseline byte-idêntico ao dump da Fase 1: **34/34**. Fontes point/final verificadas contra `experiments/shaders_exact/generated/`: point 13/34 (diferenças só em helper morto/legado, SPIR-V igual à Fase 2 em 34/34), final 34/34. `all_combined` da Fase 2 tem higiene extra + `scalarize_shade` (SPIR-V igual em 32/34; divergências: e000800010000000-02020002, e000e00010006000-00020080).
- Compilação offline de cada variante (34×4) com `oot_bifrost_harness` (Mesa 25.0.7/tarball da Fase 2, sem alterar artefatos) e `glslangValidator -G --target-env opengl` + `spirv-opt -O` + `spirv-dis` para SPIR-V.
- Verificação cruzada com `experiments/panfrost/out/isa_analysis.json` (baseline): 34/34 linhas com métricas de FS idênticas. Artefatos da Fase 2 usados somente para leitura/comparação; saídas novas ficam em diretório temporário.

## 2. Agregados por variante (34 fragmentos do fixture; VS compartilhado)

| Variante | Fonte total B | SPIR-V `%main` méd/soma | SPIR-V total méd | SPIR-V img soma | Bifrost FS inst méd/soma | tuples méd | clauses méd/soma | cycles modelo méd/soma | QW soma | bin B soma | push soma | TEXS soma | regs | spills:fills |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `baseline` | 90108 | 96.47/3280.00 | 158.18 | 171.00 | 105.71/3594.00 | 70.68 | 13.44/457.00 | 2.797/95.083 | 2282.00 | 36512.00 | 126.00 | 97.00 | 32 | 0:0 |
| `point` | 89913 | 96.03/3265.00 | 157.35 | 171.00 | 104.53/3554.00 | 69.82 | 13.32/453.00 | 2.761/93.875 | 2257.00 | 36112.00 | 126.00 | 97.00 | 32 | 0:0 |
| `final` | 89938 | 96.18/3270.00 | 157.18 | 171.00 | 103.59/3522.00 | 69.26 | 13.32/453.00 | 2.740/93.167 | 2254.00 | 36064.00 | 126.00 | 97.00 | 32 | 0:0 |
| `all` | 89743 | 95.74/3255.00 | 156.21 | 171.00 | 102.41/3482.00 | 68.41 | 13.21/449.00 | 2.706/92.000 | 2229.00 | 35664.00 | 126.00 | 97.00 | 32 | 0:0 |

**Mudanças vs baseline (somas dos 34):**
- `point`: 13 arquivos com ISA FS diferente; Δinst -40, Δtuples -29, Δclauses -4, Δcycles_modelo -1.208, ΔQW -25, Δbin -400 B, Δpush +0, ΔTEXS +0; SPIR-V mudou em 13 arquivos (Δ`%main` -15); 0 spills/fills; VS idêntico.
- `final`: 10 arquivos com ISA FS diferente; Δinst -72, Δtuples -48, Δclauses -4, Δcycles_modelo -1.917, ΔQW -28, Δbin -448 B, Δpush +0, ΔTEXS +0; SPIR-V mudou em 10 arquivos (Δ`%main` -10); 0 spills/fills; VS idêntico.
- `all`: 18 arquivos com ISA FS diferente; Δinst -112, Δtuples -77, Δclauses -8, Δcycles_modelo -3.083, ΔQW -53, Δbin -848 B, Δpush +0, ΔTEXS +0; SPIR-V mudou em 18 arquivos (Δ`%main` -25); 0 spills/fills; VS idêntico.

## 3. Tabela por programa alterado (baseline → point / final / all)

| Programa (key-flags) | SP-V main b→p/f/a | FS inst b→p/f/a | clauses b→p/f/a | cycles b→p/f/a | QW b→p/f/a | bin B b→p/f/a | push b→p/f/a | TEXS b→p/f/a |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `080eaea820002b83-001e0219` | 307→305/307/305 | 141→140/141/140 | 18→18/18/18 | 3.667→3.625/3.667/3.625 | 90→89/90/89 | 1440→1424/1440/1424 | 6→6/6/6 | 6→6/6/6 |
| `a000800020000000-000e0209` | 139→138/138/137 | 122→121/113/112 | 17→17/17/17 | 3.208→3.167/3.000/3.000 | 77→76/76/75 | 1232→1216/1216/1200 | 6→6/6/6 | 6→6/6/6 |
| `a000e00080002000-000e0209` | 139→138/138/137 | 167→164/163/160 | 21→21/22/22 | 4.250→4.167/4.250/4.167 | 100→98/103/101 | 1600→1568/1648/1616 | 6→6/6/6 | 6→6/6/6 |
| `e000e00008020802-001a0209` | 157→156/156/155 | 210→206/202/198 | 26→25/26/25 | 5.375→5.250/5.250/5.125 | 124→122/122/120 | 1984→1952/1952/1920 | 6→6/6/6 | 6→6/6/6 |
| `e000e00008020802-00d20209` | 185→184/184/183 | 233→229/225/221 | 29→28/28/27 | 6.042→5.917/5.875/5.750 | 142→140/137/135 | 2272→2240/2192/2160 | 6→6/6/6 | 6→6/6/6 |
| `e000e0000d280d28-000a0229` | 156→155/156/155 | 222→218/222/218 | 28→27/28/27 | 5.750→5.625/5.750/5.625 | 133→131/133/131 | 2128→2096/2128/2096 | 6→6/6/6 | 6→6/6/6 |
| `e000e0000d280d28-100a0229` | 145→144/145/144 | 121→120/121/120 | 17→17/17/17 | 3.083→3.042/3.083/3.042 | 80→79/80/79 | 1280→1264/1280/1264 | 6→6/6/6 | 6→6/6/6 |
| `e000e00010002000-00020008` | 126→125/126/125 | 162→159/162/159 | 22→22/22/22 | 4.125→4.042/4.125/4.042 | 100→98/100/98 | 1600→1568/1600/1568 | 3→3/3/3 | 6→6/6/6 |
| `e000e00010002000-00020088` | 218→217/218/217 | 249→246/249/246 | 30→30/30/30 | 6.667→6.583/6.667/6.583 | 151→149/151/149 | 2416→2384/2416/2384 | 3→3/3/3 | 6→6/6/6 |
| `e000e00010002000-000a0008` | 129→128/129/128 | 165→162/165/162 | 22→22/22/22 | 4.167→4.083/4.167/4.083 | 100→98/100/98 | 1600→1568/1600/1568 | 3→3/3/3 | 6→6/6/6 |
| `e000e00010002000-002a0008` | 151→150/151/150 | 197→194/197/194 | 26→26/26/26 | 5.208→5.125/5.208/5.125 | 123→121/123/121 | 1968→1936/1968/1936 | 3→3/3/3 | 7→7/7/7 |
| `e000e00020002000-000a0209` | 130→129/129/128 | 193→189/185/181 | 25→24/25/24 | 4.917→4.792/4.792/4.667 | 115→113/113/111 | 1840→1808/1808/1776 | 3→3/3/3 | 6→6/6/6 |
| `e000e00080002b23-00da0019` | 309→307/309/307 | 368→362/368/362 | 47→47/47/47 | 9.583→9.417/9.583/9.417 | 222→218/222/218 | 3552→3488/3552/3488 | 8→8/8/8 | 12→12/12/12 |
| `e000e00080008000-00020201` | 10→10/9/9 | 16→16/8/8 | 4→4/3/3 | 0.500→0.500/0.208/0.208 | 18→18/12/12 | 288→288/192/192 | 4→4/4/4 | 0→0/0/0 |
| `e000e00080008000-00120001` | 15→15/14/14 | 19→19/13/13 | 2→2/2/2 | 0.500→0.500/0.333/0.333 | 14→14/13/13 | 224→224/208/208 | 4→4/4/4 | 0→0/0/0 |
| `e000e00080008000-00420201` | 42→42/41/41 | 39→39/32/32 | 6→6/5/5 | 1.167→1.167/0.875/0.875 | 31→31/26/26 | 496→496/416/416 | 4→4/4/4 | 0→0/0/0 |
| `e000e00080008000-00c20201` | 43→43/42/42 | 40→40/33/33 | 6→6/5/5 | 1.167→1.167/0.917/0.917 | 31→31/27/27 | 496→496/432/432 | 4→4/4/4 | 0→0/0/0 |
| `e000e00080008000-01420201` | 42→42/41/41 | 39→39/32/32 | 6→6/5/5 | 1.167→1.167/0.875/0.875 | 31→31/26/26 | 496→496/416/416 | 4→4/4/4 | 0→0/0/0 |

Programas com mudança de ISA/SPIR-V no perfil `all`: **18/34**; nenhum mudou VS; `TEXS_2D` e número de taps/fetches não mudaram em nenhuma variante (as remoções são clamps ALU, não banda/fetch).

## 4. NIR e separação Bifrost / SPIR-V / NIR

| Variante | NIR linked soma | NIR prebackend soma | NIR final soma | NIR final ffma/fadd/fmul/ffloor/frcp | ISA FMA/FADD/FROUND/FRCP |
|---|---:|---:|---:|---|---|
| `baseline` | 3380 | 6045 | 4491 | 533/554/557/554/89 | 1090/691/554/89 |
| `point` | 3365 | 5999 | 4451 | 533/554/557/554/89 | 1090/651/554/89 |
| `final` | 3356 | 5961 | 4410 | 533/554/558/554/89 | 1091/652/554/89 |
| `all` | 3341 | 5915 | 4370 | 533/554/558/554/89 | 1091/612/554/89 |

- NIR linked é o resultado do frontend/linker GLSL; prebackend inclui lowering de uniformes/sysvals/varyings do harness; final é após `bi_optimize_nir`. As contagens de NIR e SPIR-V são proxies separados do ISA Bifrost; não existe conversão 1:1 entre elas.
- `floor(clamp(...))` removido pelo ponto/final aparece como menos `FClamp` em SPIR-V e menos `FADD`/`FMIN`-clamp ou `FADD.clamp` no Bifrost, dependendo do programa; as somas de `FFLOOR`/`FROUND` são 554 nos quatro perfis (não caem). A tabela por programa acima é a evidência concreta, sem inferir ciclos de hardware.
- O harness não roda `st_nir_lower_wpos_ytransform` nem `panfrost_nir_lower_res_indices`; `wpos_ytransform` pode acrescentar/alterar poucas instruções em shaders que usam `gl_FragCoord` (dither/pattern/DEC). `res_indices` é no-op em arch<9 (G52 é v7, `arch==7`). Nenhum dado de Mali/GPU física foi coletado.

## 5. Regs, spills, clauses, preloads e limitações
- No fixture, todas as variantes mantiveram `work_reg_count=32`, `tls_size=0`, `spills:fills=0:0` (RA do Bifrost v7 tenta 32 regs primeiro); isso não generaliza para keys reais fora do fixture.
- Preloads/mensagens (`msg0/msg1`): soma msg0 enabled baseline 27/34; mudanças de clamp não alteraram a estrutura de branches/tex clauses de forma perceptível: Δclauses soma em `all` = -8, ΔTEXS = +0.
- **Trabalho executado vs estático:** a especialização de filtro compile-time (R2-038) NÃO foi implementada; o branch de filtro uniforme continua no binário, então o caminho tomado por fragmento é o mesmo. As remoções de clamp desta fase eliminam 1 clamp executado por fragmento somente nos programas/chaves provados (point: no caminho point; final: em 10/34 do fixture); o ganho de runtime no Mali não é medido. O bypass de textura constante (R2-041) troca, no runtime, 3/4 taps + ALU por 1 tap point somente quando o conteúdo decodificado é constante e a flag está ativa; o shader compilado não muda e o ganho depende da prevalência real (desconhecida).
- `RGDS_P2_PACKED_DITHER`, `EXPLICIT_LOD`, `FILTER_BOUNDS`, CC9 byte/alpha e late texture ordering permanecem inalterados. `mediump`/FP16, `RGBA8UI` e bilinear/VOP2 foram deliberadamente Não-Implementados como default (fidelidade/perda AFBC/ULP; ver `SHADER_OPTIMIZATION_REPORT.md`).

## 6. Reprodução
```bash
cd /home/luiz/dev/oot-rgds-phase3/work/wt-shaders
python3 tools/phase3/shader_isa.py --phase2-root /home/luiz/dev/oot-rgds-audit-phase2-20261225 \
  --json /tmp/opencode/p3-shaders-isa.json \
  --md-shader reports/SHADER_OPTIMIZATION_REPORT.md \
  --md-isa reports/BIFROST_ISA_COMPARISON.md
python3 tools/phase3/test_shaders.py
```

Artefatos fonte/JSON da Fase 2 reutilizados somente em leitura: `experiments/panfrost/out/isa_analysis.json`, `out/variants_analysis.json`, `experiments/shaders_exact/exact_experiment_results.json`, `generated/{point_clamp_removed,final_clamp_removed,all_combined}/`, `references/audit-phase1/experiments/shaders/dump-donor/`. Nenhum artefato da Fase 2 foi modificado.
