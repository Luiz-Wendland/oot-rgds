# DIRECT_SCANOUT_IMPLEMENTATION — backend KMS/DRM opt-in 1024×768 1:1 (RG DS Plus)

Data: 2026-12-25. Atualização pós-revisões adversariais 4/5/6; worktree
`work/wt-kmsfix` (branch `p3/kmsfix`, base `1f1ae81`). Escopo: implementação
de apresentação opt-in KMS/DRM para o RG DS
Plus, mantendo SDL como default e fallback. **Nenhum teste foi executado no
aparelho, por SSH ou com benchmark físico.** Classes de evidência usadas:
C2 (código), C3 (compilação/teste offline), C5 (inferência) e C6 (hipótese
empírica a validar no aparelho). Não há declaração de FPS, banda medida ou
equivalência física de pixel.

## 1. Resumo do que foi implementado

- Novo módulo puro `port/p3_present.{h,c}`: política de backend, estados de
  ciclo de vida (`IDLE/DISCOVERING/ACQUIRED/PREPARING/TESTING/ACTIVE/
  SUSPENDED/RECOVERING/FALLBACK/TORN_DOWN`), pools superior (3 BOs) e inferior
  (2 BOs) com estados `FREE/DRAWING/QUEUED/SHOWN/RETIRING`, retirada somente
  após evento de flip substituto, timeout sem liberar BO possivelmente em
  scanout, falha/fallback com backoff e limite de tentativas, recuperação,
  teardown idempotente, seleção de modo de upper (direto × composto × SDL),
  gate temporal de skew `flip_top−flip_bottom`, snapshot de dim e validação de
  descoberta por candidatos (sem path/IDs fixos).
- Novo módulo de hardware `port/p3_kms.{h,c}`: carrega `libdrm.so.2`,
  `libgbm.so.1` e `libEGL.so.1` em runtime via `SDL_LoadObject`/`SDL_LoadFunction`
  (nenhuma função libdrm/libgbm/libEGL vira `DT_NEEDED`), varre
  `/dev/dri/card*`, valida `UNIVERSAL_PLANES`+`ATOMIC`, adquire master com
  retry curto sem roubar, descobre 2 conectores conectados com modo 1024×768,
  CRTCs distintos e planos PRIMARY com XRGB8888/ARGB8888, cria 3+2 BOs GBM
  LINEAR com validação de stride/modifier/offset e `AddFB2WithModifiers`
  (fallback `AddFB2` só LINEAR), inicializa EGL sobre o GBM device com contexto
  ES3 surfaceless, importa EGLImages (`EGL_NATIVE_PIXMAP_KHR`) e cria FBOs
  (D24 compartilhado nos 3 superiores; inferiores só cor), testa `ROTATE_0` e
  `REFLECT_Y` via `TEST_ONLY|ALLOW_MODESET`, ativa com commit atômico, usa
  fence nativo `EGL_ANDROID_native_fence_sync`/`eglDupNativeFenceFDANDROID` em
  `IN_FENCE_FD` quando exposto (senão `glFinish`, contabilizado), faz flip
  nonblock com `PAGE_FLIP_EVENT`, lê eventos por CRTC (`tv_sec/tv_usec`),
  possui caminho de recovery de timeout (a política de hotplug/commit errors
  continua incompleta; recovery preserva BOs e exige verificação), desabilita planos e reseta
  rotação para `ROTATE_0` no teardown, libera FDs/FBs/BOs/blobs e volta a SDL.
  Inclui leitura evdev própria da tela inferior (MT protocol B/single-touch),
  rejeitando o dispositivo I2C3 superior pelo mesmo critério de
  `rgds_evdev_touch_source`.
- `port/rgds_render_targets.{h,c}`: alvos scanout (`scanout_upper[3]` com D24
  compartilhado, `scanout_lower[2]` sem depth), abertura transacional com
  rollback, aliases DEC color-only também para slots scanout, fechamento
  ordenado antes das texturas de cor externas.
- `port/rgds_compositor.{h,c}`: `rgds_compositor_upper_to_fbo` (mesmo shader
  `compose_plain`/`compose` com filtro/dim e overlay de performance, `flip_y=0`)
  e `rgds_compositor_lower_to_fbo` (nearest `GL_NEAREST`, `flip_y=1`, viewport
  1024×768, sem depth/blend), reutilizando a equação e o mapeamento do
  compositor existente.
