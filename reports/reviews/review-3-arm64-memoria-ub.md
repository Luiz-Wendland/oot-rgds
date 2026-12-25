# Revisão adversarial independente 3/10 — ARM64, memória, UB e ABI

**Data:** 2026-12-25  
**Alvo revisado:** `repo` em `a1928d8` (`p3-integration: link pass census module and run its renderer fixture`), com diff `git diff 187bb92..a1928d8`.  
**Nota de escopo:** durante a revisão o HEAD do worktree avançou para `1f1ae81` (commits adicionais apenas em `tests/`, `tools/phase3/`, `reports/`; nenhum arquivo em `port/` ou `Makefile.native` mudou entre `a1928d8` e `1f1ae81`). Os achados abaixo foram verificados contra o código de `a1928d8`; quando um teste novo posterior é citado, isso está indicado.  
**Restrições respeitadas:** nenhuma edição em `repo`, `donor`, `audits` ou no sistema; sem SSH, rede ou aparelho. Compilações e fixtures foram feitas somente em `/tmp/opencode/review3`.

**Veredito final:** **reprovado para promoção/aceite como integração pronta**. O caminho KMS opt-in está inoperante por um erro de resolução de símbolos (R3-01), e o seu caminho de falha inicial fecha o FD 0 do processo (R3-02). Há ainda regressão de requisito glibc no ELF experimental (R3-03), bugs de estado/composição KMS (R3-04), UB e vazamentos acionáveis (R3-05, R3-06, R3-09, R3-10), divergência de perfil `RGDS_P3_TEXTURE_CONST` (R3-07) e falha de build estrito em `p3_diag.c` (R3-08). O caminho default SDL continua funcional nos fixtures, mas não herda as garantias alegadas pelos relatórios enquanto esses pontos não forem corrigidos e cobertos por testes.

---

## 1. Método, ferramentas e evidências gerais

- **Host:** GCC 16.2.1 (`cc`), ASan/UBSan; **alvo:** `aarch64-buildroot-linux-gnu-gcc` 14.3.0 (Bootlin/Buildroot), glibc 2.41, binutils 2.43.1.
- **Compilação AArch64 estrita** (`-march=armv8-a -mtune=cortex-a55 -O2 -g -fno-strict-aliasing -funsigned-char -fno-pie -std=gnu11 -Wall -Wextra -Werror`, com `-DRGDS_P3_KMS -DRGDS_P3_KMS_USE_LIBDRM_HEADERS`):
  - PASS para `p3_profile`, `p3_present`, `p3_kms`, `p3_pass_census`, `runtime_telemetry`, `platform_display`, `rgds_compositor`, `rgds_render_targets`, `gfx_rgds_gles`, `rgds_shader_source`, `rgds_texture_resources`, `rgds_settings`, `banana_audio`.
  - **FAIL** para `p3_diag.c` (5 erros `-Werror=format-truncation` em `-O2`; ver R3-08).
  - Todos os `.arm.o` gerados são `ELF64 AArch64 REL`, `Flags 0x0`; varredura de mnemônicos não encontrou famílias ARMv8.2-only (`ldadd/cas/swp/sdot/udot/fcmla/crc32/sha1/aes`). O ajuste `-mtune=cortex-a55` não ampliou o contrato ISA nos módulos revistos.
- **C11 pedantic:** `-std=c11 -pedantic-errors -Wall -Wextra` PASS para `p3_profile.c`, `p3_present.c`, `p3_pass_census.c` e `p3_kms.c`.
- **Fixtures host executados (em `/tmp/opencode/review3`):**
  - PASS: `p3_present_fixture` (ASan+UBSan), `p3_kms_fixture` (ASan+UBSan), `p3_pass_census_fixture` (ASan+UBSan, com diretório de dados), `p3_diag_fixture` (ASan+UBSan; sem o filho de crash), `p3_telemetry_fixture` (host), fixture FID-16 (`zbuffer.c` real + ASan/UBSan), fixture FID-05 exaustivo.
  - PASS de compilação/execução: `tests/phase3_fid16_gzbuffer_fixture.c` e `tests/phase3_fid05_ci_decode_fixture.c`.
  - **Contraexemplos que falharam** (evidência abaixo): sonda de `p3_kms_open` (R3-01/R3-02/R3-13), `discovery_probe` UBSan (R3-09), `events_probe` UBSan (R3-06), `null_probe` UBSan (R3-10), `lower_leak_probe` (R3-05).
- **Contrato de donor/FID-16/FID-05:** `native-base.diff` em `a1928d8` contém `gPauseBgFrameBuffer` separado (320×240 `u16`, 153.600 B, 64 B de alinhamento), leituras de `gZBuffer` via `rgds_fid16_read_zbuf`, `sSunDepthTestX/Y = 0` e o caminho 3DS preservado (`PortZBuf_Read`). Não encontrei OOB/UB adicional nesses hunks: em `z_lights.c`, o cast float→int é precedido por `fabsf(wX) < 1.0f && fabsf(wY) < 1.0f` (NaNs/Infinity rejeitados pelo teste), e o helper clampa `int` incluindo `INT_MIN/INT_MAX`. A mudança FID-05 mantém a decodificação bit-replication e o fixture exaustivo passa. Nenhum achado R3 é atribuído a FID-16/FID-05.
- **Limitações de evidência:** não há `.ARM.attributes` nos objetos deste toolchain Buildroot (limitação já conhecida da Fase 3), não houve execução em aparelho/DRM/Mali/Panfrost e o `runtime.fixed` usado para a checagem ABI é o artefato de build `work/player-integration-3/runtime.fixed`/`repo/donor/build/rgds-romfree/player/runtime.fixed` de `a1928d8`. Os relatórios Fase 2 (`ARM64_CPU_RESEARCH`, `ADVERSARIAL_REVIEW`, `FIDELITY_CONTRACT`) e Fase 3 (`CPU_ARM64_REPORT`, `FID16_STATUS`, `SDK_AND_ELF_VALIDATION`) foram lidos como referência.

