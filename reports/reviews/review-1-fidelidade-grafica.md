# Revisão adversarial independente 1/10 — FIDELIDADE GRÁFICA (Fase III)

Data: 2026-12-25. Repositório: `/home/luiz/dev/oot-rgds-phase3/repo`.

Escopo e método: revisão cética de leitura estática do branch integrado, dos relatórios em
`reports/`, de `references/audit-phase2/FIDELITY_CONTRACT.md`, do diff
`187bb92..HEAD -- port donor native-base.diff tests Makefile Makefile.native` e dos fixtures
citados. Não editei o repo, donor, audits ou sistema; não usei SSH/hardware/rede; não alterei
estado. Rodei apenas leitura/verificações host: `python3 tools/native_workspace.py verify`
→ PASS (`d39a497172a977b08415267a320190f54729fa52`).

Observação de base: o trabalho foi pedido sobre `a1928d8`. Durante a leitura o HEAD local
avançou para `1f1ae81`, mas os commits adicionais são apenas `p3-tests` (fixtures/golden/
lifecycle/mutation) e correção de formatação do relatório ISA (`6a83f30`); o código em
`port/`, `Makefile.native` e `native-base.diff` relevante continua idêntico ao de `a1928d8`.
As linhas citadas são do HEAD `1f1ae81` (mesmas linhas de `a1928d8` nos arquivos de código
alterados).

Legenda de veredito por achado: **aprovar** / **condicionar** / **rejeitar**. Tags de
evidência conforme `FIDELITY_CONTRACT.md` (D1–D7, C1–C7).

---

## Resumo executivo

1. **O caminho SDL default não foi promovido a KMS nem a shaders não validados pelo código
   default** — sem `RGDS_DISPLAY_KMS=1` e sem perfil Phase 3, `RGDS_P3_SHADER_EXACT` fica 0 e
   o backend é SDL. Isso é positivo e está coerente com o contrato de manter experimentos
   atrás de flag.
2. **Porém o backend KMS/lower opt-in tem bugs bloqueantes de fidelidade** que os fixtures
   atuais não detectam: a tela inferior não é marcada dirty quando a UI muda (R1-01), a epoch
   de recomposição do menu/filtro nunca incrementa (R1-02), o snapshot de `present_top`/dim
   não está pinado ao slot mostrado e pode compor um slot descartado/limpo ou fazer feedback
   loop (R1-03), e o overlay no caminho composto KMS usa programa/uniforms errados quando
   filtro/menu está ativo (R1-04). Os relatórios `INDEPENDENT_LOWER_SCREEN.md` e
   `DIRECT_SCANOUT_IMPLEMENTATION.md` afirmam comportamento que o código real não entrega.
3. **Perfis e flags de shader/textura estão desalinhados**: `RGDS_P3_TEXTURE_CONST` não é
   consumido e o bypass de textura constante é ligado por `RGDS_P3_SHADER_EXACT=1` (R1-06).
   Pior: o perfil **`optimized` (recommended)** dos launchers liga `RGDS_P3_SHADER_EXACT=1`
   (remoção de clamps + bypass de textura constante) sem validação D5/D6/D7 em Mali/Panfrost,
   contrariando a regra de ouro do contrato para promoção como default (R1-07).
4. **O núcleo matemático do shader exact (point/final) e o detector de textura constante
   são condicionalmente aceitáveis em host** (D1/D2 limitados, com premissas explícitas), e
   `RGBA8UI`, bilinear/bicubic, `mediump`/FP16 e `BLEND-03` permanecem rejeitados/não
   ativados. Render targets/DEC aliases/lazy canonical/depth discard preservam a ordem e a
   semântica do baseline, com uma falha menor de rollback (R1-12).
5. **FID-16 E/F está implementado de forma determinística no donor e o fixture host é
   correto no escopo que cobre, mas FID-16 continua incompleto** (glows/lens flare reais
   seguem sem depth; C não implementada) e o teste não compila os caminhos reais de
   `z_play/z_kankyo/z_lights` (R1-14). **FID-05** tem prova exaustiva interna da fórmula
   escolhida, mas a decisão por replicação não tem pin/oráculo externo e o tracker ainda a
   marca `BLOCKED_EXTERNAL`; não há base para declarar fidelidade visual CI em cena (R1-13).
6. **Há regressões de teste/build/API**: `make test` passou a depender do checkout ignorado
   `donor/` sem skip (R1-08), `rgds_display_consume` perdeu a guarda de `pending` no caminho
   SDL (R1-09), o fallback "SDL seguro" de `RGDS_DISPLAY_KMS=1` sem `-DRGDS_P3_KMS` deixa
   `SDL_BANANA_PANELS` sem stack (R1-10), e `Makefile.native` ativou `-mtune=cortex-a55` e
   `-DRGDS_P3_KMS=1`/include externo de libdrm por default (R1-11).

**Parecer geral: REJEITAR a promoção do pacote como "fidelidade completa" e CONDICIONAR a
promoção de KMS/perfis shader.** O default SDL/legacy pode permanecer; os itens abaixo
precisam ser corrigidos/testados antes de qualquer pacote que ofereça `direct_kms`/lower
independente ou `optimized` com shader exact como recomendado.

---

## Achados

### R1-01 — Bloqueante — `kms_lower_dirty` nunca é marcado em mudança de UI: tela inferior KMS fica estática

- **Arquivos/linhas:** `port/platform_display.c:303-312` (guarda
  `if(!force&&!d->kms_lower_dirty)return 1;`); escritas de `kms_lower_dirty` apenas em
  `port/platform_display.c:104,214,242,310-311,372,424`; chamadas de mudança de UI em
  `port/banana_platform.c:265-271,299-303,500-509`; fixture em
  `tests/p3_kms_display_fixture.c:192-201`.
- **Evidência:** `rgds_gles_bottom()` faz upload para `compositor.bottom`, mas não conhece
  `RgdsDisplay`; `banana_platform.c` chama `rgds_display_present_lower(&display,0)` após
  `changed`, sem setar `kms_lower_dirty=1`. `rgds_display_present_lower` com `force=0` e
  `dirty=0` retorna imediatamente; consequentemente `p3_kms_present_lower`/
  `rgds_gles_draw_lower_scanout`/flip do CRTC inferior não são chamados. Os únicos caminhos
  que mostram lower são `force=1` (reset de cena, probe, resume) ou quando um retry anterior
  deixou `dirty=1` após falha.
