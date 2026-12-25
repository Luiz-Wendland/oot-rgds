# Relatório final de engenharia — Fase III

Data: 2026-12-25. Snapshot de código: `c7e7a1574c3e2b415ad1a7e50c8057823bbc7c70`
(`p3/finalreports`), sobre baseline `187bb92e49466f5586a6da11594ab156d599702b`.
O runtime foi linkado no commit `c7e7a1574c3e2b415ad1a7e50c8057823bbc7c70`.
Esta é documentação de engenharia experimental, não aceite físico nem autorização de
release. Nenhum hardware, SSH ou rede foi usado.

## Resumo executivo

Há código ARM64 completo, ELF selado e ZIP Phase 3 experimental estruturalmente
verificado. O runtime linkado mede 58.944.728 B (+595.416 B / +1,02% contra o link
baseline); o ZIP mede 17.114.875 B e tem SHA-256
`d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`. O ELF
selado tem SHA-256 `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`.
`make test-all` final: RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS` no log (make test isolado: 175 PASS), 0 FAIL/ERROR no log
`logs/final-test-all-2.log`. Isso é evidência offline no escopo daquele ambiente,
não teste do aparelho.

SDL continua caminho normal; KMS e shader/textura experimental ficam opt-in.
G6 continua **BLOCKED** por licença/proveniência e G7 **NEEDS_HARDWARE / NÃO
EXECUTADO**. Não há comprovação de 60 imagens distintas/s, 60 FPS ou equivalência
global.

## Respostas explícitas às 35 perguntas do prompt §34

1. **Baseline:** `187bb92e49466f5586a6da11594ab156d599702b`.
2. **Oportunidades R2 implementadas:** no snapshot final do tracker, 0 no estado
   formal `IMPLEMENTED`, 9 `IMPLEMENTED_EXPERIMENTAL` (shaders exatos, textura
   constante, KMS/lower, pass census, telemetria/diagnóstico, áudio etc.) e 2
   `VERIFIED_OFFLINE`; 14 estão `PARTIALLY_VERIFIED`. Não some isso como total de
   código: o tracker é fotografia formal de cobertura, e o código integrado inclui
   entregas adicionais/fixtures.
3. **Já existentes:** 30 `PREEXISTING` no resumo final do tracker R2. É estado da
   baseline, não trabalho novo da Fase III.
4. **Experimentais:** 9 R2 em `IMPLEMENTED_EXPERIMENTAL` no snapshot do tracker.
   Entre mecanismos integrados estão shaders exatos, textura constante e KMS/lower.
5. **Rejeitadas tecnicamente:** 27 R2 `REJECTED` no tracker.
6. **Dependentes de hardware:** 39 R2 `NEEDS_HARDWARE` no resumo atual. A categoria
   indica validação/promoção dependente do aparelho, não impossibilidade de
   qualquer fixture offline. As contagens acima são do snapshot `IMPLEMENTATION_TRACKER.md`
   (325 IDs; não recalculadas nem substituídas por inferência).
7. **Componentes modificados:** shaders/emissor e textura, GLES/targets/compositor/
   pass census, apresentação DRM/KMS e lower, diagnóstico/telemetria/pacing/áudio,
   perfis/settings/launchers, ABI/compatibilidade, build/SDK/auditoria/empacotamento
   e documentação. O donor privado não é conteúdo distribuído pelo ZIP.
8. **Correções de fidelidade concluídas:** FID-16 E (buffer de pausa distinto de
   `gZBuffer`) e F (bounds das leituras) têm fixtures offline; FID-05 recebeu
   fixture exaustiva do helper/oráculo interno. Isso não fecha FID-16 nem substitui
   um oráculo externo independente/licenciado para FID-05.
9. **FID-16:** parcial. E/F corrigidos e testados offline; C (consulta pontual de
   depth) não está no caminho padrão. Glows/sol em cenas reais continuam sem
   depth real validado. O estado não é “resolvido”.
10. **Equivalência demonstrada:** domínios limitados: paridade de fonte GLSL em
    4.096 casos e 512 buffers curtos; fixtures específicas de shader/llvmpipe,
    FID-05, FID-16 E/F, PCM e GLES/mock. Não extrapolar a Panfrost, jogo retail ou
    todas as cenas.
11. **Cobertura diferencial parcial:** integração de shader/textura, perfil,
    compositor/KMS, lower, diagnóstico e ciclo de vida têm escopo limitado por
    fixtures/mocks. Não cobrem todos os estados, dispositivos, cenas ou conteúdo.
12. **Testes:** baseline `make test` tinha 173 ocorrências PASS e 0 FAIL no log
    baseline. No log final `final-test-all-2.log`, o resumo é RC=0 (gate 42 PASS, 329 linhas `PASS`; make test isolado 175 PASS), 0 FAIL,
    0 ERROR. Não são denominadores idênticos; houve ampliação. Contagens de
    ocorrências não equivalem a casos unitários únicos.
13. **Falhas:** o log anterior `final-test-all.log` registrou falhas em
    `native_architecture_fixture.py`, `native_architecture_gate` e
    `phase3_golden_fixture.py` (resumo do gate 39 PASS/3 FAIL); essas falhas foram
    tratadas antes do log final. O log final terminou RC=0 (gate 42/0/0; make test isolado 175 PASS). Também houve falhas
    intermediárias documentadas de `AARCH64_CC` ausente e donor fora da base;
    não ocultar logs históricos nem chamá-los de execução verde.
14. **Regressões corrigidas após revisão:** carregamento/fechamento KMS e lifecycle/
    input receberam correções nos commits `acac217` e `780fd9b`; integração de
    perfil/diagnóstico/flags foi revisada em `fcf6ca4` e nos commits posteriores de
    integração; verificação ELF/pacote, golden, arquitetura e metadados também foram
    ajustados.
    A revisão cruzada não elimina os riscos residuais listados adiante.
15. **Shaders Bifrost:** fixture de 34 shaders, perfil `point` −40 instruções FS,
    `final` −72, combinado `all` −112. Pressão estática de 32 registradores e zero
    spills/fills nos perfis; não são ciclos nem ganho no Mali.
16. **Variantes descartadas:** não houve uma lista de descarte “por ISA” universal.
    Não promoveram-se ao default variantes RGBA8UI/usampler, bilinear/mediump/FP16,
    especialização compile-time do filtro e STRIP desligado. Motivos incluem
    fidelidade, ULP, AFBC, falta de censo/A-B e ausência de prova; não atribuir tudo
    à ISA.
17. **CPU redundante removida:** não foi quantificada em tempo físico. Há gating de
    scans, telemetria/PCM e microexperimentos offline; nenhuma alegação de ms ou
    ganho Cortex-A55.
18. **GLES redundante:** `ActiveTexture(GL_TEXTURE0)` cai de 2 para 1 no compose
    empilhado de duas camadas, por escopo; redução estática de uma chamada, sem
    tempo medido.
19. **Passes eliminados:** nenhum passe geral do SDL default foi provadamente
    removido/mesclado. No caminho KMS elegível a composição superior pode ser
    evitada, condicionalmente.
20. **Apresentação:** SDL permanece default. KMS/DRM é backend experimental opt-in,
    com superior direta condicionada, caminho composto quando efeitos exigem e
    fallback SDL do launcher apenas no exit dedicado `77`.
21. **KMS implementado?** Sim, há implementação no código e fixtures offline;
    isso não certifica driver, DRM master, painéis ou uso físico.
22. **Compila ARM64?** Sim: build/link completo AArch64 produzido. ELF selado final
    é `ET_EXEC`, AArch64, `e_flags=0`; compatibilidade de execução no aparelho não
    foi demonstrada.
23. **Fallback SDL?** Sim. O launcher tenta fallback uma vez somente em exit `77`,
    sem retry geral para crash/erro arbitrário. A integração e a regra têm fixtures.
24. **Tela inferior independente?** Implementada no caminho KMS experimental, com
    CRTC/plane/BO/FBO próprios, atualização dirty e upscale nearest no código;
    fixtures offline não provam touch, skew, suspend ou pixels no painel real.
25. **Dependências físicas:** flips completos distintos por CRTC, pacing/latência,
    duas telas e skew, DRM master/fences/rotação, touch/input, suspensão/retomada,
    shaders/Panfrost, GPU/banda/cache/temperatura, áudio audível/underruns e
    cenas FID-16 com glows/sol. Também não houve reconstrução real com ROM nem
    rootfs 0.8.1 completo.
26. **Build ARM64 completa?** Sim, runtime linkado e empacotado. O runtime de
    trabalho `work/player-final-2/runtime.fixed` é unsealed (58.944.728 B,
    SHA-256 `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb`);
    o ELF selado do ZIP tem identidade distinta indicada acima. Reconstrução da
    ROM de usuário continua `false`.
27. **Compatibilidade BananaOS oficial?** Só evidência estática parcial: ELF,
    SONAMEs e SDK subset. Não foi executado no BananaOS; o rootfs SDK é subset
    v0.5.0 e incompleto, não rootfs 0.8.1.
28. **Patches/flags opcionais:** KMS `RGDS_DISPLAY_KMS=1`, shader exato
    `RGDS_P3_SHADER_EXACT=1`, textura constante `RGDS_P3_TEXTURE_CONST=1` e
    census `RGDS_P3_PASS_CENSUS=1`. Perfis `optimized`, `reference`, `direct_kms`
    e `diagnostic` mantêm shader/textura exatos OFF; `experimental_gles` e
    `max_experimental` os habilitam. KMS apenas nos perfis KMS.
29. **Gargalos remanescentes:** custo real de raster/compose, throughput de
    fragmentos, banda/cache e sincronização/scanout para três poses a 1024×768;
    ainda desconhecidos para o candidato porque não medidos no aparelho.
30. **Justifica reescrita?** Não há evidência nova que justifique reescrever
    renderer/jogo. Preservar GBI e record/replay; preferir alterações focais
    reversíveis orientadas por evidência.
31. **Redução gráfica estrutural/estática:** −40/−72/−112 instruções FS no fixture
    Bifrost e 2→1 `ActiveTexture` no caso descrito. O caminho KMS elegível evita
    composição superior; métricas não são somáveis nem tempo de frame.
32. **Quanto modelado:** bytes D4, tráfego/banda, taps/fragmentos e impacto KMS
    continuam modelados ou condicionais. Não houve DDR nem tempo GPU medidos.
33. **1024×768/60:** continua objetivo experimental. Não foi provada viabilidade ou
    impossibilidade e não se alcançou/atestou 60 FPS físicos.
34. **Maior valor informacional futuro:** campanha pareada autorizada no aparelho,
    com flips completos por CRTC e poses distintas; SDL vs KMS, census real de
    passes/shaders, pixels e custo; depois touch/lower/skew/suspend/estabilidade.
    Resolver também oráculo FID-05, FID-16 C e cenas glow/sol com insumos adequados.
35. **Recomendação:** reconciliar tracker final e gates do exato commit, fechar
    questões de licença/proveniência antes de qualquer distribuição, validar SDK/
    rootfs real e, somente com autorização, conduzir campanha física reproduzível.
    Manter G6 bloqueado e G7 pendente até então.

## Comparação offline antes/depois

| Evidência | Baseline | Final | Limite |
|---|---|---|---|
| Runtime linkado | 58.349.312 B; SHA-256 `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b` | 58.944.728 B; SHA-256 `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb` | +595.416 B / +1,02% em arquivo, não RAM nem tempo de frame |
| ELF selado / ZIP | ZIP referência baseline SHA-256 `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4` | ELF `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`; ZIP `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85` | pacote final experimental, sem aprovação pública/física |
| ELF/ABI | AArch64, ET_EXEC, interp. `/lib/ld-linux-aarch64.so.1` | AArch64, ET_EXEC, `e_flags=0`, glibc máx. 2.34; NEEDED SDL2, libm, libc, loader | inspeção estrutural; rootfs real não testado |
| Seções/receita | baseline referência | 1006 asset sections; 173 overlay spans; 1179 recipe ranges | closure selada verificada |
| Cortex-A55 tune | sem `-mtune` | `.text` dos objetos medidos +0,60% com `-mtune=cortex-a55` | tamanho estático, não ciclos |
| Bifrost 34 shaders | referência | −40 point / −72 final / −112 all; 32 regs, 0 spills/fills | compilador/harness offline |
| GLES | 2 `ActiveTexture` no compose de 2 layers | 1 por escopo | contagem de chamadas, sem timing |
| Pass census | sem instrumento integrado | fixtures mock e GLES; contagens por fixture (não cena real) | não inferir pass prevalence/performance real |
| PCM | baseline e candidato com fixture/hash determinístico | hash PCM bit-exato no domínio da fixture | não valida output de hardware/ALSA |
| Testes | `make test`: 173 PASS, 0 FAIL no log baseline | `make test-all`: RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS`, 0 FAIL/ERROR (make test isolado: 175 PASS) (`final-test-all-2.log`) | logs e conjuntos diferentes; log anterior teve falhas corrigidas |