---

## 2. Sumário dos achados

| ID | Severidade | Tema | Arquivo principal | Veredito |
|---|---|---|---|---|
| R3-01 | **Alta** | KMS inoperante: carregador usa nomes de campos (`set_client_cap`, `egl_get_display`) em vez dos símbolos ABI | `port/p3_kms.c` | Confirmado, bloqueante para KMS |
| R3-02 | **Alta** | Falha inicial de `p3_kms_open` fecha FD 0 (stdin) até 4× | `port/p3_kms.c` | Confirmado, bug de FD/close |
| R3-03 | **Média** | `p3_diag.c` eleva requisito de glibc de 2.34 para 2.38 (`__isoc23_*`); verificador não checa ABI/interp/glibc | `port/p3_diag.c`, `tools/phase3/verify_phase3_zip.py` | Confirmado, regressão ABI/verificação |
| R3-04 | **Média** | `presentation_epoch` nunca incrementa; menu KMS deixa de compor após a primeira apresentação | `port/gfx_rgds_gles.c`, `port/platform_display.c` | Confirmado, bug funcional KMS |
| R3-05 | **Média** | `rgds_targets_open_scanout_lower` vaza FBO quando `colors[i]==0` em i>0 | `port/rgds_render_targets.c` | Confirmado, GL object leak |
| R3-06 | **Média** | `read_events` faz casts de `char buf` para structs DRM em offsets possivelmente desalinhados (UB) | `port/p3_kms.c` | Confirmado por UBSan |
| R3-07 | **Média** | `RGDS_P3_TEXTURE_CONST` é ignorado; bypass de textura constante é ligado por `RGDS_P3_SHADER_EXACT`, contradizendo perfis | `port/gfx_rgds_gles.c`, `port/rgds_texture_resources.c`, perfis | Confirmado, divergência de perfil/fidelidade |
| R3-08 | **Média** | `p3_diag.c`: truncamento de caminhos e falha de compilação estrita `-O2 -Werror` | `port/p3_diag.c` | Confirmado, build/paths |
| R3-09 | **Baixa** | UB de shift em `p3_discovery_select` (`1u << crtc_index`) e overflow/negamento signed em skew | `port/p3_present.c` | Confirmado por UBSan |
| R3-10 | **Baixa** | `rgds_compositor.c:scanout_prepare` desreferencia `svc` nulo no caminho de erro | `port/rgds_compositor.c` | Confirmado por UBSan |
| R3-11 | **Média** | `RGDS_KMS_INPUT=none` é ignorado no poll; EINTR/leitura parcial tratados como desconexão; rescan só do fd0 | `port/p3_kms.c` | Confirmado por inspeção |
| R3-12 | **Baixa** | `p3_kms_close` após `suspend` não desabilita planos/reseta rotação (`active=0`); `rm_fb` pode falhar | `port/p3_kms.c` | Confirmado por inspeção |
| R3-13 | **Baixa** | `p3_kms_validate_bo_geometry` overflow em `(uint32_t)width*4u` aceita largura inválida | `port/p3_kms.c` | Confirmado por sonda |
| R3-14 | **Média** | `build-reference.sh` compila o repo mutável atual como “baseline”; `PHASE3_LIBDRM_INC` assume `../sdk/libdrm` | `tools/phase3/build-reference.sh`, `Makefile.native` | Confirmado, proveniência/build |
| R3-15 | **Baixa** | Com `RGDS_P3_TELEMETRY=0` e diag ligado, agregados de sinal saem zerados (não `null`/unavailable) | `port/banana_audio.c`, `port/runtime_telemetry.c` | Confirmado, métrica enganosa |
| R3-16 | **Baixa** | Cobertura de testes não detecta R3-01/02/04/05/07/08/11/13; UBSan global não inclui módulos novos | `tools/phase3/kms_check.sh`, `Makefile`, fixtures | Confirmado, lacuna de testes |
| R3-17 | **Baixa** | `rgds_display_present_lower` sempre retorna 1 mesmo em falha/retenção | `port/platform_display.c` | Confirmado, contrato de erro fraco |

---

## 3. Achados detalhados

### R3-01 — KMS não carrega libdrm/libEGL porque `LOAD_FN` usa nomes de campos internos

- **Severidade:** Alta (bloqueante para o backend KMS opt-in; fallback silencioso SDL mascara).
- **Local:** `port/p3_kms.c:248-249` (macro `LOAD_FN`), `port/p3_kms.c:251-280` (`load_drm`), `port/p3_kms.c:304-322` (`load_egl`), commit `a1928d8`.
- **Evidência/contraexemplo:** `LOAD_FN(lib, name)` chama `load_fn(lib, #name, &k->name, ...)`. Para os campos `set_client_cap`, `get_resources`, `atomic_commit`, `egl_get_display`, `egl_initialize`, `egl_get_proc_address`, o texto passado a `SDL_LoadFunction` é literalmente `"set_client_cap"`, `"get_resources"`, `"egl_get_display"`, etc. Os símbolos reais da ABI são `drmSetClientCap`, `drmModeGetResources`, `drmModeAtomicCommit`, `eglGetDisplay`, `eglInitialize`, `eglGetProcAddress`. Só `libgbm` (nomes coincidentes) e as cargas manuais `eglCreateSyncKHR`/`eglDestroySyncKHR`/`eglDupNativeFenceFDANDROID` usam nomes reais.
  ```
  # sonda host com stub que registra o primeiro SDL_LoadFunction
  open=0 reason='missing symbol set_client_cap' first_symbol=set_client_cap load_calls=1 fd0_before=0 fd0_after=-1
  ```
  Consequência: `load_drm()` falha sempre no primeiro símbolo, `p3_kms_open` retorna 0, o perfil `direct_kms` nunca ativa KMS, e a alegação de backend direto testado offline não tem execução real do caminho de carga. `tools/phase3/kms_check.sh:57-60` só verifica ausência de símbolos diretos em `nm -u`, não os nomes pedidos em runtime; `tests/p3_kms_fixture.c:14` retorna `NULL` para todo `SDL_LoadFunction`.