- `port/gfx_rgds_gles.{h,c}`: hooks de alvo/apresentação
  (`rgds_gles_open_scanout_upper/lower`, `rgds_gles_select_scanout_upper`,
  `rgds_gles_can_direct_upper`, `rgds_gles_bind_scanout_fbo`,
  `rgds_gles_compose_scanout_upper`, `rgds_gles_draw_lower_scanout`,
  `rgds_gles_debug_capture_kms`, `rgds_gles_presentation_epoch`); o replay de
  poses usa o slot scanout selecionado como `UpperTarget` quando o caminho é
  direto, preservando lazy canonical, DEC alias, depth discard, preview e
  leituras canônicas.
- `port/platform_display.{h,c}`: seleção de backend (`RGDS_DISPLAY_KMS=1`
  opt-in; default SDL), fallback seguro antes da ativação com reinit do vídeo
  SDL + `SDL_BANANA_PANELS=stack`, log de backend solicitado/efetivo/motivo,
  tokens pending para pose direta ou composta, `rgds_display_present_lower`
  dirty/event-driven, `rgds_display_present_menu` com composição de upper
  dirigida a epoch/overlay, `rgds_display_suspend/restore` KMS, captura
  empilhada 1024×1536 a partir dos FBOs dos slots, polling de touch evdev e
  helpers de compatibilidade SDL.
- `port/banana_platform.c`: integração mínima de display/input: `changed` da
  UI chama `rgds_display_present_lower` (inclusive retry de dirty retido),
  menu/exit/probe/resume usam `rgds_display_present_menu`, probe/restore
  forçam lower, suspend chama `rgds_display_suspend`, e fila de touch do KMS é
  injetada no mesmo `rgds_ui_finger` (coordenadas virtuais empilhadas).
- Testes/fixtures host: `tests/p3_present_fixture.c`,
  `tests/p3_present_scanout_fixture.c`, `tests/p3_kms_fixture.c`,
  `tests/p3_kms_display_fixture.c`; script reproduzível
  `tools/phase3/kms_check.sh`.

## 2. Flags e comportamento de backend

- Default: **SDL** (idêntico ao baseline; `RGDS_DISPLAY_KMS` ausente).
- `RGDS_DISPLAY_KMS=1` em handheld: tenta KMS antes de abrir display SDL; em
  caso de sucesso `backend_requested=kms backend_effective=kms`; em falha
  antes de ativação `backend_requested=kms backend_effective=sdl reason=...`
  e SDL é reinicializado com `SDL_BANANA_PANELS=stack`.
- Build sem `-DRGDS_P3_KMS`: `RGDS_DISPLAY_KMS=1` registra que o backend não
  foi compilado e permanece SDL; nada muda no caminho default.
- Capacidades/configuração por ambiente (todas opcionais):
  - `RGDS_KMS_TOP_CONNECTOR=<id|nome>`: escolhe explicitamente o conector
    superior; sem override a ordem determinística é maior `connector_id` como
    topo (sem nome fixo `DSI-1/DSI-2`; validar no aparelho e usar override se
    os painéis saírem trocados).
  - `RGDS_KMS_ROTATION=upright|reflect_y`: preferência após TEST_ONLY das duas
    variantes (default upright se ambas aceitas; `REFLECT_Y` não é tratado como
    obrigatório).
  - `RGDS_KMS_FORMAT=argb8888`: prefere ARGB8888; default XRGB8888 quando
    suportado, com fallback ARGB se só ARGB existir; ARGB é rejeitado quando
    `background_color` do CRTC é diferente de zero.
  - `RGDS_KMS_DRM_DIR` (default `/dev/dri`), `RGDS_KMS_MASTER_RETRY_MS`
    (default 200 ms), `RGDS_KMS_FLIP_TIMEOUT_MS` (default 100 ms),
    `RGDS_KMS_INPUT=none` (desliga o touch evdev próprio e permite ativar sem
    touchscreen encontrado; usar apenas se houver input externo).

## 3. Caminho direto × caminho composto (implementado)

Renderização direta da superior só ocorre quando **todas** as condições valem:
backend KMS ativo/efetivo, preset efetivo 1024×768 preparado/selecionado,
`filter_mode==0`, `menu/dim` inativo e overlay de performance desligado.

Nesse estado:
- `platform_display` adquire um slot superior livre (pool de 3; espera curta
  por eventos de flip se ocupado), chama `rgds_gles_select_scanout_upper(slot)`
  e `rgds_gles_draw_recorded(pose)`;
