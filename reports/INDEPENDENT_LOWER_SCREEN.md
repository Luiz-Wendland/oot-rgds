# INDEPENDENT_LOWER_SCREEN — implementação da tela inferior independente

Data: 2026-12-25. Fase III, worktree `work/wt-kms` (branch `p3/kms`, base
`187bb92`). Escopo: tela inferior (CRTC/plano/BO/FBO próprios) com
atualização dirty/event-driven, preservando UI 320×240, menus, touch e
lifecycle, com fallback SDL. **Sem execução no aparelho, sem SSH, sem medição
física.** Evidência offline: C2 (código), C3 (fixtures host e compilação
AArch64), C5/C6 (hipóteses de hardware).

## 1. O que foi implementado

### 1.1 Objetos persistentes

- Dois BOs GBM 1024×768 com formato comum `XRGB8888` (ou `ARGB8888` quando
  suportado/`RGDS_KMS_FORMAT=argb8888`) e modifier LINEAR explícito, criados
  no pool `P3Kms.lower[2]` e validados (`stride >= w*4`, alinhamento, offset 0,
  `modifier == DRM_FORMAT_MOD_LINEAR`, `AddFB2WithModifiers` com fallback
  `AddFB2`).
- Dois FBOs persistentes color-only em `RgdsRenderTargets.scanout_lower[2]`
  (`rgds_targets_open_scanout_lower`), com `EGLImage`/textura importada do BO
  correspondente (`glEGLImageTargetTexture2DOES`, `GL_NEAREST`, clamp). Sem
  depth/blend; nunca recriados por frame.
- A fonte semântica continua sendo o canvas CPU 320×240 e a textura
  `compositor.bottom` com upload dirty por linhas (`rgds_compositor_bottom`),
  inalterados; canônico 320×240+D24, preview, `bottom_shadow`, capturas de
  pausa e depth ficam independentes.
- O desenho usa o mesmo `compose_plain`/mapeamento do compositor:
  `rgds_compositor_lower_to_fbo` liga o FBO do slot, invalida a cor anterior
  (overwrite total), desliga depth/scissor/blend/polygon-offset, viewport
  `0,0,1024,768`, `glBindSampler(0,0)`, textura `bottom`, `flip_y=1` e um único
  `DrawArrays(GL_TRIANGLES,0,3)`. Ou seja, upscale nearest 3,2× idêntico ao
  compose SDL (C2/C5; paridade de pixel física é C6).

### 1.2 Gatilho dirty/event-driven (sem 10 Hz fixo)

- A UI continua sendo desenhada no tick lógico (~20 Hz) e
  `rgds_ui_draw` devolve `changed`. Só quando `changed` é verdadeiro
  `rgds_gles_bottom` faz upload e `banana_platform.c` chama
  `rgds_display_present_lower(&display,0)`.
- `rgds_display_present_lower(d, force)`:
  - backend SDL: no-op (o compose SDL continua desenhando o lower na próxima
    pose/swap, preservando o caminho default);
  - backend KMS: se `!force && !d->kms_lower_dirty`, não faz nada; caso
    contrário chama `p3_kms_present_lower(kms, now)`.
- `p3_kms_present_lower`:
  1. faz poll/reap de eventos de flip;
  2. adquire um slot inferior livre (`p3_present_acquire_lower`), nunca o slot
     `shown` nem o `queued`; se o pool de 2 BOs estiver ocupado, espera eventos
     de flip do CRTC inferior por até 30 ms (poll no fd DRM);
  3. desenha nearest no FBO do slot (`rgds_gles_draw_lower_scanout`);
  4. cria fence nativo/`glFinish` (`make_fence_fd`, painel inferior);
  5. submete atomic **somente do CRTC inferior** com
     `DRM_MODE_ATOMIC_NONBLOCK|DRM_MODE_PAGE_FLIP_EVENT`, sem `ALLOW_MODESET`,
     sem `ACTIVE/MODE_ID`, `SRC/CRTC` 1:1 1024×768, rotação escolhida,
     `alpha=0xffff` quando existe, `IN_FENCE_FD` quando exposto;
  6. fecha o fd do fence após o commit; em rejeição (`EBUSY/EINVAL/etc`) libera
     o slot novo, mantém o BO mostrado e registra o motivo;
  7. retorna 1 somente quando o flip foi submetido; caso contrário retorna 0.
- Em busy/timeout/rejeição, `rgds_display_present_lower` mantém
  `d->kms_lower_dirty=1`; o dirty **não é descartado** e é tentado de novo nos
  próximos `rgds_display_present_lower(...,0)` (tick lógico/menu, consume de
  pose composta/direta) e por `force` em restore/probe/reset.
- Sem mudança de UI: nenhum draw GL, nenhuma escrita no BO inferior, nenhum
  upload `TexSubImage2D` e nenhum flip do CRTC inferior; o painel continua
  varrendo o último BO mostrado a 60 Hz (scanout contínuo inevitável).