- **Correção/teste:** trocar o macro por mapeamento explícito `LOAD_FN(lib, campo, "nomeReal")` para libdrm e libEGL (e conferir cada protótipo contra os headers `sdk/libdrm`/EGL); adicionar fixture host com stub que rejeite qualquer nome fora da lista real e exercite `p3_kms_open` até a fase seguinte (mock de `open`/DRM); teste de regressão que falha se `"set_client_cap"` ou `"egl_get_display"` for pedido.
- **Veredito:** **Confirmado — bloqueante.** Sem esta correção, todo o código KMS (BOs, EGLImage, fences, scanout, touch) é código morto em execução real.

### R3-02 — `p3_kms_open` fecha FD 0 (stdin) em qualquer falha anterior a `p3_kms_touch_open`

- **Severidade:** Alta (corrupção da tabela de FDs do processo; FD/close).
- **Local:** `port/p3_kms.c:1081-1088` (`calloc` deixa `touch.fd[0..3]=0`, `k->fd=-1`, mas não `touch.fd=-1`), `port/p3_kms.c:1152-1163` (fail → `p3_kms_close`), `port/p3_kms.c:1182-1230`, `port/p3_kms.c:1581-1586` (`touch_close` fecha todo `fd[i] >= 0`), commit `a1928d8`.
- **Evidência/contraexemplo:** `p3_kms_open` só inicializa `touch.fd` para `-1` em `p3_kms_touch_open` (`:1637`), chamado na linha 1102. Falhas em `load_drm/load_gbm/load_egl` (1088) ou `open_fd_and_panels` (1093) vão direto para `fail`, que chama `p3_kms_close`; `touch_close` vê `touch.fd[i]==0` (zero de `calloc`) e executa `close(0)` quatro vezes. Sonda host (antes/depois com `fcntl(STDIN_FILENO,F_GETFD)`):
  ```
  open=0 reason='missing symbol set_client_cap' first_symbol=set_client_cap load_calls=1 fd0_before=0 fd0_after=-1
  ```
  Como R3-01 garante falha em `load_drm`, **toda tentativa de abrir KMS fecha stdin**. Se o processo tiver FDs 0/1/2 fechados, o mesmo código pode fechar um FD recém-aberto reutilizado como 0.
- **Correção/teste:** inicializar `k->touch.fd[i] = -1` imediatamente após `calloc` (ou marcar `touch.opened` e só fechar se `opened`) e nunca fechar FDs não abertos; teste host que chama `p3_kms_open` com falha forçada (sem tocar DRM) e verifica que `fcntl(0..N)` permanece inalterado; repetir para falha em `open_fd_and_panels`/touch ausente.
- **Veredito:** **Confirmado — bloqueante/crítico de FD.**

### R3-03 — Regressão ABI: `p3_diag.c` passa a exigir `GLIBC_2.38`; verificação de ELF não cobre isso

- **Severidade:** Média (o alvo documentado 0.8.1 usa glibc 2.41, então provavelmente roda lá; porém quebra o requisito histórico máximo `GLIBC_2.34` do baseline/referência, aumenta o risco em rootfs 0.5.0/outros e o verificador não detecta).
- **Local:** `port/p3_diag.c:1` (`#define _GNU_SOURCE`), `:164`, `:449`, `:460`, `:478`, `:492`, `:544`, `:579` (`strtoll/strtoull`); `tools/phase3/verify_phase3_zip.py:202-205` (só `NEEDED`), commit `a1928d8`.
- **Evidência/contraexemplo:** no toolchain glibc 2.41, `_GNU_SOURCE` define `_ISOC23_SOURCE` e redireciona `strtoll/strtoull` para `__isoc23_strtoll/__isoc23_strtoull` (glibc 2.38). `readelf -V`/`objdump -T` no `runtime.fixed` de `work/player-integration-3` (build de `a1928d8`) mostram:
  ```
  U __isoc23_strtoll@GLIBC_2.38
  U __isoc23_strtoull@GLIBC_2.38
  Version needs: GLIBC_2.17, 2.27, 2.33, 2.34, 2.38
  ```
  O baseline `reference/baseline-player/runtime.fixed` exigia no máximo `GLIBC_2.34` (`reports/SDK_AND_ELF_VALIDATION.md:37`). `verify_phase3_zip.py` só valida `NEEDED`, não `PT_INTERP`, versões glibc ou `e_flags`.
- **Correção/teste:** evitar o redirecionamento C23 em `p3_diag.c` (por exemplo, usar parser decimal próprio para os campos de sysfs/env ou incluir `<stdlib.h>` antes de habilitar `_GNU_SOURCE`/usar macros de feature adequadas sem `_ISOC23_SOURCE`; confirmar com `readelf -V` que nono símbolo `__isoc23_*` some) e/ou fixar/documentar o requisito alvo; adicionar ao verificador do pacote/ELF checks de `PT_INTERP`, `NEEDED` whitelist, `e_flags` e `GNU_VERNEED` máximo; teste negativo com ELF exigindo `GLIBC_2.38`.
- **Veredito:** **Confirmado — regressão ABI/cobertura de gate** (coincide com o achado R8-04 da revisão paralela de integração/build).

### R3-04 — `presentation_epoch` nunca é incrementado; `rgds_display_present_menu` KMS congela após a primeira composição