- o replay escreve direto no FBO do BO LINEAR (D24 compartilhado), preserva
  lazy canonical (`pose==3` ainda adia o canônico até um consumidor real),
  DEC alias color-only, depth discard, preview e logo probe (que forçam o
  passe canônico antes do passe superior);
- `rgds_gles_finish_top` valida erros GL; o token pending guarda o slot;
  `rgds_display_consume` (deadline de apresentação) cria fence nativo (ou
  `glFinish`), submete atomic nonblock só do CRTC superior com `IN_FENCE_FD`
  quando disponível, fecha o fd e registra o flip;
- o passe `rgds_gles_compose` da superior **não é chamado**.

Fora desse estado (filtro, dim/menu, overlay, presets 320×480/640×480 ou
qualquer não nativo), o caminho **composto compatível KMS** é usado:
- a cena continua sendo renderizada no alvo RGBA8 do preset (como no SDL), e
  o compositor desenha a superior no FBO do BO superior com o mesmo shader de
  efeitos (`filter_mode`, `dim=0.55`, overlay de performance) e depois a
  inferior é desenhada no FBO do BO inferior com nearest;
- para 320/480/640 o upscale da superior continua sendo feito no GL com
  nearest (o escalador VOP2 não é usado; os planos são sempre 1:1 com
  `SRC_W/H = 1024/768` e `CRTC_W/H = 1024/768`).
- Como o caminho composto mantém o alvo RGBA8 e o FBO do BO, filtro/dim/
  menu/overlay preservam a equação do compositor atual; a validação de pixel
  física e do BO EGLImage continua C6.

Detalhes de fidelidade/alpha:
- O formato preferido é `XRGB8888`, que descarta o canal alpha do alvo
  superior no BO de scanout; a saída RGB do display deve corresponder à
  composição atual (C2/C5), mas **não** se promete equivalência de alpha do
  upper como output intermediário/ABI. `RGDS_KMS_FORMAT=argb8888` preserva
  alpha quando suportado e `background_color==0`; TEST_ONLY ainda pode
  rejeitar e cair em fallback.
- `ROTATE_0` e `REFLECT_Y` são ambos testados via TEST_ONLY; a escolha é
  registrada e resetada para `ROTATE_0` no teardown. A orientação visual
  correta contra cartão/captura SDL é C6.
- `IN_FENCE_FD` é usado quando a extensão nativa e a propriedade existem; se
  não, `glFinish` é chamado antes do commit e o contador
  `glfinish_fallback` é logado. O A/B físico fence × glFinish × baseline e o
  comportamento sob carga são C6.

Captura/canonical:
- `rgds_gles_debug_capture_kms` lê o FBO do slot inferior e o FBO do slot
  superior (bottom-up, inferior primeiro) para o mesmo layout empilhado
  1024×1536 da captura SDL, usando o slot pending quando há pose ainda não
  apresentada. Captura só ocorre sob demanda e usa os slots já desenhados.
- Canonical 320×240+D24, preview 64×112, `capture_top5551`, `Port3ds_GetDepth`
  e `rgds_gles_verify_state` continuam nos alvos canônicos existentes.

## 4. Tela inferior independente (resumo; detalhes no outro relatório)

- Pool próprio de 2 BOs 1024×768 + 2 FBOs color-only persistentes; upscale
  nearest `bottom` 320×240 → 1024×768 via `rgds_compositor_lower_to_fbo`
  (`compose_plain`, `GL_NEAREST`, `flip_y=1`, viewport 1024×768).
- Atualização/flip do CRTC inferior só quando `rgds_ui_draw` retorna
  `changed` (ou restore/probe/reset forçado). Sem mudança: nenhum draw, upload
  ou flip inferior; o painel continua varrendo o último BO mostrado.
- Dirty que chega com flip inferior pendente espera evento de flip (até 30 ms
  no caminho atual); se ainda ocupado/rejeitado, o dirty é **retido** em
  `RgdsDisplay.kms_lower_dirty` e repetido no próximo tick/consume/menu, nunca
  descartado nem escrito no BO mostrado.
- Menu/dim: o caminho composto usa a última textura superior apresentada
  (`present_top`, que no gameplay direto é a textura EGLImage do BO mostrado)
  congelada enquanto a cena pausada; recomposição do upper no menu é dirigida
  por epoch de filtro/menu/overlay e `force`, não por tick de UI. O gate
  temporal `flip_top−flip_bottom` é registrado a partir dos timestamps dos
  eventos por CRTC (`last_skew_ns`, `max_abs_skew_ns`, `skew_samples`,
  `p3_present_skew_within`), sem prometer sincronia exata (VPs defasados sem
  patch de kernel).