- A frequência de conteúdo dinâmico não é limitada pelo backend: se a UI
  mudar em todo tick, há um update/flip por tick; se um dia a UI animar por
  pose, o mesmo caminho aceita dirty por evento (o limite atual é o próprio
  `rgds_ui_draw`/20 Hz lógico do jogo, preservado).

### 1.3 Pools, retirada e ciclo de vida

- Pool inferior de 2 slots com estados `FREE/DRAWING/QUEUED/SHOWN/RETIRING`
  em `p3_present.c`. Após um flip do CRTC inferior, o slot antigo vira
  `RETIRING` e só volta a `FREE` no `reap` seguinte; um flip pendente nunca
  tem seu slot reutilizado; um evento de sequência errada/atrasado não libera
  BO mostrado nem pendente.
- `p3_present_suspend`/`resume_*` limpam pendências e exigem re-render;
  `p3_kms_suspend` para o backend e `p3_kms_resume` revalida master/blobs/
  modo/planos, roda TEST_ONLY das rotações, reativa e limpa os BOs;
  `rgds_platform_restore_after_resume` força
  `rgds_gles_bottom` + `rgds_display_present_lower(force=1)` e, se
  `present_now`, recompõe o upper via `rgds_display_present_menu(force=1)`.
  `PortRgds_ResetGameUI` também força o lower.
- No teardown KMS, os planos são desabilitados/rotação resetada, o GL/EGL é
  encerrado, FBOs/texturas/EGLImages/BOs/FBs/blobs são liberados, master é
  solto e o fd DRM é fechado; o cleanup é idempotente e o fallback SDL só
  ocorre antes da ativação.

### 1.4 Receita/coordenação com a superior e gate temporal

- Superior direta e inferior independente usam commits separados por CRTC.
  Em gameplay padrão, a pose da superior não referencia nem espera o BO/FBO
  inferior; o lower só submete flip quando há dirty. A ordem no tick é:
  upload/flip do lower quando a UI mudou, depois os draws/commits das poses
  superiores.
- Quando lower e superior mudam no mesmo instante (abrir menu/exit/transição),
  o código atual submete o flip inferior no tick de UI e a composição/flip
  superior em `rgds_display_present_menu` (não usa um único request atômico
  par). Os timestamps de evento por CRTC são registrados em
  `p3_present_flip_event` (`last_flip_ns[2]`, `last_skew_ns`,
  `max_abs_skew_ns`, `skew_samples`) e `p3_present_skew_within(limit_ns)` é o
  gate offline para verificar `flip_top−flip_bottom`; não há promessa de
  sincronia de meio frame (VPs podem estar defasados 6–8 ms sem o patch de
  kernel; fase real é C6).
- Snapshot de dim/pose congelada: no caminho composto KMS (menu/dim/filtro),
  o compositor lê `present_top`. No gameplay direto, `present_top` é a textura
  EGLImage do slot superior mostrado (última pose apresentada), portanto o dim
  é composto a partir da última pose apresentada congelada enquanto pausado,
  sem novo render da cena. `p3_present_note_dim` registra o slot de snapshot
  (`dim_snapshot_slot`) e o fixture testa que um flip novo durante dim não
  altera o snapshot pinado. A paridade pixel desse dim e o comportamento com
  poses enfileiradas continuam C6.
- Composição do upper no menu é orientada por epoch
  (`rgds_gles_presentation_epoch` = mudanças de filtro/menu + estado do
  overlay) e `force`: mudanças só de UI inferior não recompõem/reflipam a
  superior a cada tick; abrir/fechar menu, mudar filtro ou overlay força uma
  recomposição.

### 1.5 Input/touch e lifecycle

- Com KMS ativo, `rgds_display_prepare_handheld` **não** define
  `SDL_BANANA_PANELS=stack` (evita dois donos DRM). O backend abre evdev
  próprio da tela inferior em `p3_kms_touch_open`:
  - varre `/dev/input/event*`, aceita touchscreen MT (`ABS_MT_POSITION_X/Y`)
    ou single-touch (`ABS_X/Y`) e rejeita o dispositivo superior via
    `rgds_evdev_touch_source(fd)` (mesma regra I2C3/fe5e0000 do port);
  - lê protocolo MT B (`ABS_MT_SLOT`, `ABS_MT_TRACKING_ID`,
    `ABS_MT_POSITION_X/Y`, `SYN_REPORT`) e fallback single-touch (`BTN_TOUCH`);
  - normaliza eixos (`p3_kms_touch_axis_scale`), enfileira down/move/up por
    contato estável, sintetiza ups na desconexão e faz rescan periódico se
    nenhum device existir;
  - se nenhum touchscreen inferior for encontrado e `RGDS_KMS_INPUT` não for
    `none`, a abertura KMS falha fechada e cai em SDL (para não perder o
    touch); `RGDS_KMS_INPUT=none` só deve ser usado com input externo.