- **Severidade:** Média (funcional KMS depois de R3-01; menu/exit/overlay não recompoem).
- **Local:** `port/gfx_rgds_gles.c:53` (`unsigned presentation_epoch;`), `:1100` (`return (int)s.presentation_epoch;`); nenhuma escrita em `port/`; `port/platform_display.c:334-336` (`key=epoch*2+(overlay?1:0); if(!force&&d->kms_menu_key==key)return 1;`); `port/platform_display.c:337-344`; commit `a1928d8`.
- **Evidência/contraexemplo:** `grep -R presentation_epoch port` mostra somente a declaração, o getter e usos em `frame_clock`/`p3_diag`; `s.presentation_epoch` permanece 0 para todo o contexto. Assim `key` só muda quando `overlay` alterna. Em KMS, `rgds_platform_menu_tick` (`banana_platform.c:299-309`) chama `rgds_display_present_menu(&display,0)` a cada mudança de UI; a primeira composição grava `kms_menu_key=0`; nas mudanças seguintes `kms_menu_key==key`, a função retorna 1 sem chamar `p3_kms_begin_composed_upper`, e o upper do menu não é atualizado. O fixture `tests/p3_kms_display_fixture.c:73,208` mascara isso ao fazer `gles_epoch++` manualmente na linha 208; o código real não tem incremento.
- **Correção/teste:** incrementar `s.presentation_epoch` sempre que houver novo conteúdo/estado de UI que invalide a composição (ou fazer `rgds_display_present_menu` considerar `force`/`ui changed`/`needs_present` e o slot atual); ajustar o teste para não incrementar o mock manualmente e usar o `rgds_gles` real (ou um mock que só incremente via API) para provar que duas mudanças de menu geram duas chamadas a `p3_kms_begin_composed_upper`.
- **Veredito:** **Confirmado — bug funcional/alto impacto no caminho KMS** (hoje latente porque R3-01 impede a ativação).

### R3-05 — Vazamento de FBO em `rgds_targets_open_scanout_lower` com cor inválida no meio do array