- Input: com KMS o SDL não recebe `SDL_BANANA_PANELS`, então o backend abre
  evdev próprio para a tela inferior (rejeitando o dispositivo superior via
  `rgds_evdev_touch_source`). Se nenhum touchscreen inferior for encontrado e
  `RGDS_KMS_INPUT` não for `none`, a ativação KMS falha fechada e volta ao SDL
  para não perder input. Eventos são mapeados de (0..1 no painel inferior) para
  o espaço virtual empilhado `(x, 0.5+0.5y)` por
  `p3_touch_lower_to_stacked` e entregues ao mesmo `rgds_ui_finger`.

## 5. Estados, erros e segurança

- `TEST_ONLY|ALLOW_MODESET` é executado antes de qualquer commit live na
  abertura e no resume; flips live usam
  `DRM_MODE_ATOMIC_NONBLOCK|DRM_MODE_PAGE_FLIP_EVENT` sem `ALLOW_MODESET` e sem
  reenviar `ACTIVE`/`MODE_ID` desnecessariamente.
- Falha de init/TEST_ONLY/EGLImage/FBO/fence/commit antes de ativar: libera
  tudo, registra motivo e retorna fallback SDL (vídeo SDL reinit com
  `SDL_BANANA_PANELS=stack`; KMS já soltou master/fechou fd).
- Depois de ativo: commit rejeitado libera apenas o slot novo e mantém o BO
  mostrado; nunca troca para SDL no meio da sessão; timeout mantém o slot
  `QUEUED`/pending e não libera BO. Recovery/teardown são caminhos
  experimentais: não há recuperação completa de hotplug/commit errors e não
  se garante repaint de ambos os painéis a partir de snapshot persistente.
- Suspend descarta tokens/pendências; resume tenta adquirir master quando o
  estado local diz que ele foi perdido, refaz blobs/TEST_ONLY e reativa (não
  consulta de forma independente o estado real de master do kernel);
  `restore_after_resume` força lower e recompõe menu/upper quando
  `present_now`.
- Teardown: espera flips pendentes (até ~100 ms), desabilita planos e reseta
  `rotation=ROTATE_0`, fecha GLES/FBOs/texturas/EGLImages, encerra EGL, destrói
  BOs/FBs/blobs, solta master, fecha fd, descarrega libs e fecha touch;
  `p3_present_teardown` é idempotente.
- Sem syncobj, writeback, async flip, lease, Vulkan ou shader de material
  alterado.

## 6. Testes e compilação (resultados offline reais)

Comandos executados no worktree (host x86_64 e cross AArch64):

1. Fixtures host:
   ```
   bash tools/phase3/kms_check.sh
   ```
   Resultado: **PASS** nos quatro fixtures:
   - `P3 present state machine, pool/retire, timeout, fallback, suspend/resume and mocked discovery`
   - `scanout targets, shared D24/DEC aliases, rollback, lower/upper per-panel FBO composition`
   - `P3 KMS pure helpers (card discovery scan, BO geometry validation, touch axis scaling)`
   - `KMS display selection, fallback, direct/composed pending, lower dirty, menu epoch, capture, touch, resume`
2. Compilação AArch64 (objetos, sem link completo):
   ```
   CC=/home/luiz/dev/oot-rgds-phase3/sdk/toolchain/bin/aarch64-buildroot-linux-gnu-gcc
   $CC -std=gnu11 -Wall -Wextra -Werror -O2 -fno-strict-aliasing -funsigned-char \
     -DRGDS_P3_KMS -Iport -Icontracts -Isdk/SDL2/include \
     -Isdk/libdrm -Isdk/libdrm/include/drm -c port/<src>.c -o /tmp/<src>.arm.o
   ```
   Compilados sem warnings/erros: `p3_present.c`, `p3_kms.c`,
   `platform_display.c`, `banana_platform.c`, `rgds_render_targets.c`,
   `rgds_compositor.c`, `gfx_rgds_gles.c` (ELF64 AArch64).
   `nm -u p3_kms.arm.o` não contém símbolos diretos `drmMode*/drmSet*/drmDrop*/
   gbm_*/egl*` (tudo ponteiro carregado em runtime). **Link completo/ELF final
   não foi executado** neste worktree (depende da integração do lead no
   makefile/donor).