- `rgds_display_poll_touch` converte (x,y) normalizados do painel inferior
  para o espaço virtual empilhado `(x, 0.5+0.5*y)` com
  `p3_touch_lower_to_stacked`; `banana_platform.c` (`poll_kms_touch_events`)
  entrega os eventos ao mesmo `rgds_ui_finger`/`rgds_touch_stacked`/menus,
  sem mudar hit-test de SETTINGS/exit, mapa/zoom, feedback de toque ou
  persistência. A rejeição da superior e os 4 cantos continuam a validar C6.
- F2/Home/Back já usa evdev próprio (`platform_evdev.c`) e continua
  independente. Gamepad/controles via SDL sem `SDL_BANANA_PANELS` é a
  principal ressalva C6 de input (ver §3).

## 2. Testes/verificações offline executados

- `bash tools/phase3/kms_check.sh` — **PASS**:
  - `tests/p3_present_fixture.c`: pool inferior de 2 (não adquire enquanto
    `shown+queued`, após flip libera o slot antigo, dirty não é descartado),
    timeout mantém slot/pending, suspend/resume, recover dropped/refused,
    teardown idempotente, skew `flip_top−flip_bottom` e snapshot de dim.
  - `tests/p3_present_scanout_fixture.c`: FBO inferior color-only sem depth,
    abertura transacional/rollback, fechamento antes de liberar storage,
    `rgds_compositor_lower_to_fbo` com shader plain, textura `bottom`,
    `flip_y=1`, viewport 1024×768, invalidação de cor e um único triângulo;
    `upper_to_fbo` com shader de efeitos e overlay quando ativo.
  - `tests/p3_kms_display_fixture.c`: dirty retido em rejeição e retry,
    force/no-op, lower independente do pending upper, menu por epoch/overlay,
    suspend/resume, touch mapeado para `y=0.75` no espaço empilhado e
    fallback SDL antes da ativação.
  - `tests/p3_kms_fixture.c`: varredura de `card*` sem `card0` fixo,
    validação de BO LINEAR, escala de eixo de touch.
- Compilação AArch64 (`aarch64-buildroot-linux-gnu-gcc`, `-Wall -Wextra
  -Werror -O2 -DRGDS_P3_KMS` + includes `sdk/libdrm` e `sdk/SDL2/include`):
  `p3_present.c`, `p3_kms.c`, `platform_display.c`, `banana_platform.c`,
  `rgds_render_targets.c`, `rgds_compositor.c` e `gfx_rgds_gles.c` compilam
  sem erros/warnings; `p3_kms.arm.o` não tem dependências diretas de
  libdrm/libgbm/libEGL.
- `make test` baseline: **RC=0** (fixtures SDL/GLES/phase3 existentes
  verdes). O caminho SDL default não muda.

## 3. Limitações e itens C6 específicos do lower

- **C6 EGLImage/FBO linear:** importar BO LINEAR do Panfrost em FBO color-only
  e desenhar nearest 320→1024 tem paridade byte-exata com o compose SDL no
  aparelho (H-N2); validar HUD, mapa, menu, exit, zoom e feedback.
- **C6 pool/timing:** 2 BOs inferiores + flip a 20 Hz nunca bloqueiam nem
  perdem update com fence nativo (H-N1); medir tempo de flip inferior,
  `EBUSY`/timeout e stalls sob carga; o timeout de 30 ms no acquire e 100 ms
  de flip são defaults configuráveis/observados, não medições.
- **C6 fence:** `IN_FENCE_FD` nativo ou fallback `glFinish` garantem BO
  completo antes do scanout; A/B físico e tearing/frame parcial sob carga.
- **C6 skew/gate:** `flip_top−flip_bottom` real, fase dos VPs sem patch de
  kernel e se commits independentes em menu/transição são aceitáveis; não há
  promessa de alinhamento exato. O gate é apenas registro/consulta offline.
- **C6 dim/snapshot:** dim 0.55 composto da última textura superior
  apresentada congela a pose sem recompor cena; comparar pixel contra compose
  SDL em pausa/exit com poses enfileiradas e validar FID-16/pausa/preview.
- **C6 touch/input:** evdev touch próprio no aparelho (ranges/slots/sysfs),
  rejeição da superior, 4 cantos, SETTINGS/exit/mapa; gamepad via SDL sem
  `SDL_BANANA_PANELS` precisa ser validado e pode exigir evdev próprio ou
  patch SDL (`SDL_BANANA_EVDEV`) antes de promover KMS como default.
- **C6 lifecycle:** suspend/resume real, hotplug/CRTC failure, recuperação
  limitada e repaint de ambos os painéis, teardown devolvendo o display ao
  menu sem rotação invertida/vazamento de FD/FB/BO.
- **C6 desempenho:** nenhum ganho de FPS/banda foi medido; a eliminação de
  draw/escrita/flip do lower estático no caminho direto é trabalho estrutural
  (D3) e o modelo de banda da Fase 2 é D4, não previsão. Escrita+flip do
  lower continuam quando a UI muda (até 20 Hz), como exige o contrato.