## Classes de evidência

- **Implementado:** código presente, inclusive opt-ins; não quer dizer default ou promovido.
- **Compilado:** build AArch64/ELF e objetos cruzados produzidos.
- **Testado:** declarar fixture, domínio e log; resultado final citado acima.
- **Demonstrado equivalente:** apenas para domínios byte/pixel/PCM efetivamente cobertos e seus oráculos.
- **Modelado/estático:** ISA, chamadas, D4, tamanho e condições de KMS; não é FPS nem banda observada.
- **Não validado:** execução BananaOS real, reconstrução ROM, G6, G7 e qualquer ganho/60 Hz físico.

## Reprodução e rollback

Evidências principais: `logs/final-test-all-2.log`,
`reports/evidence/final-package-report.json`,
`reports/evidence/audit_compat_final_zip.json`. Os verificadores aplicáveis:

```bash
make test-all
python3 tools/phase3/verify_phase3_zip.py dist/oot-rgds-plus-1024-phase3-experimental.zip
python3 tools/phase3/audit_compat.py dist/oot-rgds-plus-1024-phase3-experimental.zip --sdk sdk
sha256sum dist/oot-rgds-plus-1024-phase3-experimental.zip
```

Rollback de uso: encerrar o jogo e iniciar a instalação estável; preservar a pasta
experimental/saves até backup e não sincronizar dados automaticamente. O ZIP não é
release público, devido a G6. Para validação física, G7 continua não executado.

## Limitações materiais

Além de G6/G7, permanecem residuais adversariais: hotplug/`ENODEV`/`EACCES` e
recovery KMS; snapshot/dim de produção e ownership de buffers; gamepad que não
expõe `SDL_BANANA_PANELS`; oráculo externo de FID-05; FID-16 C e glows/sol reais;
casos NaN/Inf excluídos da prova exata; circularidade do oráculo de 2048 chaves;
e evidência de rootfs oficial. Ver `ADVERSARIAL_REVIEW.md`.