3. Baseline host: `make test` executado — **RC=0**, todos os fixtures
   existentes verdes (incluindo `gles_fixture`, `sdl_fixture`,
   `phase3_fixture` com SDL). O caminho default sem `-DRGDS_P3_KMS` permanece
   inalterado.
4. `tests/p3_present_scanout_fixture` também valida com mock GL: abertura
   transacional/rollback, FBOs superiores com D24 compartilhado, FBOs
   inferiores só cor, alias DEC color-only para slot scanout, ordem de
   fechamento, invalidação/attachment0, viewports e `flip_y` 0 (upper) / 1
   (lower) e uso do shader de efeitos quando filtro/menu ativos.

## 7. Integração necessária pelo lead (não alterei Makefile/Makefile.native)

- Adicionar `p3_present` e `p3_kms` a `NATIVE_MODULES` (objetos
  `build/.../native/p3_present.o` e `p3_kms.o`). O lead não deve editar
  `Makefile`? Se desejar rodar os fixtures novos no `make test`, adicionar
  targets/linhas em `Makefile` (não fiz por restrição de ownership); o script
  `tools/phase3/kms_check.sh` já cobre tudo offline.
- Definir `-DRGDS_P3_KMS=1` nos flags que compilam `platform_display.c`,
  `banana_platform.c` e (para consistência) os objetos nativos na build KMS.
  Sem esse define os módulos novos não são referenciados e o caminho SDL atual
  é preservado.
- Adicionar aos includes de `p3_kms.c` (ou HOST_FLAGS):
  `-I/home/luiz/dev/oot-rgds-phase3/sdk/libdrm
   -I/home/luiz/dev/oot-rgds-phase3/sdk/libdrm/include/drm`
  e `SDL_CFLAGS` já existente (`-I sdk/SDL2/include`). `p3_kms.c` inclui
  `<xf86drm.h>`, `<xf86drmMode.h>`, `<drm_fourcc.h>` apenas para
  tipos/constantes; todas as funções são via `SDL_LoadObject`.
- Nenhuma lib nova em `SDL_LIBS`/`-l` é necessária: `SDL_LoadObject` já vem do
  baseline SDL2; sem `libdrm`/`libgbm`/`libEGL` em `DT_NEEDED`.
- `port/p3_kms.c` referencia `rgds_evdev_touch_source` de
  `platform_evdev` (já em NATIVE_MODULES) e `rgds_perf_overlay_enabled` de
  `perf_overlay` (já em NATIVE_MODULES). `p3_present.c` é sem dependências.
- Ordem de link/objetos: os novos objetos entram no mesmo bloco de
  `CODE_OBJS`/`NATIVE_OBJS`; sem ordem especial de linker.
- Para habilitar em runtime no aparelho: exportar `RGDS_DISPLAY_KMS=1`
  (e opcionalmente `RGDS_KMS_TOP_CONNECTOR=DSI-2` / `RGDS_KMS_ROTATION=...`).
  O `run-oot-banana.sh` (outro dono) precisará repassar essa variável no
  perfil escolhido.

## 8. Limitações e itens C6 (não validados no aparelho)

- **C6 descoberta/DRM:** aceitação real de `drmSetMaster` após handoff do
  menu, conectores/CRTCs/planos reais, propriedades presentes, modo 1024×768
  nos dois DSI, ordem física top/bottom (override disponível), TEST_ONLY de
  ambas as rotações e background_color/ARGB no VOP2.
- **C6 EGL/GBM/GLES:** `eglGetDisplay(gbm)`, contexto ES3 surfaceless,
  `EGL_NATIVE_PIXMAP_KHR` sobre GBM LINEAR, FBOs completos com
  `B8G8R8X8_UNORM`/`B8G8R8A8_UNORM`, D24 compartilhado, import sem cópia e
  `AddFB2WithModifiers` LINEAR no kernel/Mesa 25.0.7.
- **C6 fence/sincronização:** `eglCreateSyncKHR(EGL_SYNC_NATIVE_FENCE_ANDROID)`
  + `eglDupNativeFenceFDANDROID` + `IN_FENCE_FD` (e fallback `glFinish`) sob
  carga; A/B de tearing/frame incompleto; eventos de flip por CRTC e skew
  real `flip_top−flip_bottom` (6–8 ms é hipótese; patch de alinhamento VOP2
  não aplicado).