- **Contraexemplo/raciocínio:** em gameplay normal, após `PortRgds_ResetGameUI()` (força
  lower), qualquer mudança de HUD/rótulo/mapa no tick lógico é desenhada em CPU e enviada a
  `compositor.bottom`, mas o BO inferior mostrado permanece o antigo; o loop de menu
  (`rgds_platform_menu_tick`) também não atualiza a tela inferior ao navegar. A afirmação de
  `INDEPENDENT_LOWER_SCREEN.md:34-39,59-65` ("só quando changed ... upload ... present_lower
  ... dirty não é descartado") não se cumpre porque o produtor do dirty não existe. O
  fixture só testa `force=1`, depois uma rejeição simula dirty=1 e testa retry; nunca testa
  "changed → flip sem force".
- **Correção exigida:** marcar dirty antes de chamar `present_lower` quando a UI mudar (ex.:
  `rgds_display_present_lower(&display, force ? 1 : <changed>)`, ou função
  `rgds_display_mark_lower_dirty` chamada após `rgds_gles_bottom` e antes do present; menu e
  exit confirm idem). Não alterar o caminho SDL.
- **Teste exigido:** fixture com `changed=1`, `force=0`, `kms_lower_dirty=0` deve chamar
  `p3_kms_present_lower`/`rgds_gles_bottom` e limpar dirty em sucesso; com `changed=0` não
  deve chamar. Incluir menu/exit confirm e rejeição com retry.
- **Veredito:** **rejeitar** o caminho KMS/lower como entregue; bug de lógica, não C6.

### R1-02 — Alto — Epoch de apresentação nunca incrementa: menu/filtro KMS não recompõem upper

- **Arquivos/linhas:** `port/gfx_rgds_gles.c:53` (`unsigned presentation_epoch`),
  `:1100` (`rgds_gles_presentation_epoch` retorna `s.presentation_epoch`), `:458-459`
  (`rgds_gles_set_presentation_filter`/`set_menu_visible` não incrementam); uso em
  `port/platform_display.c:334-336` (`key=rgds_gles_presentation_epoch()*2+(overlay?1:0)`;
  early return se `kms_menu_key==key`); chamada de menu em `port/banana_platform.c:304-312`;
  mock do fixture em `tests/p3_kms_display_fixture.c:27,73,203-210`.
- **Evidência:** não existe nenhuma atribuição a `s.presentation_epoch` no arquivo (grep
  apenas declaração e getter). Logo a epoch é sempre 0 e a chave KMS é apenas
  `overlay ? 1 : 0`. O fixture mocka `rgds_gles_presentation_epoch` com `gles_epoch`
  controlado manualmente e por isso não detecta que o módulo real não incrementa. O relatório
  `INDEPENDENT_LOWER_SCREEN.md:114-118` afirma explicitamente que a epoch cobre mudanças de
  filtro/menu; é falso no código integrado.
- **Contraexemplo/raciocínio:** (a) com overlay desligado, abrir o menu a primeira vez
  (`kms_menu_key=-1` → 0) compõe e grava `key=0`; fechar e abrir o menu uma segunda vez,
  sem mudar overlay/filtro, `present_menu(force=0)` retorna 1 sem recompor nem flipar o upper
  — a cena dim não aparece na segunda abertura. (b) enquanto pausado, alterar
  `RGDS_FILTER_MODE`/`RGDS_FILTER_INTENSITY` (setter só mexe em `RgdsCompositor`, não na
  epoch) e chamar `present_menu(0)` retorna cedo e ignora o novo filtro/intensidade. (c)
  `rgds_gles_presentation_epoch` não considera mudança de `menu_visible`/filtro.
- **Correção exigida:** incrementar `s.presentation_epoch` em
  `rgds_gles_set_presentation_filter` (incluindo mudança de intensidade) e
  `rgds_gles_set_menu_visible` quando o estado efetivo mudar (ou usar um contador
  monotônico equivalente), e fazer a chave incluir mudanças relevantes de menu/filtro.
- **Teste exigido:** teste real (ou fixture que use o módulo `gfx_rgds_gles` real, não um
  mock de epoch) chamando setters de filtro/menu e verificando que `present_menu(0)` chama
  `p3_kms_begin_composed_upper`/flip uma vez por mudança; testar segunda abertura de menu.
- **Veredito:** **rejeitar** a alegação de menu/filtro KMS recomposto; bug de lógica.

### R1-03 — Alto — Snapshot `present_top`/dim não é pinado ao slot mostrado; pode compor slot descartado/limpo ou gerar feedback loop

- **Arquivos/linhas:** `port/gfx_rgds_gles.c:524` (`present_top` atualizado para
  `upper->color` no início do draw), `:858` (eager), `:879` (hidden restaura `held_top`),
  `:1104` (compositor KMS lê `targets.present_top` como fonte); `port/platform_display.c:337`
  (`rgds_display_discard(d)` antes de compor menu); `:267-273` (`discard` cancela slot
  pending); `port/p3_kms.c:1324-1328` (`p3_kms_discard_upper` não restaura `present_top`);
  `:1372-1385` (`p3_kms_begin_composed_upper` adquire slot livre e compõe a partir de
  `present_top`); `:853-868` (`clear_all_slots` limpa todos os BOs superiores/inferiores);
  `:1477,1489-1493` (recuperação limpa slots e repinta a partir de `present_top`);
  `:1565` (resume limpa slots); `port/p3_present.c:386-398` (`p3_present_note_dim` sem
  chamador de produção — só o fixture `tests/p3_present_fixture.c:136-146`);
  `reports/INDEPENDENT_LOWER_SCREEN.md:106-113`.
- **Evidência:** `present_top` recebe o `upper->color` do slot em que o draw foi iniciado,
  antes de o flip ser submetido/apresentado; `rgds_display_discard`/`p3_kms_discard_upper`
  cancelam o slot pending sem atualizar `present_top` para o slot mostrado. O caminho
  `rgds_display_present_menu` sempre chama `rgds_display_discard` antes de
  `p3_kms_begin_composed_upper`; além disso `p3_kms_discard_upper` libera o slot para
  reuso e `p3_present_acquire_upper` reutiliza o primeiro slot FREE, podendo devolver
  exatamente o slot cujo texture está em `present_top`. O compilado usa `present_top` como
  textura de entrada e o mesmo FBO como alvo (feedback loop GLES: amostrar a textura
  anexada ao FBO atual; indefinido/erro). Em recuperação/resume, `clear_all_slots` limpa
  todas as texturas EGLImage de scanout e depois o repaint compõe upper a partir de
  `present_top` que, no gameplay direto, é justamente uma dessas texturas agora preta —
  `INDEPENDENT_LOWER_SCREEN.md:106-113` e `DIRECT_SCANOUT_IMPLEMENTATION.md:170-176`
  prometem snapshot da última pose apresentada/pinada; o pin por slot (`p3_present_note_dim`)
  nunca é chamado pela produção.
- **Contraexemplo/raciocínio:** pose direta é desenhada no slot 1 (pending, `present_top =
  um_upper[1].tex`) e o dono de apresentação (menu/suspend) chega antes do consume; o
  `frame_clock` chama `o->discard` (`port/frame_clock.c:88-90,206,230`, `discard_for_owner`),
  cancelando o slot 1. No menu, `present_menu` adquire o menor slot FREE (slot 1) e compõe slot 1 ←
  `present_top` (`um_upper[1].tex`), isto é, lê e escreve a mesma textura. Mesmo sem o
  mesmo slot, o menu exibe a pose *não apresentada* descartada, não a última mostrada.
  Após recuperação/resume, `clear_all_slots` zera `um_upper[slot].tex` e o repaint compõe
  preto; o relatório afirma "repinta a partir das texturas GL persistentes".
- **Correção exigida:** manter uma textura de snapshot dedicada (ou pinar por índice o
  texture do último slot efetivamente `SHOWN` e atualizar no evento de flip, não no início
  do draw), impedir `rgds_gles_compose_scanout_upper` de usar o mesmo texture do FBO alvo,
  restaurar o snapshot a partir do slot mostrado em `discard` e preservar a textura do
  último frame antes de `clear_all_slots` em resume/recover; ligar `p3_present_note_dim`
  ou remover a alegação de snapshot pinado. Em recovery/resume, manter cópia/snapshot em
  alvo RGBA8 persistente (o `upper_selected` não é fonte no caminho direto).
- **Teste exigido:** fixture com IDs de FBO/texture distintos verificando source != target e
  que `discard`/menu usam o slot mostrado, não o descartado; teste de recovery/resume
  verificando que o repaint não compõe preto (mock deve distinguir clear de source); teste
  de `clear_all_slots` + `present_top`.
- **Veredito:** **rejeitar** a alegação de snapshot/dim congelado e de repaint persistente;
  bug de lógica/estado GL.

### R1-04 — Alto — Overlay no caminho composto KMS usa programa/uniforms errados quando filtro/menu está ativo

- **Arquivos/linhas:** `port/rgds_compositor.c:266-291` (KMS
  `rgds_compositor_upper_to_fbo`), comparar com `:218-248` (`rgds_compositor_draw`);
  `port/perf_overlay.c:509-538` (`rgds_perf_overlay_compose` não faz bind de programa/VAO,
  escreve `Uniform1i(flip_y,1)` e desenha com o programa corrente);
  `port/gfx_rgds_gles.c:1101-1108`; teste que codifica a divergência em
  `tests/p3_present_scanout_fixture.c:143-153`.
- **Evidência:** no caminho SDL normal, quando `plain=1` e o upper usa efeitos
  (`upper_plain=false` porque há filtro/menu), `rgds_compositor_draw` troca explicitamente
  para `c->compose_plain` antes do overlay (`:234-235`) e, quando `plain=0`, zera
  `filter_mode`/`dim` (`:236-239`); o overlay é então desenhado no compositor "sem
  filtro/dim" e recebe `compose_plain_flip`/`compose_flip` coerente com o programa corrente.
  Em `rgds_compositor_upper_to_fbo` **não há essa transição**: com `filter_mode!=0` ou
  `menu_visible!=0` e `plain=1`, o programa corrente é `c->compose`, mas o overlay recebe
  `flip = c->compose_plain_flip` (`:282`) e é desenhado com as uniforms `dim`/`filter_mode`
  ainda ativas; com `plain=0`, também não há o reset de filtro/dim. Como
  `rgds_perf_overlay_compose` usa o programa corrente, o overlay KMS fica dimido/filtrado e
  pode receber `flip_y` no local errado (ou não receber). O fixture
  `p3_present_scanout_fixture.c:143-153` chama `rgds_compositor_set_filter(&c,2,50)` e
  `rgds_compositor_upper_to_fbo(...,with_overlay=1)` e **espera** `last_program_ids[2] ==
  compose_id`, ou seja, valida o comportamento divergente do SDL em vez de comparar com
  `rgds_compositor_draw`.
- **Contraexemplo/raciocínio:** default de produção tem `RGDS_P2_COMPOSE_PLAIN=1`; com
  menu aberto (`menu_visible=1`, dim 0.55) e overlay de performance ligado, o SDL desenha o
  overlay sem dim (programa plain); o KMS composto desenha o overlay com `dim=1` no shader
  de efeitos (o overlay sofre o dim de 0.55 e, se houver filtro, o filtro). Isso quebra a
  afirmação de que o caminho composto KMS preserva a equação do compositor atual e o
  overlay de performance não entra como efeito de fidelidade.
- **Correção exigida:** replicar em `rgds_compositor_upper_to_fbo` a mesma máquina de
  programa/uniforms de `rgds_compositor_draw` antes de chamar
  `rgds_perf_overlay_compose` (trocar para `compose_plain` quando `plain&&!upper_plain`;
  resetar/instalar filtro/dim corretamente quando `!plain`), garantindo que o `flip` passado
  corresponda ao programa efetivamente ligado. Preferir extrair uma função comum de
  "prepare effects/layers" para evitar divergência.
- **Teste exigido:** fixture/pixel test que compare o caminho `rgds_compositor_draw` (SDL)
  e `rgds_compositor_upper_to_fbo` para o retângulo superior com `filter_mode=1/2`,
  `menu_visible=0/1`, `with_overlay=0/1`; verificar programa, uniforms `dim`/`filter_mode`/
  `filter_intensity` e `flip_y` no momento do draw do overlay. Corrigir o assert atual que
  espera `compose_id` no overlay filtrado.
- **Veredito:** **rejeitar** a alegação de fidelidade do caminho composto KMS com overlay;
  bug de estado/programa GL.

### R1-05 — Médio — Descoberta KMS não exige dois conectores distintos (pode escolher o mesmo painel duas vezes)

- **Arquivos/linhas:** `port/p3_kms.c:425-522` (loop de candidatos por conector × CRTC ×
  plano primary; `d->connected=1` etc.; não deduplica connector), `port/p3_kms.c:871-925`
  (`build_req` escreve `connector_id`/`CRTC_ID` por painel no mesmo request);
  `port/p3_present.c:433-445` (`p3_discovery_select` só compara `crtc_id` e `plane_id`,
  não `connector_id`); `port/p3_kms.h:8-12` e relatório
  `DIRECT_SCANOUT_IMPLEMENTATION.md:26-28` ("dois conectores conectados").
- **Evidência:** `p3_discovery_select` aceita dois candidatos do mesmo `connector_id` se
  tiverem CRTCs/planos diferentes. `discover_candidates` gera um candidato para cada CRTC
  possível por conector e cada plano primary; `candidate_valid` não verifica unicidade de
  conector. O `build_req` então adiciona `CRTC_ID` do mesmo conector duas vezes com CRTCs
  distintos (e `ACTIVE`/`MODE_ID` em dois CRTCs para um conector), configuração inconsistente
  que pode ser rejeitada no commit ou, pior, não representar os dois painéis físicos.
- **Contraexemplo:** dois candidatos `{connector_id=31, crtc=40, plane=50}` e
  `{connector_id=31, crtc=41, plane=51}` passam por `candidate_valid` e pela deduplicação
  atual; `p3_discovery_select` retorna ambos como top/bottom. O top override por id/name
  também não detecta que só há um conector físico.
- **Correção exigida:** rejeitar candidatos com `connector_id` já escolhido (e validar que
  os dois conectores têm `has_mode_1024x768`/`connected` e CRTC/plano distintos);
  adicionar verificação de que `top_connector_id` não coincide com o bottom. Registrar no
  log se os dois painéis usam conectores diferentes.
- **Teste exigido:** caso negativo no `p3_present_fixture.c` com dois candidatos do mesmo
  conector e CRTCs/planos distintos → `p3_discovery_select` deve falhar; caso positivo com
  dois conectores distintos; teste com `RGDS_KMS_TOP_CONNECTOR` apontando para conector
  ausente/duplicado.
- **Veredito:** **condicionar** (C6/C2; bloqueia ativação segura do backend KMS até a
  correção; não afeta SDL default).

### R1-06 — Alto — `RGDS_P3_TEXTURE_CONST` não é consumido; bypass de textura constante é controlado por `RGDS_P3_SHADER_EXACT`

- **Arquivos/linhas:** `port/gfx_rgds_gles.c:1227-1232` (`textures.constant_bypass_enabled=!!s.shader_exact;`
  e leitura apenas de `RGDS_P3_SHADER_EXACT`); `port/rgds_texture_resources.h:71-75` (predicado
  usa `enabled`); `port/rgds_settings.c:150-155` (`effects_exact` calculado com
  `RGDS_P3_TEXTURE_CONST`); launchers `tools/phase3/launchers/Ocarina of Time - Optimized 1024.sh:8-9`
  (`SHADER_EXACT=1`, `TEXTURE_CONST=0`) e `...Experimental GLES.sh:8-9` (`SHADER_EXACT=0`,
  `TEXTURE_CONST=1`); `tools/phase3/profile_table.py:49-51,73-75,172-173`;
  `reports/PHASE3_PROFILES_AND_PACKAGING.md:48,65-67,208-210`.
- **Evidência:** `RGDS_P3_TEXTURE_CONST` não aparece em nenhum consumidor de runtime (grep
  em `port/`: só `rgds_settings.c` e o log). O código liga o bypass constante quando
  `RGDS_P3_SHADER_EXACT=1` (junto com point/final clamp). Resultado real:
  - `optimized` / `reference` / `direct_kms` / `diagnostic`: exportam `TEXTURE_CONST=0`,
    mas o bypass fica **ligado** (porque `SHADER_EXACT=1`);
  - `experimental_gles` / `max_experimental`: exportam `TEXTURE_CONST=1`, mas ficam com
    shader exact e bypass **desligados** (porque `SHADER_EXACT=0`).
  Além disso `rgds_settings_effective()` registra `effects_exact=1` para `optimized`
  (porque vê `SHADER_EXACT=1` e `TEXTURE_CONST=0`), embora o bypass esteja ativo — o log
  não reflete o estado real do renderer. O relatório de profiles ainda diz que
  `RGDS_P3_SHADER_EXACT`/`TEXTURE_CONST` estão "planned/inert until integrated", o que ficou
  obsoleto após a integração.
- **Contraexemplo/raciocínio:** um A/B de perfil que compare `optimized` (TEXTURE_CONST=0) e
  `experimental_gles` (TEXTURE_CONST=1) atribuiria a diferença de shaders ao perfil
  errado: `optimized` tem clamp removido + bypass constante; `experimental_gles` não tem
  nenhum dos dois. Não é possível ligar somente textura constante nem somente clamps via
  flags documentadas.
- **Correção exigida:** ler `RGDS_P3_TEXTURE_CONST` independentemente em `rgds_gles_open`
  (ou separar o perfil em bits explícitos), fazer `constant_bypass_enabled` depender do
  flag próprio, e manter `RGDS_P3_SHADER_EXACT` apenas para point/final clamp. Alinhar
  `rgds_settings_effective`/logs/docs; definir o que `effects_exact` significa após a
  separação.
- **Teste exigido:** fixture de integração (não só teste de `rgds_textures_upload`) que
  inicialize o renderer/contexto com todas as combinações dos dois flags e verifique
  `constant_bypass_enabled`, fonte do shader e log `[p3-shader-exact]`; teste de launcher que
  compare env exportado vs comportamento esperado.
- **Veredito:** **rejeitar** o mapeamento de flags/perfis como está; o bypass em si pode ser
  mantido condicionado após separar o flag.

### R1-07 — Alto (bloqueante para promoção) — Perfil `optimized` (recommended) ativa shader exact não validado em Mali/Panfrost, contra a regra de ouro do contrato

- **Arquivos/linhas:** `tools/phase3/launchers/Ocarina of Time - Optimized 1024.sh:7-9`
  (`optimized`, `RGDS_P3_SHADER_EXACT=1`), `...Reference 1024.sh:7-9`,
  `...Direct KMS.sh:7-9`, `...Diagnostic.sh:7-9`; `reports/SHADER_OPTIMIZATION_REPORT.md:5-8,119-123`
  (tudo host/offline, sem Mali/G52, sem D5/D6/D7 físico); `reports/PHASE3_PROFILES_AND_PACKAGING.md:46-53`
  (`optimized` é o perfil recomendado); `references/audit-phase2/FIDELITY_CONTRACT.md:300-304`
  (regra de ouro: D2 host + D3/D4 sem D1/D6/D7 só pode ser aceito como flag opcional
  **não-default**, nunca default de produção nem "fidelidade comprovada").
- **Evidência:** `SHADER_OPTIMIZATION_REPORT.md` mede 34 fragmentos do fixture com o
  emissor/compilador Bifrost offline e GL llvmpipe; não executa em Mali-G52, não cobre
  `st_nir_lower_wpos_ytransform`/`res_indices`, e diz explicitamente que não é Mali nem
  campanha física. Ainda assim o perfil **recomendado** do pacote ativa
  `RGDS_P3_SHADER_EXACT=1` (e, por R1-06, também o bypass constante) para todo usuário que
  escolher `Ocarina of Time - Optimized 1024.sh`; `Reference` também não é baseline (liga o
  mesmo exact+bypass). Não há launcher com `SHADER_EXACT=0,TEXTURE_CONST=0` salvo o
  `experimental_gles` acidental (que tem `SHADER_EXACT=0,TEXTURE_CONST=1`, mas o flag de
  textura é ignorado).
- **Contraexemplo/raciocínio:** uma diferença de compilação/execução Panfrost (precisão de
  `textureLod`, otimização de clamp, branch de filtro, lowering de `gl_FragCoord`/derivadas)
  em uma cena real não é coberta por D2 llvmpipe; o contrato exige D5/D6/D7 para promover
  como default. O `RGDS_P3_SHADER_EXACT` foi descrito pelo próprio time como opt-in; o
  launcher recomendado o torna opt-out implícito.
- **Correção exigida:** manter `RGDS_P3_SHADER_EXACT=0` no perfil recomendado/default (e em
  Reference, se "reference" significa baseline) até campanha física/D5/D6/D7 e D2 em cenas;
  oferecer `Experimental GLES/Exact` separado para os bits de shader. Não declarar
  `optimized` como fidelidade comprovada; atualizar relatório/decisão.
- **Teste exigido:** gate de empacotamento que exige `SHADER_EXACT=0` no perfil recomendado
  (ou aprovação explícita documentada), além dos testes host existentes; teste de perfil que
  valide cada flag exportado contra comportamento real (após R1-06).
- **Veredito:** **rejeitar** a promoção do perfil recomendado com shader exact habilitado;
  condicionar aos testes físicos previstos no contrato.

### R1-08 — Médio — `make test` passou a depender do checkout ignorado `donor/`; fixtures FID são estáticos e não compilam os caminhos reais

- **Arquivos/linhas:** `Makefile:192-193` (`python3 tests/phase3_fid16_fixture.py` e
  `phase3_fid05_fixture.py` no `make test`); `tests/phase3_fid16_fixture.py:30-38` (lê
  `DONOR/...` com `read()` antes de qualquer skip/verificação de existência),
  `tests/phase3_fid05_fixture.py:28-30` (idem); `tests/phase3_fid16_fixture.py:45-86`
  (checagens por string/regex em `z_play.c`, `z_kankyo.c`, `z_lights.c`);
  `tests/phase3_fid16_fixture.py:88-136` (compila apenas `zbuffer.c` + fixture, não
  `z_play/z_kankyo/z_lights`).
- **Evidência:** `donor/` é ignorado (`git status --ignored` mostra `!! donor/`), conforme
  regra do repo os testes públicos não devem depender de checkout privado. Em um clone
  fonte limpo (sem materializar `donor/` via `native-base.diff`), `make test` falha com
  `FileNotFoundError` antes de qualquer mensagem SKIP; o relatório `FID16_STATUS.md` só
  cita PASS com donor presente no worktree. `phase3_fid16_fixture.py` não compila
  `z_kankyo.c`/`z_lights.c`/`z_play.c`, então erros de tipo/linkagem nessas alterações
  (por exemplo, chamada com protótipo errado) não seriam detectados pelo fixture; as
  checagens de atribuição são regex positivas/negativas sobre texto.
- **Contraexemplo/raciocínio:** se o helper `rgds_fid16_read_zbuf` fosse bem compilado (como
  no fixture) mas `z_kankyo.c` chamasse a função com argumentos trocados em uma reescrita,
  o regex poderia continuar passando e o `make test` não compilaria o arquivo; um clone
  limpo não roda a suíte inteira. A intenção de manter o baseline portável (testes donor
  como `SKIP`) foi quebrada por adicionar os dois fixtures ao alvo default.
- **Correção exigida:** (a) fazer os fixtures detectarem `donor/` ausente e emitirem SKIP
  explícito (ou movê-los para alvo `test-donor`/`PHASE3_REQUIRE_DONOR=1`), preservando
  `make test` em clone fonte; (b) para FID-16, compilar/testar os três arquivos donor reais
  em fixture host (com stubs de `PlayState`/protótipos necessários) ou compilar o objeto
  `z_kankyo.o`/`z_lights.o`/`z_play.o` no build donor para validar linkagem; manter os
  testes unitários de buffer/bounds como complemento.
- **Teste exigido:** `make test` em checkout sem `donor/` (deve PASS com SKIPs claros);
  `make test` com donor materializado (deve PASS); compilação real dos três TUs donor no
  fixture ou no build.
- **Veredito:** **condicionar** a suíte/pacote; não é bug de runtime, mas é regressão de gate
  e cobertura de teste.

### R1-09 — Médio — `rgds_display_consume` removeu a guarda `if(!d->pending)return` no caminho SDL

- **Arquivos/linhas:** `port/platform_display.c:280-298` (novo código começa com
  `d->pending=0;` sem checar pending antes; no caminho SDL termina em
  `if(d->window&&allowed)rgds_display_swap(d);`); baseline `git show 187bb92:port/platform_display.c`
  (`rgds_display_consume`: `if(!d->pending)return;`); teste `tests/sdl_fixture.c:463-470`
  só chama `consume(&token,0)` (allowed=0), não cobre `allowed=1` com pending=0.
- **Evidência:** no caminho SDL, duas chamadas `rgds_display_consume(d,1)` consecutivas
  agora chamam `SDL_GL_SwapWindow` duas vezes (a segunda sem frame pendente), inflando
  `d->swaps` e apresentando um frame duplicado; antes a segunda era no-op. Em KMS o
  código usa `d->kms_pending_slot` e não chama swap se slot<0, mas a função é pública e o
  caminho SDL foi alterado por integração de KMS. O comentário da linha 281 ("consume
  exactly once") não garante unicidade sem a guarda.
- **Contraexemplo:** qualquer chamada de `rgds_display_consume(&d,1)` após
  `rgds_display_discard(&d)` (ou após o consume normal) faz swap extra no backend SDL;
  `wm_end`/present atual hoje só chama após `rgds_display_pending` true, mas o contrato da
  função e fixtures/usuários diretos mudaram.
- **Correção exigida:** restaurar em `platform_display.c` a guarda específica do caminho
  SDL: se `!d->kms && !d->pending` retornar sem swap (ou capturar `had_pending` antes de
  zerar e só chamar `rgds_display_swap` se `had_pending&&allowed`). Manter o caminho KMS
  com `kms_pending_slot`.
- **Teste exigido:** em `tests/sdl_fixture.c` adicionar `pending=0, allowed=1` → swaps não
  muda; `pending=1, allowed=1` → swaps +1; idem após discard.
- **Veredito:** **condicionar** (regressão de API/estado; baixo impacto no fluxo atual
  enquanto os chamadores guardam pending, mas correction barata e necessária).

### R1-10 — Médio — Fallback de `RGDS_DISPLAY_KMS=1` sem `-DRGDS_P3_KMS` deixa `SDL_BANANA_PANELS` desligado e simula vsync

- **Arquivos/linhas:** `port/platform_display.c:35-55` (`if(kms)
  unsetenv("SDL_BANANA_PANELS")` antes de saber se o binário tem KMS); `:170-206` (`#else`
  do `rgds_display_open` apenas loga "built without RGDS_P3_KMS; effective=sdl" e não
  restaura `SDL_BANANA_PANELS`); `:262-264` (`rgds_display_set_vsync` retorna 1 sem chamar
  `SDL_GL_SetSwapInterval` quando `kms_requested() && SDL_BANANA_PANELS==NULL`).
- **Evidência:** em build sem `-DRGDS_P3_KMS` (ou teste que compile sem o define) com
  `RGDS_DISPLAY_KMS=1` em handheld: `rgds_display_prepare_handheld` desliga a pilha de
  painéis SDL; `rgds_display_open` escolhe SDL no ramo `#else`, mas não reexecuta
  `SDL_setenv("SDL_BANANA_PANELS","stack",1)` nem reinicializa o driver; o SDL fica sem a
  política de dois painéis. Além disso `rgds_display_set_vsync` vê `SDL_BANANA_PANELS==NULL`
  e retorna sucesso sem configurar vsync, mesmo com backend SDL ativo. O relatório
  `DIRECT_SCANOUT_IMPLEMENTATION.md:84-85` afirma que sem `-DRGDS_P3_KMS` o pedido apenas
  registra e "permanece SDL; nada muda no caminho default", o que não vale para esse env.
- **Contraexemplo:** `make`/build manual de `platform_display.c` sem `RGDS_P3_KMS` +
  `RGDS_DISPLAY_KMS=1` → `SDL_BANANA_PANELS` permanece desarmado; `rgds_display_open`
  abre SDL single-panel/offscreen e `set_vsync` não aplica swap interval. O caminho
  `RGDS_DISPLAY_KMS=1` compilado com KMS e com falha de `p3_kms_open` é corrigido (`:189-191`),
  mas o ramo sem macro não.
- **Correção exigida:** restaurar `SDL_BANANA_PANELS=stack` (e reinicializar subsistema
  SDL se necessário) no ramo `#else` quando `kms_requested()`; condicionar `set_vsync`
  a `#ifdef RGDS_P3_KMS`/backend efetivamente KMS em vez de `kms_requested()` + env.
- **Teste exigido:** compilar fixture de `platform_display.c` sem `-DRGDS_P3_KMS` com
  `RGDS_DISPLAY_KMS=1`: verificar `SDL_BANANA_PANELS=stack` e chamada de
  `SDL_GL_SetSwapInterval`; testar smoke de fallback SDL.
- **Veredito:** **condicionar** (impacto em build não-KMS/custom; o Makefile integrado
  atualmente define `-DRGDS_P3_KMS=1`, mas a promessa de fallback seguro está incompleta).

### R1-11 — Médio — `Makefile.native` ativa `-mtune=cortex-a55`, `-DRGDS_P3_KMS=1` e include externo de libdrm por default sem alinhamento com tracker/gates

- **Arquivos/linhas:** `Makefile.native:20` (`TUNE ?= -mtune=cortex-a55`), `:51,54`
  (`GAME_FLAGS`/`HOST_FLAGS` usam `$(TUNE)`), `:53-56`
  (`PHASE3_LIBDRM_INC ?= $(abspath $(NATIVE_ROOT)/../sdk/libdrm)`;
  `HOST_FLAGS` adiciona `-DRGDS_P3_KMS=1` e `-I...`); `port/p3_kms.c:25-30` inclui
  `<xf86drm.h>/<xf86drmMode.h>/<drm_fourcc.h>` incondicionalmente;
  `reports/phase3_coverage.csv` linha R2-073 / `IMPLEMENTATION_TRACKER.md` R2-073
  ("não ativado (promoção condicionada a A/B físico)"); `reports/CPU_ARM64_REPORT.md:294-337`
  (recomenda default experimental, D5, sem alegação de ganho); `Makefile.native` diff de
  `b3a5048` e `91594e7`.
- **Evidência:** (a) `-mtune` altera codegen de **todos** GAME/HOST objs por default,
  inclusive dos builds rotulados Reference; o relatório CPU classifica a mudança como D5
  (scheduling/codegen) e diz que promoção de performance exige A/B pareado no aparelho;
  o tracker/coverage ainda registra R2-073 como não ativado, contradizendo o Makefile.
  (b) `HOST_FLAGS` compila `p3_kms.c` em toda build e depende de headers em
  `../sdk/libdrm` fora do repositório; em checkout/workspace sem o SDK nesse layout
  relativo a build falha, apesar do relatório de build reproduzível. `kms_check.sh` define
  `-DRGDS_P3_KMS_USE_LIBDRM_HEADERS`, mas `p3_kms.c` não usa esse macro; os includes são
  obrigatórios.
- **Contraexemplo/raciocínio:** um build limpo do repo fora de
  `/home/luiz/dev/oot-rgds-phase3/repo` (por exemplo, CI em `/tmp`) não encontra
  `../sdk/libdrm` e falha em `p3_kms.c`; um A/B baseline vs experimental usa o mesmo
  `TUNE` por default, misturando efeito de tuning com efeitos de fase. O próprio relatório
  CPU foi escrito antes da integração e não foi atualizado.
- **Correção exigida:** decidir e documentar `TUNE` (se mantido experimental, condicionar a
  perfil/branch e atualizar coverage R2-073; ou manter default baseline `-march=armv8-a -O2`
  e passar `TUNE` só no build experimental); tornar `-DRGDS_P3_KMS=1` opcional (ex.:
  `RGDS_P3_KMS ?= 0` ou variável de perfil) e vendorizar/parametrizar `PHASE3_LIBDRM_INC`
  com fallback claro/skip quando headers ausentes; remover macro morto do `kms_check.sh` ou
  usá-lo.
- **Teste exigido:** build host/smoke sem SDK em path relativo; comparação de `native-host-flags`
  esperada pelo contrato; atualizar `check_phase3_coverage` (R2-073) e documentar rollback
  `TUNE=`; verificar que build Reference não herda tuning experimental se essa for a
  política.
- **Veredito:** **condicionar** flags/build; não é regressão de pixels no default SDL, mas é
  alegação/portabilidade de build e gate desalinhado.

### R1-12 — Baixo — Rollback de `rgds_targets_open_scanout_upper` deixa entradas parciais em falha de `GenFramebuffers`

- **Arquivos/linhas:** `port/rgds_render_targets.c:137-144` (falha de `GenFramebuffers` em
  iteração `i>0` apaga FBOs anteriores e o depth, mas não faz `memset(t->scanout_upper,0)`
  e não zera os campos já preenchidos em `t->scanout_upper[0..i-1]`); comparar com
  `:148-153` (ramo FBO incompleto faz `memset`) e `:173-176,180-184` (lower também zera).
  Comentário `:118` promete "A failed transaction never publishes partial slots".
- **Evidência:** embora `scanout_upper_count` continue 0 (então
  `rgds_targets_select_scanout_upper`/`bind_scanout_fbo` rejeitam slots), o array
  `t->scanout_upper` fica com `fbo`/`color`/`depth` apontando para nomes já deletados;
  qualquer futura inspeção/teste de rollback ou reuso que olhe os campos antes de
  `mem`set pode ver estado inconsistente. É uma falha de invariante de transação, não um
  pixel errado hoje.
- **Correção exigida:** `memset(t->scanout_upper,0,sizeof t->scanout_upper)` e
  `t->scanout_depth=0; t->scanout_selected=NULL;` antes de retornar no ramo de falha de
  `GenFramebuffers` (como no ramo incompleto); talvez helper de abortar transação.
- **Teste exigido:** `tests/p3_present_scanout_fixture.c` com `fail_gen` na segunda chamada
  de `GenFramebuffers`, verificando `scanout_upper_count==0` **e** todos os campos zero e
  `generated==deleted`.
- **Veredito:** **condicionar** (baixo; correção trivial).

### R1-13 — Baixo/Condicionar — FID-05: prova exaustiva interna da fórmula, mas decisão de oráculo continua sem pin externo e tracker contradiz

- **Arquivos/linhas:** `port/rgds_texture_key.h:72-83` (decode CI por replicação);
  `tests/phase3_fid05_ci_decode_fixture.c:17-44` e
  `tests/phase3_fid05_fixture.py:27-67` (enumera 0..31/65536 códigos; checa strings em
  `donor/port/src/gfx/gfx_pc.c` e `tests/donor_renderer_fixture.c:1525`);
  `reports/FIDELITY_REPORT.md:44-68` (admite que main usava floor/decodificação divergente,
  que não houve mudança de runtime e que pin externo/licença é recomendável);
  `reports/FID16_STATUS.md:92-93,109-110` (diz que fórmula/commit não alterados);
  `IMPLEMENTATION_TRACKER.md` FID-05/R2-007/EQ-03 ainda `BLOCKED_EXTERNAL`/`PENDENTE` e
  `reports/phase3_coverage.csv` FID-05 `BLOCKED_EXTERNAL`.
- **Evidência:** o teste exaustivo prova que `rgds_texture_decode_ci` implementa
  `(v<<3)|(v>>2)` e IA16 high/low bytes; não prova que essa seja a expansão do hardware
  N64/RDP nem resolve a divergência com `main` (a própria decisão diz que não alterou o
  decode de runtime). O oráculo do teste é a mesma fórmula escolhida; não há comparação
  contra implementação externa independente (Miyoo/ParaLLEl/ares) nem pin de licença. O
  relatório diz "PASS FID-05 ... collision oracle parity", mas o tracker ainda declara
  FID-05 bloqueado/pendente e o `donor_renderer_fixture.c` alterado passou a usar a mesma
  replicação, eliminando a independência entre oráculo e produção.
- **Contraexemplo/raciocínio:** se o RDP real expandisse 5 bits com outro arredondamento
  (por exemplo floor vs round em algum nível), todos os testes internos continuariam
  verdes; uma cena com HUD/fontes/cartas CI4/CI8 em aparelho poderia divergir 1 LSB. O
  contrato `FIDELITY_CONTRACT.md:170-180,471-473` exige oráculo único/pin antes de declarar
  fidelidade CI; a decisão atual é uma escolha de engenharia condicionada, não D1+D2 contra
  o N64.
- **Correção/condição exigida:** registrar explicitamente status `condicionado` (não
  "resolvido"); obter pin/oráculo externo com licença ou aprovação formal de waiver;
  atualizar tracker/coverage; manter o teste exaustivo de implementação, mas rotulá-lo
  "consistência interna" e não "fidelidade visual comprovada".
- **Veredito:** **condicionar**; aprovo o teste como C3/D1 da fórmula implementada, não a
  declaração de fidelidade FID-05.

### R1-14 — Baixo/Condicionar — FID-16 E/F: correção local determinística, mas FID-16 permanece aberto e o teste não exercita os caminhos reais

- **Arquivos/linhas:** `donor/include/fid16_safety.h:1-38`; `donor/src/buffers/zbuffer.c:8-15`;
  `donor/src/code/z_kankyo.c:273-279,310-322,1676-1684`; `donor/src/code/z_lights.c:357-366`;
  `donor/src/code/z_play.c:707-711,1594,1739-1750`; `port/abi/buffers.h:8-13`;
  `native-base.diff` (Hunks FID-16); `tests/phase3_fid16_fixture.py:30-136`;
  `reports/FID16_STATUS.md:65-102`; `reports/FIDELITY_REPORT.md:7-43`;
  `IMPLEMENTATION_TRACKER.md` FID-16/R2-006/OP-09 ainda `NEEDS_HARDWARE`/`PENDENTE`.
- **Evidência:** a separação de `gPauseBgFrameBuffer` (153.600 B, 64 B alinhado) e o clamp
  `rgds_fid16_read_zbuf` preservam coordenadas válidas (`0..319/0..239`) e a fórmula N64;
  o fixture compila `zbuffer.c` real + helper e testa disjunção, escrita 5551, leitura
  exata/clamp OOB. Contudo: (a) o próprio relatório mantém em aberto glows/lens flare reais
  (`gZBuffer` nativo continua zero porque o renderer não escreve depth; `gSunDL` 4-bit do
  build privado não está offline; sem paridade física) — FID-16 não está resolvido segundo
  os critérios de aceitação do contrato; (b) o fixture não compila `z_play/z_kankyo/z_lights`;
  verifica atribuições por regex; um erro de compilação/link nessas TUs não seria pego;
  (c) o tracker/coverage ainda dizem "não ativado" / "E/F não implementados", embora o
  donor patch integrado já os aplique. A mudança E altera a semântica histórica do alias
  N64 (necessária para evitar poison) e deve ficar registrada como contractdelta/waiver se
  o N64 baseline for o oráculo; o relatório já discute, mas o tracker não.
- **Correção/condição exigida:** manter E/F (sem bug encontrado no código do donor), mas
  classificar FID-16 como parcial/C6; compilar as TUs donor reais no fixture/build; resolver
  `gSunDL` no build privado e a fonte de depth (C ou waiver formal) antes de qualquer
  alegação de glows/sol fiéis; atualizar tracker/coverage e remover hashes de commit da
  branch local que não existem no histórico integrado (o relatório cita `0901993`/`9aa1f39`;
  no integrado são `bfe761e`/`553f8c6`).
- **Veredito:** **condicionar** (aprovar E/F como correção determinística offline; rejeitar
  qualquer declaração de FID-16 concluído).

### R1-15 — Baixo — Metadados diagnósticos e captura KMS não correspondem ao backend/alpha/orientação reais

- **Arquivos/linhas:** `port/banana_main.c:125-130` (`rgds_p3_diag_set_backend` usa
  `RGDS_P3_BACKEND`/`SDL_VIDEODRIVER`, não `rgds_display_backend()`/
  `rgds_display_backend_reason()`); `port/platform_display.c:489-507` e
  `port/gfx_rgds_gles.c:1123-1141` (captura KMS lê FBOs dos slots e retorna RGBA);
  `reports/DIAGNOSTICS_REPORT.md:40-43,72-74` (promete requested/effective backend e
  `physical_flip_source:"unavailable"`); `reports/DIRECT_SCANOUT_IMPLEMENTATION.md:135-155,293-300`
  e `reports/INDEPENDENT_LOWER_SCREEN.md:14-31` (C6 de captura byte-a-byte e alpha XRGB).
- **Evidência:** (a) com KMS ativo, `banana_main.c` registra
  `requested=sdl-handheld` (sem `RGDS_P3_BACKEND`) e `effective=SDL_VIDEODRIVER=offscreen`,
  não `kms`/`kms active`; a configuração diagnóstica fica incorreta para A/B KMS. (b) A
  captura KMS padrão é feita sobre FBOs de slots com formato de scanout XRGB8888 (alpha
  descartado → glReadPixels retorna alpha 255), enquanto a captura SDL lê o framebuffer
  default RGBA; além disso lê o FBO antes da rotação de plano (`REFLECT_Y`), então uma
  comparação byte-a-byte RGBA/orientação com SDL não é possível por design no default.
  O relatório marca a comparação como C6, mas a promessa de "mesmo layout empilhado" deve
  ser qualificada a RGB/layout e orientação sem rotação, ou usar snapshot RGBA8 dedicado.
- **Correção exigida:** diagnosticar backend real via `rgds_display_backend()`/
  `backend_reason`/geometria real e registrar fallback; na captura KMS, documentar/emitir
  alpha e orientação de forma explícita (ou capturar de alvo RGBA8/snapshot antes de
  clear/rotação) e adicionar teste que compare RGB/layout com SDL e alfa conhecido.
- **Teste exigido:** fixture de `banana_main`/diag com mock KMS verificando backend
  efetivo; teste de captura KMS XRGB vs SDL verificando RGB e a política de alpha, e
  `REFLECT_Y` documentado/testado.
- **Veredito:** **condicionar** (baixo; telemetria/captura de debug, não altera pixels do
  jogo; relevante para auditoria e A/B físico).

---

## Itens verificados sem achado bloqueante

- **Rejeição de RGBA8UI/bilinear/mediump/BLEND-03:** grep no diff de `port/` e no
  `rgds_shader_source.c` não mostra ativação de `usampler2D`/`GL_RGBA8UI`, `GL_LINEAR`,
  bilinear/bicubic/VOP2, `mediump`/FP16 ou `BLEND-03`. `SHADER_OPTIMIZATION_REPORT.md:39-42`
  e `FIDELITY_CONTRACT.md:160-180` concordam em manter rejeitados/não-default. **Aprovar.**
- **Shaders exact point/final (implementação):** `sample_n64_byte` point exact só remove o
  clamp `[0,1]` em `byte_tex` + sampler declarado; os uploads de material são `GL_RGBA8`
  normalizados e os samplers de tile `GL_NEAREST`/LOD 0 (`port/rgds_texture_resources.c:41-50`,
  `port/rgds_texture_resources.h`); para `fetch ∈ [0,1]`, `floor(fetch*255+0.5)` é
  idêntico ao clamp. `cc9_final_byte_safe` exige as duas lanes em `[0,255]`, e
  `cc9_fast_cycles` mantém clamp quando a prova falha; fallback/legado/CC8 intactos.
  **Ressalva de teste:** `tests/shader_exact_fixture.c:178-225` usa o próprio
  `cc9_final_byte_safe` como oráculo para 2.048 chaves (não uma enumeração independente de
  valores combinados); o teste GL cobre 6 pares de casos em llvmpipe e 16×16 NEAREST, não
  Mali. A premissa é válida para o estado atual; deve permanecer condicionada a D5/D6/D7
  (ver R1-07). **Aprovar a transformação condicionada** ao perfil não-promovido.
- **Textura constante (implementação):** `constant_rgba8` compara todos os 4 bytes de todos
  os texels; flag recomputada em todo upload (incluindo `TexSubImage2D`/pinned) e não
  publicada em falha; `rgds_texture_constant_filter_bypass` só age em CC9 byte com filtro
  ativo e TEX0/TEX1 declarado; legado normalizado excluído. O problema é o **flag/mapeamento
  de perfil** (R1-06), não a prova de invariância do filtro. **Aprovar condicionado** a
  corrigir o mapeamento e manter como opt-in não-default.
- **Render targets/DEC aliases/lazy canonical/depth discard (ordem/semântica):**
  `rgds_targets_select_decal` mantém slot canonical/preview/upper e adiciona slots 5..7
  para scanout com alias color-only e depth compartilhado; `rgds_targets_close_aliases_upper`
  apaga aliases antes dos FBOs/color; `rgds_gles_draw_recorded` preserva lazy canonical
  (`pose==3`, `canonical_pending`, `ensure_canonical`), `discard_upper_depth` só invalida
  depth e `hidden` preserva `held_top`. Não encontrei reordenação de draws/clears/DEC nem
  cópia de depth. A falha de rollback R1-12 é baixa; a interação KMS `present_top` é R1-03.
  **Aprovar com ressalva** (corrigir R1-12; continuar tratando DEC FID-03/depth D24 como
  baseline já conhecido).
- **Pass census / ActiveTexture:** `p3_pass_census` só incrementa contadores em CPU;
  hooks fracos não fazem chamadas GL nem alteram shaders/ordem/clears; `ActiveTexture`
  dedup no compositor instala `GL_TEXTURE0` uma vez no escopo e `bind_active0` só faz
  `BindTexture`; o overlay chama `ActiveTexture(GL_TEXTURE0)` idempotente. O relatório D3
  está correto em não reivindicar FPS. **Aprovar.**
- **Diagnostics/telemetry padrão:** `RGDS_P3_DIAG` é opt-in; `rgds_p3_diag_start` sem env
  não cria arquivos; `RGDS_P3_TELEMETRY=0` só suprime scans/logs e não altera
  `SDL_QueueAudio`, underrun/drop counters ou simulação; `pump_due_audio` mantém ordem.
  `runtime_telemetry` default 1 preserva logs baseline; o censo só loga quando ligado.
  **Aprovar no efeito sobre pixel/áudio/estado**, com a ressalva de metadados R1-15.
- **Settings default NATIVE 1024/60:** `rgds_settings_defaults` só altera o default quando
  `RGDS_P3_PROFILE`/`RGDS_P3_NATIVE_DEFAULT=1`; `rgds_settings_store_load` inicializa
  defaults e sobrescreve com linhas do arquivo; `rgds_settings_load` não reescreve opções;
  fixtures `p3_profiles_settings_fixture.py` cobrem 1024/60, preservação de opções legadas,
  máscaras Plus/Original. **Aprovar** o default e a preservação de `options.txt` (a
  inconsistência de flags/perfil é R1-06/R1-07).
- **FID-05 decoder algebraico / FID-16 E/F local:** ver R1-13/R1-14; a fórmula e a
  separação de buffers estão corretas no escopo host, mas o status de fidelidade global é
  condicionado.

---

## Itens que impedem promoção/pacote

1. **KMS/tela inferior/menu/dim (bloqueante):** corrigir R1-01 (dirty), R1-02 (epoch),
   R1-03 (snapshot/present_top/feedback/recovery), R1-04 (overlay/programa) e R1-05
   (conectores distintos); adicionar fixtures de integração que exercitem o código real de
   `gfx_rgds_gles`/`platform_display`/`p3_kms`, não só mocks que reproduzem o bug. Sem isso
   `direct_kms`/lower independente não podem ser oferecidos no pacote; o backend SDL default
   pode permanecer, mas o relatório de KMS deve ser corrigido/rebaixado para "não promovível".
2. **Flags/perfis de shader/textura (alto):** separar `RGDS_P3_TEXTURE_CONST` de
   `RGDS_P3_SHADER_EXACT` (R1-06) e **não** habilitar `RGDS_P3_SHADER_EXACT=1` no perfil
   `optimized/recommended` (nem chamar de Reference) enquanto não houver campanha
   D5/D6/D7/D2 física em Panfrost/Mali; manter como perfil experimental explícito (R1-07).
   Atualizar `rgds_settings_effective`, launchers, `profile_table.py`, relatórios e
   `PHASE3_README`.
3. **Gate de testes/build (médio/alto para pacote):** corrigir R1-08 (`make test` em clone
   sem donor), R1-09 (`consume` SDL), R1-10 (fallback sem `RGDS_P3_KMS`) e R1-11
   (`TUNE`/`-DRGDS_P3_KMS`/libdrm include e tracker R2-073). Atualizar tracker/coverage
   (`FID-05`, `FID-16`, `R2-041`, `R2-035/036`, profiles) para refletir integração/condições;
   hoje `reports/phase3_coverage.*` ainda marca vários itens como não ativados/pendentes,
   contrariando os relatórios de equipe.
4. **Fidelidade FID-16/FID-05 (condição de produto):** não declarar FID-16 resolvido nem
   "fidelidade completa" enquanto glows/lens flare/sol reais estiverem C6/sem depth (C ou
   waiver formal) e `gSunDL` 4-bit do build privado não for verificado (R1-14); não declarar
   FID-05 como oráculo fechado sem pin/licença externa e decisão de `main` vs experimental
   (R1-13). O pacote `reference-baseline` usado nos testes de empacotamento não contém o
   runtime Phase 3 final; o relatório já diz isso, mas o parecer de promoção deve manter
   `physical_test=false`/`public_release_approved=false`.
5. **Riscos baixos a corrigir junto do pacote:** R1-12 (rollback), R1-15 (diagnóstico/captura
   KMS); documentar limitações de captura XRGB/rotação e recompor o relatório de KMS para
   não afirmar "snapshot pinado"/"repinta das texturas persistentes"/"dirty não descartado"
   como fatos verificados.

---

## Parecer por pergunta do pedido

- **FID-16 E/F/FID-05:** E/F corretos localmente (C3/D1 host para buffer/helper), mas FID-16
  continua incompleto/C6 (glows/lens flare/sol) e FID-05 é escolha de fórmula sem pin
  externo; ambos **condicionados**, não promoção de fidelidade comprovada.
- **Shader point/final clamp e textura constante:** transformações matemáticas
  condicionalmente aceitáveis (D1/D2 host limitados); **rejeitar** o mapeamento de flags
  atual e a ativação do perfil recomendado; RGBA8UI/bilinear/mediump/BLEND-03 corretamente
  rejeitados/não ativados.
- **Render targets/DEC aliases/lazy canonical/depth discard:** sem regressão de ordem/semântica
  encontrada; corrigir rollback R1-12 e o snapshot KMS R1-03.
- **KMS scanout direto XRGB/ARGB/alpha/orientação/captura/filtros/dim/overlay:** implementação
  estrutural boa, mas **rejeitar** como entregue devido a R1-01..05; todos os itens de
  pixel/alpha/orientação/sync continuam C6 como os próprios relatórios dizem, porém os bugs
  de estado/dirty/epoch/overlay são C2/C3 e devem ser corrigidos antes.
- **Lower independente dirty/nearest/snapshot/pose congelada:** `nearest` e mapeamento
  (`GL_NEAREST`, `flip_y`, viewport 1024×768) estão de acordo com o compositor SDL; dirty e
  snapshot/pose congelada **falham** (R1-01/R1-03), condicionar.
- **Profiles/settings default:** default NATIVE 1024/60 e preservação de options OK;
  profiles/flags de shader e recommended não OK (R1-06/R1-07); corrigir docs/tracker.
- **Diagnostics/telemetry:** default off e flag de telemetria não alteram pixel/áudio/estado;
  metadados de backend KMS e captura têm imprecisões baixas (R1-15).
- **Makefile flags:** TUNE/KMS/libdrm default e tracker desalinhados (R1-11); `make test`
  dependente de donor (R1-08).

**Parecer final:** o branch não está pronto para promoção de pacote com alegação de
fidelidade/kms/shader otimizado. Aprova-se o estado default SDL/legado e as transformações
matemáticas condicionadas (shader exact, textura constante, E/F), mas **rejeitam-se** como
entregues o caminho KMS/lower e a promoção do perfil recomendado com shader exact, e
**condicionam-se** FID-05/FID-16, flags de perfil, testes/build e itens baixos listados.