- **Severidade:** Média (vazamento de objeto GL/estado parcial em API pública; entrada inválida vinda de `p3_kms`/fixtures).
- **Local:** `port/rgds_render_targets.c:163-192`, especialmente `:169-170` (validação de `colors[i]` dentro do loop de criação), commit `a1928d8`.
- **Evidência/contraexemplo:** `rgds_targets_open_scanout_upper` pré-valida todas as cores (`:126-127`) antes de criar objetos; `open_scanout_lower` não. Com `colors={204,0}`, i=0 cria `t->scanout_lower[0].fbo` via `GenFramebuffers`, i=1 retorna `svc->fail("scanout lower color texture missing")` sem deletar o FBO de i=0 e sem zerar `t->scanout_lower[0]`; `scanout_lower_count` continua 0, então o close não o deleta. Contraprova executada (cópia de `p3_present_scanout_fixture` com `badlow={204,0}`):
  ```
  leak-probe lower count=0 gen_created=1 deleted=0 leak=1
  lower_leak_probe: ... Assertion `generated == deleted' failed.
  ```
  O fixture atual só testa `colors` válidos e falha de `CheckFramebufferStatus` (não `colors[i]==0` em i>0).
- **Correção/teste:** validar todas as cores antes do loop (como no upper) ou fazer rollback dos FBOs/campos já criados em qualquer retorno de erro; adicionar caso de fixture com `colors={válida,0}` e assert `generated==deleted` e `scanout_lower_count==0`.
- **Veredito:** **Confirmado — vazamento de recurso GL em erro.**

### R3-06 — `read_events` faz casts alinhados de buffer `char`/offset arbitrário (UB de alignment)

- **Severidade:** Média (UB em C; UBSan detecta; em AArch64 costuma funcionar com acesso não alinhado, mas não é garantido pelo compilador/ABI).
- **Local:** `port/p3_kms.c:955-977`, casts em `:963` (`struct drm_event *`) e `:967` (`struct drm_event_vblank *`), commit `a1928d8`.
- **Evidência/contraexemplo:** `char buf[1024]` tem alinhamento 1; `off` avança por `e->length` sem exigir alinhamento de 8 bytes (o header só exige `length >= sizeof(drm_event)=8`; eventos de tamanho 12/20/... ou um primeiro evento de 12 bytes deslocam o próximo cast). Sonda host com pipe contendo evento de 12 bytes seguido de `DRM_EVENT_FLIP_COMPLETE` em `buf+12`, compilada com `-fsanitize=undefined -fno-sanitize-recover=all`:
  ```
  events_probe.c:27: runtime error: member access within misaligned address 0x7ffca997f68c for type 'struct drm_event_vblank', which requires 8 byte alignment
  ```
  Além do UB, um `e->length` desconhecido/não múltiplo pode gerar o mesmo acesso; o cast para `drm_event_vblank` lê `user_data` (`uint64_t`) e `tv_sec` etc.
- **Correção/teste:** ler o header via `memcpy` para `struct drm_event` local, validar `length >= sizeof(drm_event_vblank)` e copiar `struct drm_event_vblank vb; memcpy(&vb, buf+off, sizeof vb);` antes de acessar campos; preservar `off + length` check (incluindo overflow) e alinhar/limitar eventos; teste UBSan com evento de tamanho atípico e buffer desalinhado.
- **Veredito:** **Confirmado — UB de acesso alinhado** (correção obrigatória antes de ligar KMS).

### R3-07 — `RGDS_P3_TEXTURE_CONST` não é consumido; perfil default liga bypass de textura constante apesar de `texture_const=0`

- **Severidade:** Média (divergência entre perfil exportado/logado e comportamento real; risco de fidelidade/default não testado).
- **Local:** `port/gfx_rgds_gles.c:1227-1232` (`s.shader_exact` lê só `RGDS_P3_SHADER_EXACT`; `textures.constant_bypass_enabled=!!s.shader_exact`), `port/rgds_texture_resources.c:121-124,471`, `port/rgds_settings.c:150-154` (`effects_exact` usa os dois flags), `tools/phase3/profile_table.py:26-27,50-51,74-75,...` (perfil `optimized` exporta `SHADER_EXACT=1, TEXTURE_CONST=0`; `experimental_gles` exporta `0/1`), `reports/PHASE3_PROFILES_AND_PACKAGING.md:48-50,65-66`, commit `a1928d8`.
- **Evidência/contraexemplo:** `grep -R 'RGDS_P3_TEXTURE_CONST' port` só encontra `rgds_settings.c`/`p3_profile.h`; `gfx_rgds_gles.c` nunca lê `getenv("RGDS_P3_TEXTURE_CONST")`. Logo:
  - `optimized`, `reference`, `direct_kms` e `diagnostic` (todos com `SHADER_EXACT=1`, `TEXTURE_CONST=0`) ativam `constant_bypass_enabled=1` (detecção O(bytes) por upload e bypass `filter=0` CC9);
  - `experimental_gles`/`max_experimental` (`SHADER_EXACT=0`, `TEXTURE_CONST=1`) ficam com bypass desligado, embora sejam os perfis que anunciam o caminho experimental de textura.
  O teste `tests/shader_exact_fixture.c` e `tests/texture_constant_fixture.c` só testam o emissor/predicado isolado e setam `constant_bypass_enabled` manualmente; nenhum teste de `rgds_gles_open` verifica o mapeamento env→flags. `reports/SHADER_OPTIMIZATION_REPORT.md:12` diz que `RGDS_P3_SHADER_EXACT=1` é o “perfil único”, criando ambiguidade que precisa ser resolvida em contrato, não apenas em comentário.
- **Correção/teste:** decidir a semântica: ler `RGDS_P3_TEXTURE_CONST` separadamente (`constant_bypass_enabled = strcmp(env,"1")==0`) e manter `SHADER_EXACT` só para point/final clamps (ou formalizar que `SHADER_EXACT=1` liga ambos e atualizar tabela/launchers/report); ajustar `effects_exact` em `rgds_settings.c`; adicionar fixture com fake `getproc`/`rgds_gles_open` que verifica `textures.constant_bypass_enabled` e `s.shader_exact` para as 4 combinações de env.
- **Veredito:** **Confirmado — divergência de perfil/fidelidade; requer decisão explícita + teste.**

### R3-08 — `p3_diag.c`: truncamento de caminhos e falha de compilação estrita em `-O2`

- **Severidade:** Média (build estrito quebra; caminhos de sessão/recuperação podem ser truncados silenciosamente com `data_dir` longo).
- **Local:** `port/p3_diag.c:24` (`P3_PATH 768`), `:303-307` (`remove_session_files` cria `path[P3_PATH]`/`rot[P3_PATH+4]` e chama `snprintf` sem checar retorno), `:322-323`/`:363-364` (`dir[P3_PATH]` para `root/e->d_name`), `:372` (`dir` para poda), `:305-307`, `:376-387` (`recover_and_prune`), commit `a1928d8`.
- **Evidência/contraexemplo:** ao compilar com `-std=c11 -O2 -Wall -Wextra -Werror -Iport -Icontracts -c port/p3_diag.c` (host GCC 16.2.1) e também com o GCC AArch64 14.3 (`-O2 -Wall -Wextra -Werror`), ocorrem 5 erros `-Wformat-truncation`: `dir[768]` pode receber `root` (até 767) + `/` + `d_name` (até 255/63) podendo chegar a 1024/832; `path[768]` recebe `dir` + nome; `rot[772]` recebe `.tmp`. No runtime, `root` pode ter até 767 bytes (check em `:958-959` só valida `root`, não as concatenações posteriores); `snprintf` trunca, e `recover_and_prune`/`remove_session_files` passam a operar em caminho prefixado inexistente/errado, sem aviso, podendo contar `recovered` sem recuperar, falhar `rmdir` ou fazer unlink de um prefixo. `tests/phase3_lifecycle_fixture.py:40-45` (adicionado depois de `a1928d8`, em HEAD `1f1ae81`) mascara o warning com `-Wno-format-truncation`; `tools/phase3/test_diag.sh:8-14` compila em `-O0` (onde `-Wformat-truncation` não é emitido), por isso diz PASS.
- **Correção/teste:** dimensionar buffers como `P3_PATH + 1 + 64 + ...` (ou usar `P3_PATH + P3_NAME + 64`) e checar retorno de todo `snprintf`/`path_join` antes de usar o caminho; nunca truncar silenciosamente nem prosseguir em `EEXIST`/`rmdir` com caminho encurtado; adicionar teste com `data_dir` de ~740 bytes e sessões existentes; rodar `test_diag.sh`/CI em `-O2 -Wall -Wextra -Werror` sem supressão.
- **Veredito:** **Confirmado — falha de build estrito e bug de paths.**

### R3-09 — UB de shift em `p3_discovery_select` e overflow signed em skew helpers

- **Severidade:** Baixa (helpers públicos; chamadores internos atuais limitam `crtc_index` a 0..7 e timestamps a valores pequenos, mas a API não documenta/defende).
- **Local:** `port/p3_present.c:407-415` (`candidate_valid`: `1u << c->crtc_index` depois de checar apenas `crtc_index < n_crtcs`), `:251-254` (`int64_t skew = (int64_t)top - (int64_t)bottom; mag = skew<0?-skew:skew`), `:402-403` (`-limit_ns`/`-last_skew_ns` sem guarda `INT64_MIN`), commit `a1928d8`.
- **Evidência/contraexemplo:** `n_crtcs` público pode ser >32; `candidate_valid` aceita `crtc_index=40` com `n_crtcs=64` e executa shift de 40 em `unsigned` (UB). Sonda:
  ```
  # cc -fsanitize=undefined -fno-sanitize-recover=all ... discovery_probe.c port/p3_present.c
  port/p3_present.c:415:41: runtime error: shift exponent 40 is too large for 32-bit type 'unsigned int'
  ```
  Para skew, timestamps `p3_present_flip_event(..., 0x8000..., ...)` fazem `(int64_t)` ser implementation-defined e a subtração/negação pode estourar `int64_t` (`INT64_MIN` → `-INT64_MIN` UB); o teste atual só passa `0..5000000`.
- **Correção/teste:** rejeitar `n_crtcs > 32`/`crtc_index >= 32` ou usar máscara `uint64_t` e `1ULL << idx` com `idx < 64`; calcular skew/magnitude em `uint64_t`/`__builtin_sub_overflow` ou saturar em `INT64_MAX` e usar `unsigned` para `limit_ns`; adicionar testes UBSan para `n_crtcs=64`, `crtc_index>=32` e timestamps altos/negativos.
- **Veredito:** **Confirmado — UB em helpers de entrada; severidade baixa, correção simples.**

### R3-10 — `scanout_prepare` desreferencia `svc` nulo ao reportar argumento inválido

- **Severidade:** Baixa (API chamada com ponteiro nulo/inválido; caminho de erro).
- **Local:** `port/rgds_compositor.c:252-255`, commit `a1928d8`.
  ```
  static int scanout_prepare(const struct RgdsComposeServices *svc, ...){
      if(!svc||!svc->gl||!fbo||w<=0||h<=0)return svc->fail("invalid scanout composition");
  ```
- **Evidência/contraexemplo:** `rgds_compositor_upper_to_fbo(&c,NULL,0,0,1,1,1)` passa `!c` falso e chama `scanout_prepare(NULL,...)`, que testa `!svc` verdadeiro e então avalia `svc->fail(...)` com `svc==NULL`. Sonda ASan/UBSan:
  ```
  port/rgds_compositor.c:254:51: runtime error: member access within null pointer of type 'const struct RgdsComposeServices'
  ```
- **Correção/teste:** se `!svc || !svc->gl || !svc->fail` retornar `0` diretamente (ou usar fallback de erro seguro) e só chamar `svc->fail` após `svc` válido; adicionar teste de argumentos nulos ao fixture `p3_present_scanout_fixture` (já testa `fbo==0` mas não `svc==NULL`).
- **Veredito:** **Confirmado — null deref no caminho de erro; baixa.**

### R3-11 — `p3_kms_touch_poll`: opt-out `RGDS_KMS_INPUT=none` não é respeitado; EINTR/leitura parcial derrubam touch; rescan só do fd0

- **Severidade:** Média (entrada/touch e FD; `RGDS_KMS_INPUT=none` documentado como desligar o touch).
- **Local:** `port/p3_kms.c:1635-1647` (`touch_open` em `none` retorna com `opened=1`, fds -1), `:1658-1671` (`touch_poll` faz `touch_scan` sempre que `fd[0]<0`), `:1672-1676` (`while (read(...) == sizeof ev)`), `:1708-1718` (qualquer `n<0` diferente de EAGAIN/EWOULDBLOCK fecha o fd; só `fd[0]` dispara rescan), `:1588-1592` (`touch_scan` fecha fds existentes sem sintetizar UP), commit `a1928d8`.
- **Evidência/contraexemplo:** (a) `p3_kms_touch_open` com `RGDS_KMS_INPUT=none` imprime disabled e retorna cedo; `platform_display.c` continua chamando `rgds_display_poll_touch`→`p3_kms_touch_poll`; como `fd[0]==-1` e `rescan_after==0`, o primeiro poll executa `touch_scan(k)` e reabre dispositivos `/dev/input/event*`, ignorando o opt-out. (b) `EINTR` em `read` (por exemplo sinal não SA_RESTART/SIGALRM/SIGCHLD) cai na condição de desconexão, fecha o fd e sintetiza UPs; (c) leitura parcial (`0<n<sizeof ev`) sai do while sem tratar e é descartada, ou se `n<0` por erro transitório; (d) se o dispositivo `di>0` desconectar, `touch_scan` nunca é chamado porque só `fd[0]<0` dispara rescan — touch daquele dispositivo fica perdido para sempre; (e) `touch_scan` fecha fds antigos sem sintetizar UP para contatos ativos.
- **Correção/teste:** manter um flag `touch.disabled`/`enabled` e retornar cedo em `touch_poll` se opt-out; tratar `EINTR` com retry e leitura parcial com acumulador; só considerar desconexão em `n==0`/`ENODEV`; disparar rescan quando qualquer fd estiver ausente (ou por período) e sintetizar UP antes de fechar/reescanear; adicionar testes host com pipe/UDS simulando EINTR/EOF/parcial e verificar que `none` não abre `/dev/input` (injetar caminho via helper ou mockar `touch_scan`).
- **Veredito:** **Confirmado por inspeção — comportamento/fd incorreto em KMS.**

### R3-12 — `p3_kms_close` após `suspend` pula desabilitar planos e resetar rotação; `rm_fb` pode falhar

- **Severidade:** Baixa/Média (teardown/ownership; contrato do header diz resetar rotação).
- **Local:** `port/p3_kms.c:1195-1198` (close só chama `disable_and_reset_planes` se `k->active`), `:1513-1520` (`p3_kms_suspend` faz `p3_present_suspend` e `k->active=0`), `:1169-1177`, `:1220-1225`; `port/p3_kms.h:23-24`, commit `a1928d8`.
- **Evidência/contraexemplo:** suspender deixa o DRM master, planos e rotação REFLECT_Y apontando aos BOs; `p3_kms_suspend` marca `active=0`; posteriormente `p3_kms_close` no mesmo processo pula `disable_and_reset_planes` e destrói BOs/FBs (`rm_fb` pode retornar `EBUSY` se ainda referenciados por plano ativo; a rotação não é resetada para `ROTATE_0`, contradizendo o comentário/relatório `DIRECT_SCANOUT_IMPLEMENTATION.md`). O mesmo ocorre se uma falha após `activate_live` deixar `active` inconsistente.
- **Correção/teste:** rastrear `planes_committed/display_owned` separadamente de `active` e chamar `disable_and_reset_planes` no close sempre que `master && crtc_count==2 && planes_committed`; testar mock de estado suspend→close verificando que o reset/disable foi emitido (e que `rm_fb` é tentado após disable).
- **Veredito:** **Confirmado por inspeção — teardown incompleto em caminho de suspensão.**

### R3-13 — Overflow de `(uint32_t)width * 4u` em `p3_kms_validate_bo_geometry`

- **Severidade:** Baixa (helper de validação; GBM real usa 1024, mas a API aceita int).
- **Local:** `port/p3_kms.c:374-382`, linha `:378`, commit `a1928d8`.
- **Evidência/contraexemplo:** para `width=1<<30`, `(uint32_t)width * 4u` faz wrap para 0; a condição `stride < 0` é falsa e a função aceita `stride=0, offset=0` como geometria válida. Sonda host:
  ```
  bo_geom_huge_width=1
  bo_geom_huge_width2=0
  ```
  (`1073741824,1,0,0,0` retorna 1; `2000000000` retorna 0 só porque o produto wrap não é zero — ambos são inválidos). `height` não é validado contra stride (apenas `>0`).
- **Correção/teste:** calcular `uint64_t min_stride=(uint64_t)width*4u; if(min_stride>UINT32_MAX||stride<min_stride||(stride&3u))return 0;` e validar `(uint64_t)stride*height` dentro de limites coerentes; adicionar casos `1<<30`, `INT_MAX`, `stride=0` ao fixture `p3_kms_fixture.c`.
- **Veredito:** **Confirmado — integer overflow/validação incorreta.**

### R3-14 — `build-reference.sh` não garante baseline de `187bb92`; `PHASE3_LIBDRM_INC` assume layout do workspace

- **Severidade:** Média (proveniência de A/B e portabilidade do build; impacta alegações de flags ARM64/baseline).
- **Local:** `tools/phase3/build-reference.sh:44-45` (sem `--worktree`, usa `${P3_ROOT}/repo` diretamente), `:55-58` (compila `Makefile.native` do repo atual), `Makefile.native:53-55` (`PHASE3_LIBDRM_INC ?= $(abspath $(NATIVE_ROOT)/../sdk/libdrm)` e `-DRGDS_P3_KMS=1` em todo HOST_FLAGS), `:20` (`TUNE ?= -mtune=cortex-a55`), `:108` (`p3_profile p3_diag p3_present p3_kms p3_pass_census` sempre em `NATIVE_MODULES`), commit `a1928d8`.
- **Evidência/contraexemplo:** `build-reference.sh` diz “compila baseline (commit 187bb92)”, mas com o worktree padrão `P3_ROOT/repo` hoje em `a1928d8`/`1f1ae81`; um rebuild sem `--worktree` compila o código integrado (incluindo `p3_*`, `-DRGDS_P3_KMS=1`, `-mtune=cortex-a55`, shader exact) e o rotula/registra como referência de baseline no link report; a comparação baseline×experimental deixa de ter sentido. Além disso, `Makefile.native` exige que exista um diretório irmão `../sdk/libdrm` (não há fallback/documentação no Makefile); um checkout/arquivo fora de `/home/luiz/dev/oot-rgds-phase3` falha em `#include <xf86drm.h>`.
- **Correção/teste:** em `build-reference.sh`, exigir worktree explícito ou fazer checkout/worktree de `187bb92` (verificar `git rev-parse HEAD` == baseline e falhar se não); em `Makefile.native`, tornar `PHASE3_LIBDRM_INC` configurável e testar existência de `xf86drm.h`/`include/drm` (ou empacotar/declarar SDK), e permitir desligar módulos/KMS em builds baseline se aplicável; adicionar check ao script de referência.
- **Veredito:** **Confirmado — tooling de build/proveniência incorreto fora do workspace.**

### R3-15 — Áudio: com telemetria desligada, window de diagnóstico informa deltas de sinal zero em vez de indisponível

- **Severidade:** Baixa (métrica enganosa; não altera PCM/queue).
- **Local:** `port/banana_audio.c:129-139,156` (com `telemetry=0`, não incrementa `signal_total.generated/queued`), `:172-179` (`observe_queue` retorna 0 cedo), `port/runtime_telemetry.c:202-206,345-349` (chama `rgds_p3_diag_audio_window` também com telemetria off), `port/p3_diag.c:1196-1254` (emite deltas/peaks), commit `a1928d8`.
- **Evidência/contraexemplo:** em `RGDS_P3_PROFILE=diagnostic` com `RGDS_P3_TELEMETRY=0` (permitido: diag liga por perfil, telemetria off silencia logs), `Port3ds_AudioSubmit` continua enfileirando PCM mas `signal_total.generated.frames/queued.frames` ficam 0; o JSONL `audio.jsonl` emite `signal_generated_frames_delta:0`, `signal_queued_frames_delta:0`, `queue_samples:0` como se o áudio não tivesse sido gerado/observado. `tests/p3_audio_telemetry_fixture.c` só verifica ausência de logs e contadores de queue, não interpreta o JSONL nesse estado.
- **Correção/teste:** manter contagem separada de frames gerados/enfileirados sem scan de amostras (ou marcar `signal_available=false`/campos `null` quando telemetria off) e refletir isso no schema/analyzer; teste que `diagnostic` + `TELEMETRY=0` não reporta zeros falsos.
- **Veredito:** **Confirmado — inconsistência de telemetria/observabilidade.**

### R3-16 — Testes insuficientes: stubs mascaram os bugs acima e UBSan global não cobre os módulos novos

- **Severidade:** Baixa (qualidade/regressão; explica por que a integração passou nos gates atuais).
- **Local:** `tests/p3_kms_fixture.c:14` (`SDL_LoadFunction` sempre `NULL`, nenhum `p3_kms_open`), `tests/p3_kms_display_fixture.c:73,139,208` (mock de `rgds_gles_presentation_epoch` que incrementa manualmente; `p3_kms` mockado), `tools/phase3/kms_check.sh:33-45,51-60` (compila/roda só pure helpers/mocks), `tests/p3_present_fixture.c:249-285` (só `crtc_index` 0..2), `tests/p3_present_scanout_fixture.c:147-150` (só `colors` válidos), `tools/phase3/test_diag.sh:8-14` (`-O0`, sem ASan/UBSan), `Makefile:224,337-349` (`test-sanitizers` só baseline: clock/identity/audio-clock/settings/agent5; não cobre `p3_diag/p3_kms/p3_present/p3_pass_census`), commit `a1928d8` (+ `tests/phase3_lifecycle_fixture.py` em HEAD `1f1ae81` suprime `-Wno-format-truncation` para `p3_diag.c`).
- **Evidência/contraexemplo:** os fixtures atuais PASS mesmo com R3-01, R3-02, R3-04, R3-05, R3-06, R3-07, R3-11 e R3-13 presentes; os contraexemplos deste relatório só falharam quando construí um stub que registra nomes de símbolos/simula `p3_kms_open`, um pipe DRM, um `colors={valid,0}`, um `crtc_index=40` etc. A supressão de warning em `phase3_lifecycle_fixture.py` aceita um caminho de build que falha sob `-O2 -Werror`.
- **Correção/teste:** incorporar as sondas como fixtures permanentes (loader de símbolos reais, falha de open preservando FDs 0..2, menu epoch sem bump manual, rollback de lower com cor inválida, UBSan de `read_events` com eventos atípicos, `snprintf`/data_dir longo com compilação `-O2 -Werror`, `RGDS_P3_TEXTURE_CONST` vs `SHADER_EXACT`); incluir os módulos novos em `test-sanitizers` e remover `-Wno-format-truncation`; adicionar checagem de glibc/interp/ISA no verificador (R3-03).
- **Veredito:** **Confirmado — lacuna de cobertura relevante.**

### R3-17 — `rgds_display_present_lower` sempre retorna 1, inclusive em falha ou backend inativo

- **Severidade:** Baixa (contrato de erro; chamadas atuais ignoram retorno e retentam por `kms_lower_dirty`, mas o retorno engana consumidores futuros).
- **Local:** `port/platform_display.c:303-318` (`return 1` fixo; ignora resultado de `p3_kms_present_lower`), `port/p3_kms.c:1394-1396` (`if(!k || !k->active) return 1`), `port/platform_display.h:54`, commit `a1928d8`.
- **Evidência/contraexemplo:** com `kms_lower_dirty=1` e `p3_kms_present_lower` retornando 0 (busy/timeout/rejected), `rgds_display_present_lower` marca `dirty=1` mas retorna 1; `tests/p3_kms_display_fixture.c:191-195` até **exige** esse retorno 1. Se `k` está inativo/suspenso, `p3_kms_present_lower` retorna 1 e o wrapper limpa `dirty`, podendo descartar a atualização (o contrato de `p3_kms_present_lower` diz 0 nesses casos; o caso `!active` retornando 1 é inconsistente). Callers `banana_platform.c:234,271,303,411,505,515` ignoram o retorno.
- **Correção/teste:** retornar 0 quando o flip não foi submetido/retenção ocorrer e nunca limpar `dirty` se inativo; atualizar chamadores/teste para distinguir “retido para retry” de “apresentado”; documentar a semântica no header.
- **Veredito:** **Confirmado — contrato de erro inconsistente; baixa.**

---

## 4. Observações de ARM64/ABI/UB já verificadas como OK

- **`-march=armv8-a -mtune=cortex-a55`** aplicado a `GAME_FLAGS`/`HOST_FLAGS` no build experimental (`logs/build-experimental-...135731.log`); objetos dos módulos novos continuam AArch64 base sem `ldadd/cas/swp/sdot/udot/fcmla/crc32`; ABI de ponteiros/estruturas não mudou no alvo (os typedefs EGL/GBM de `p3_kms.c` correspondem ao LP64 AArch64; porém o carregador de símbolos está errado — R3-01).
- **Handlers/formatos:** `-Wall -Wextra -Werror` não apontou format/varargs nos módulos revistos, exceto `format-truncation` de R3-08; `p3_pass_census` e `p3_profile` passam `-std=c11 -pedantic-errors`; `%llu`/cast `unsigned long long` e `%u`/`size_t` estão coerentes nas funções de log revistas.
- **Single-owner/threading:** o estado global `g` de `p3_diag` e `p3_pass_census`, os pools de `p3_present`/`p3_kms` e `s` de `gfx_rgds_gles` permanecem no owner thread; não encontrei locks/atômicos faltando em chamadas concorrentes porque o desenho é single-owner. O handler de crash lê `g.active/errors_fd` sem atomics — risco teórico de sinal assíncrono, mas o desenho de um thread e a ordem de `uninstall_crash()` antes de fechar `errors_fd` em `p3_diag_stop` evitam UAF no fluxo normal.
- **FID-16/FID-05:** mudanças concentradas, sem UB/OOB novo observado; `gPauseBgFrameBuffer` separado e helpers clampados passam ASan/UBSan; `FID-05` fixture exaustivo passa (15/32 níveis divergem de floor, replicação confirmada). O status C6 de `gSunDL`/glows físicos permanece como declarado nos relatórios.

---

## 5. Parecer final

**Não aprovado como integração concluída.** Bloqueadores para aceitar o branch como “Fase III integrada com KMS opt-in funcional”:
1. **R3-01** (KMS nunca carrega libdrm/libEGL) e **R3-02** (falha de KMS fecha stdin).
2. **R3-03** (requisito glibc 2.38 e gate ABI/verificador desatualizado).
3. **R3-04** (menu KMS congela por epoch constante), além de **R3-05**, **R3-06**, **R3-07** e **R3-08**.

Os demais achados (R3-09 a R3-17) devem ser corrigidos antes de declarar robustez/“zero UB” e de confiar na campanha offline; os fixtures atuais não exercitam esses caminhos. Sugiro como ordem mínima: R3-01→R3-02→R3-06→R3-05→R3-04→R3-07→R3-03→R3-08, com os novos testes de regressão de R3-16 e recompilação AArch64 estrita + readelf do ELF final (GLIBC ≤2.34 ou limite explicitamente aceito, `PT_INTERP`, NEEDED whitelist, sem v8.2).