- **C6 fidelidade de pixel:** orientação real `ROTATE_0` vs `REFLECT_Y` contra
  cartão/captura SDL; equivalência RGB do render direto XRGB8888 vs
  composição RGBA8→XRGB; alpha descartado em XRGB; filtros/dim/overlay no
  caminho composto KMS; letterbox/presets 320/480/640; captura empilhada KMS
  comparada byte-a-byte à SDL.
- **C6 lower:** paridade pixel nearest 320→1024 no BO linear, tempo de flip
  inferior, pool 2 sem bloqueio a 20 Hz, repaint após resume/recuperação e
  snapshot de dim congelado em pausa.
- **C6 input:** evdev touch próprio funcionando no aparelho (nomes/sysfs,
  ABS ranges, MT slots, rejeição do I2C3 superior) e **gamepad via SDL** sem
  `SDL_BANANA_PANELS` (F2 evdev é independente, mas SDL joystick/controller
  pode depender do driver/udev/evdev do firmware); testar 4 cantos, superior
  rejeitado, SETTINGS, exit, F2 e controles. Se o gamepad não funcionar sem
  `SDL_BANANA_PANELS`, permanecer no fallback SDL até um caminho evdev próprio
  de gamepad ou patch SDL `SDL_BANANA_EVDEV`.
- **C6 ciclo de vida:** suspend/resume real (master/modo/planos/blobs),
  hotplug/desconexão de painel, CRTC failure, timeout de flip, recuperação
  limitada e teardown devolvendo display ao menu com rotação resetada; sem
  vazamento de FDs/FBs/BOs em long run.
- **C6 desempenho:** nenhum FPS, banda, tempo de ioctl/compose ou ganho
  físico foi medido; apenas trabalho estrutural eliminado no caminho direto
  (compose superior e redraw/flip inferior estático). O replay/overdraw
  continua sendo o custo dominante.
- **C6 build final:** link completo/checagem de `DT_NEEDED` do ELF final e
  execução no menu/aparelho ficam para a integração do lead; o script offline
  valida apenas objetos AArch64 e fixtures host.

## 9. Atualização pós-reviews adversariais (C2/C3, sem hardware)

- Corrigido o mapeamento do loader: campos internos usam uma tabela explícita
  para nomes exportados de libdrm/libgbm/libEGL; `kms_check.sh` verifica os
  exports do subset SDK com `nm -D`. Extensões EGL são resolvidas com
  `eglGetProcAddress`, não `SDL_LoadFunction`.
- FDs de touch começam em `-1`; o teste de falha precoce confirma que stdin
  permanece aberto. Touch exige `INPUT_PROP_DIRECT`, `BTN_TOUCH` ou MT
  tracking; ABS_X/Y genérico de gamepad não é suficiente. `SYN_DROPPED`
  sintetiza UP para contatos ativos e `RGDS_KMS_INPUT=none` não inicia rescan.
- Mudanças efetivas de menu/filtro avançam `presentation_epoch`; o teste GLES
  chama os setters reais. Lower alterado passa `force=1`. Resume/recovery
  preservam o conteúdo existente e adotam slot 0 como SHOWN; composição
  exclui o slot usado como fonte para impedir feedback loop. Clears forçam
  máscaras de cor/depth graváveis. Close tenta resetar planos mesmo após
  suspend, desde que o processo ainda seja DRM master.
- Se `IN_FENCE_FD` rejeitar um fence criado, tenta-se uma vez o mesmo commit
  após `glFinish`; isso é fallback síncrono contabilizado, não uma garantia
  de baixo custo.
- **Ainda não resolvido/limitado:** recuperação de hotplug/ENODEV/EACCES e
  retry do estado composto ainda não estão completos; não existe leitura
  evdev própria do gamepad; `present_top` é uma textura BO (não snapshot
  persistente separado), e `p3_present_note_dim` não é chamado em produção.
  Falha real de EGL/context loss, resolução/orientação, touchscreen, gamepad,
  suspensão, fence e teardown permanecem C6. Nenhuma alegação de funcionamento
  físico, FPS, tearing ou equivalência visual foi feita.
- **Fora desta ownership:** R6-05/R6-07/R6-08/R6-12/R6-13/R6-14 e R3-08
  pertencem a diagnóstico/telemetria/áudio/launcher/UI prep. Nenhum dos
  arquivos desses subsistemas foi alterado nesta rodada; seguem para o lead.
