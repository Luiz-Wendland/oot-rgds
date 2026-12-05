# Historical consolidation plan

Imported development record 2, dated 2026-12-04. This is a historical plan, not a current dependency list or deletion authorization.

## Objetivo e condição para execução

Consolidar todas as tentativas de OoT nativo ARM64 no RG DS Plus em uma única linha de produto depois de aprovação explícita da build integrada e seus testes físicos. Esta issue é um plano de saneamento, não autorização de apagar repositórios, histórico, saves, ROMs ou branches hoje. Não fechar as pendências de fidelidade, menu, controle, áudio ou FPS por aprovação de CI.

## Inventário verificado em 2026-12-03

- Candidata 766e4fc (historical revision 766e4fcf4b064ec3e075df55aa594e0b456d21a2): 187 arquivos, 51 patches numerados, 3 workflows; ROM USA 1.0; donor [2e5f586](https://github.com/Andresac90/OOT-64-3DS-Port/tree/2e5f586466b95fd64eb82914a1fc5e83e3de3f94); renderer e plataforma próprios. Não requer runtime do RGDS64, Shipwright ou oot-rgds-test.
- oot-rgds-test (historical reference): 14 branches; donor Miyoo 2a7f379, ROM USA 1.1; ARM32 NEON (main) e múltiplas linhas ARM64, bridge/IPC e experimentos. Preservar como referência histórica, não como segundo produto. Main 3f46ea6, software físico antigo; separar da referência ARM64.
- RGDS64 (historical reference): 28 branches; biblioteca, experimentos e receitas de outros jogos. Nunca arquivar/apagar o repositório inteiro por causa da migração do OoT. PRs #8 (Foundation) e #7 (MK64) abertas; não excluir suas bases/cabeças. O ledger (historical revision 5e2884c1828e22effa8cdbd2db3dcda2863137d7) descreve a seleção anterior, não a candidata OoT-3DS; atualizar após aceitação, preservando decisões e evidências.
- Shipwright-RGDS (historical reference): main 269b16e, dev a0bf49b, engine SoH/LUS independente com OTR/O2R, VBO e telemetria. Congelar desenvolvimento concorrente; após aceitação arquivar como alternativa. CI ELF não prova 60 FPS. Não fundir engine C++ com o novo runtime C.
- Dobra (historical reference): main 8dc8194. Preservar projeto independente e PR #2 de modos spanning. Os blobs de `include/dobra.h` (62e5560b90), `include/dobra_frame.h` (e067dfe6fd), `src/dobra_frame.c` (62616da4c6) são idênticos aos respectivos arquivos em port/ da candidata. Consolidar proveniência (pin e verificação) antes de remover cópias; sem segundo compositor ou novo display owner. Não migrar API apenas por estética.
- oot-private-input e entradas privadas de outros jogos: preservar. Não abrir/copiar ROM para auditoria. Não compartilhar assets, saves, executáveis derivados nem capturas privadas. O catálogo público rgds-dual-screen-ports permanece separado; só adicionar OoT quando existir distribuição pública autorizada com o nível de evidência requerido.

## Disposição por branch: oot-rgds-test

| Branch | HEAD auditado | Destino |
|---|---|---|
| main | 3f46ea6 | controle ARM32/software congelado |
| experimental/arm64-local | 1ab91a4 | diagnóstico local, congelar |
| experimental/arm64-rgds64 | 6c54a72 | diagnóstico integração, congelar |
| experimental/arm64-runtime | dcbc896 | preservar referência de relocação/layout |
| experimental/arm64-shared-platform | 025fab9 | preservar referência de input/menu, não promover |
| experimental/bananaos-tiler-ab | a8f6510 | preservar ferramentas de A/B/telemetria/SDK, congelar runtime |
| experimental/gpu-zero-copy | 5b1f20f | aposentar IPC/bridge, preservar testes e evidência |
| experimental/native-clean | 458bd09 | ancestral congelado |
| experimental/oot-fidelity-depth | 80b31ac | referência de fog/depth, congelar |
| experimental/rgds64-dobra-fi | d94aef2 | última linha Miyoo+RGDS64/Dobra a congelar |
| experimental/rgds64-native-fi | 0aa3ab5 | único commit divergente de pin/cadência; revisar testes correspondentes |
| experimental/rgds64-next | e2a16d1 | referência Next congelada |
| fix/arm64-diagnostic-resume | f8d5a2f | referência ABI/S2DEX congelada |
| fix/native-clean-fidelity | 189ee57 | ancestral congelado |

Comparação com d94aef2: native-clean 25 commits atrás, fix/native-clean-fidelity 24 atrás; rgds64-native-fi diverge 1 à frente/15 atrás (3 arquivos de workflow/docs/pin). bananaos-tiler-ab é descendente +5 (12 arquivos), merece extração seletiva das ferramentas. Nenhuma dessas linhas é uma base para merge na candidata 1.0.

## RGDS64: preservar o que é transversal

- main 5e2884c: ledger/coordenador. dev 4a051de: predecessor congelado. Next 4b5181c e Foundation 463129a: preservar renderer, pesquisa e PR #8; não remover por causa do OoT.
- Linhas específicas de OoT a congelar: native-runtime 88e4387, oot-native-clean 52c5bf7, oot-native-60 44576e1, oot-foundation-fi a8171f3, oot-dobra-fi 645d365, oot-fidelity-depth 2b0c395, fix/oot-native-fidelity 6e01090. Comparação com 645d365: Foundation 28 atrás; foundation-fi diverge +2/-23 (direto canônico e fixture de cadência); native-60 +2/-97 (overlay/FI); native-clean +12/-102. O delta deste último contém commits SM64 e módulos comuns: não tratar tudo como descartável.
- Preservar experimental/bananaos-0.6-sdk (307d29b), experimental/mali-pass-audit (4b2e9b9), evidence/* e recursos genéricos. Todas as branches Miyoo64/SM64/MK64/native-portability permanecem fora do escopo de exclusão indiscriminada.
- Comprovado pelos manifestos SM64 12d4990 (historical revision 12d499020b785501f16d77f340badd93f382dc2b) e MK64 9b19474 (historical revision 9b194747b851e06186103513bc0ac13f7d13beee): arquivos `rgds_oot_font.h`, `rgds_oot_footer_font.h`, `rgds_oot_skin.*` e notices são usados em menus de outros jogos. Preservar também SDL input, PCM, compositor, clock, launch guard, estado, métricas e respectivas regressões. Não apagar por nome.
- Adapters OoT exclusivos, antigos worker/IPC/compat DSO, receitas `ports/oot` e `tools/oot-native-port.py` podem sair dos caminhos ativos após mapa de referências e teste de builds dos outros jogos; manter tags/fixtures históricas. Não remover o interpretador de teste que fornece referência de N64 sem substituto.

## Recuperar antes de aposentar

| Origem | Candidato útil | Regra |
|---|---|---|
| oot-rgds-test a8f6510 | tools/oot-bananaos-telemetry.py, tools/oot-bananaos-ab.py, testes SDK/telemetria | Adaptar parser a logs da candidata, manter leitura não invasiva e sem toggles automáticos |
| oot-rgds-test d94aef2 | tests/depth-callback-batch.py e testes S2DEX, FI, relocação | Portar casos e expectativas para novo ABI, não o código de cart 1.1 |
| RGDS64 a8171f3 | tests/fi-clock.c, tests/oot-native-fi.c, e5a8a4e | Revisar cadência, expiração, alvo canônico e proteção de estado; sem substituir frame_clock funcional |
| RGDS64 645d365 | tests/oot-fi-isolation.c, oot-dobra-fi.c, oot-fog-ucode.c, oot-depth-init.c, texture-order.c, s2dex.c | Reaproveitar vetores/situações de regressão, adaptar para donor atual |
| RGDS64 6e01090/2b0c395 | docs/OOT-VISUAL-FIDELITY.md e fixtures de depth/blend/fog | Não importar aproximações ou flags sem reproduzir defeito atual |
| Shipwright dev a0bf49b | mapeamentos, diagnósticos VBO, build/loader, organização de opções | Referência pontual; não importar LUS, ImGui, OTR/O2R ou sistema de mods |
| SM64/MK64 | infraestrutura validada, métricas/PCM, lifecycle, texturas, input | Preservar em sua origem; compartilhamento só mediante benefício e testes |

Evidência histórica útil: RGDS64 Dobra FI (historical revision 645d365b8898b5e25acfa252553f576fd39b0ef1) registra 378 rejeições hd_bg_begin, 744 backoff skips, e 4.337 probes de depth ~6,735 s acumulados numa sessão. Memo projetado 5.071/1.155.990 hits. Esses números justificam não ressuscitar caches grandes, cópias/IPC ou replay indiscriminado; não são benchmarks da candidata OoT-3DS. Verificar os problemas correspondentes antes de alterar produção.

## Limpeza interna da candidata

- README ainda aponta experimental/native-abi e descreve integração faltando; atualizar apenas com evidências atuais. Default do repositório ainda experimental/bananaos-gles; promover a linha aprovada para main depois do gate.
- `tools/prepare_donor.py` cria experimental/rgds-native-gles e apenas copia módulos, sem aplicar pilha completa. Antigo fluxo P0: retirar como entrada principal ou manter sob histórico se houver consumidor; `tools/build_native.py` é fluxo de build a preservar.
- 51 patches: inventariar por funcionalidade e símbolos, materializar árvore consolidada ou compactar pilha com equivalência da árvore (mesmo donor, diff verificável). Não apagar patches por contagem. Preservar libultra/Gfx/Acmd, S2DEX, SceneCmd, relocation sidecars, low arena, VROM/asset repack, endian, DMA, SRAM, interpolação, audio e GL. NATIVE-ABI e NATIVE-ASSET-PACK registram proveniência de ferramentas do antigo a8f6510; manter créditos.
- Retirar somente código 3DS/PICA/Citro3D/libctru comprovadamente não usado pela build Linux; não remover semântica herdada sob guardas 3DS (por exemplo margens de culling, matriz, replay, HUD e assets). Não ativar macro __3DS__ globalmente.
- Consolidar 3 workflows: donor-p0 legado, regressões de integração, census ARM64. Manter todos os gates exclusivos, restringir execução à linha suportada e PRs/manuais. Sem secrets, ROM ou release privada temporária. Verificar produção com headers/SDK reais; contracts/ permanece fixture.
- Rever ferramentas, variáveis de ambiente, traces e macros. Testes de regressão e diagnósticos opt-in têm valor; remover experimentos mortos e caminhos incompatíveis, não evidência. Settings só expõem opções implementadas, manter pendências/resoluções reais explícitas.
- Remover caminhos alternativos ARM32, GPU worker, cópia generalizada de VRAM, PICA emulação e mudanças de kernel do plano de produto; não desativar culling global, depth ou fidelidade por performance. Sem ativar flags de caches/VBO aleatórias.
- Preservar os cinco HEADs de agente e branches anteriores até identificar commits adicionais (incluindo eventual culling) e criar tags/refs imutáveis; nunca force-push ou apagar branches com PRs/consumidores. Ao fim, main para versão estável e uma linha dev se houver trabalho futuro. Histórico preservado em tags/arquivo, não branches ativas concorrentes.

## Ordem obrigatória (sem alterações destrutivas agora)

1. Aprovação explícita pelo usuário de ELF/commit exato em QEMU e aparelho; separar evidência de cada estágio. Registrar checksum do ELF e plano local, sem enviar conteúdo.
2. Tag da referência aprovada e inventário de branches/PRs/releases/workflows/consumidores, dependências e histórico. Guardar refs completos e preservar artefatos privados locais. Confirmar o culling no commit que será efetivamente promovido.
3. Criar branch refactor/native-consolidation a partir da referência, recuperar somente casos/testes e soluções comprovadas em lotes. Comparar árvore/diffs e build incremental/completo. Não introduzir feature nova durante limpeza.
4. Remover duplicação e código não alcançado com grafo de link, mapa de símbolos, preprocessor guards, Makefile e tests. Rodar CI ROM-free, build privado e QEMU; A/B físico nas mesmas cenas, resolução, opções e firmware. Nenhuma regressão em FPS/frame times, memória, visual, áudio, saves, HUD/touch, controles, configurações, interpolação ou culling. Checar build SM64/MK64 se tocar módulos comuns.
5. Promover somente após aceite. Atualizar README/ledger/links e marcar antigos repos como referência. Desabilitar CIs antigos quando não houver consumidor ou PR. Arquivamento reversível de oot-rgds-test e shipwright-rgds apenas depois de confirmar preservação do histórico e ferramentas. Não excluir os repositórios. Exclusão de branches/tags ou artefatos requer revisão explícita e não faz parte desta auditoria.

**Limites:** auditoria de arquitetura, refs, histórico seletivo, árvores, manifestos, código/documentação selecionados e evidência publicada; não é prova de cada linha de código morto, não foi feito novo full-game build nem acesso ao PC/aparelho. A candidata 766e4fc passou CI ROM-free, mas ainda sem aprovação física integrada registrada na issue #1. Nenhuma branch/repo foi alterada ou apagada nesta revisão.
