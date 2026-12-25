# Gates G0–G7 — status honesto da Fase III (docs)

**Data:** 2026-12-25 · **Base avaliada:** `187bb92e49466f5586a6da11594ab156d599702b` (worktree `p3/docs`, sem integração de mudanças de outras frentes Phase 3)
**Escopo:** consolidar evidências offline disponíveis na base e no pacote de referência, sem inventar aprovações e sem pedir teste físico. **G7 não está aprovado**; nenhum gate físico foi executado.
**Legenda de status:** **verde-offline** = critérios offline verificados nesta frente/base; **parcial** = há evidência offline mas faltam itens do gate; **aberto** = falta prova por mudança/decisão; **bloqueado** = decisão humana/licença pendente; **não executado** = campanha física futura.

## 1. Quadro-resumo

| Gate | Status | Resumo do que existe | O que falta para fechar |
|---|---|---|---|
| **G0 — Compatibilidade/base** | **parcial (offline OK na base; físico C6 pendente)** | Build AArch64 ROM-free do `187bb92` concluiu (`logs/baseline-build.log`: `BUILD_RC=0`, link unsealed `0ffc4f…`); ZIP de referência audita estruturalmente (`audit_compat` 57 checks, 0 erros; `audit_package.py` exit 0); `COMPAT-01..03` presentes no código/fixtures: marcador `panel-off` de 1/2 linhas (`port/banana_backlight.h`, `tools/run-oot-banana.sh`, `prep_ui.py`, fixtures), limpeza de `SDL_BANANA_READBACK` e hint `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1` (`port/platform_display.c`), `c48ef23`/proteções 0.8.x (Fase 1/2); ELF `DT_NEEDED` = 4 permitidos, sem RPATH/RUNPATH/Vulkan. | Reexecutar build/link/auditoria no candidato final integrado da Fase 3 e registrar hashes; confirmar em código+fixtures todos os COMPAT no candidato; validação física futura (abertura, marcador 2 linhas, joystick, zero-copy) é C6; rootfs real 0.8.1 (o SDK local é 0.5.0/incompleto). |
| **G1 — Fidelidade offline** | **parcial** | `logs/baseline-host-test.log` (base 187bb92): `make test` com **173 PASS** e sem falhas (fixtures de shader pool/material key/alpha proof/replay vertices/compositor/render targets/settings/sdl/phase3/audio/saves/prep/package boundary etc.). Fase 2 deixou matriz D1/D2 offline e `FIDELITY_CONTRACT` documentados. | Não existe alvo literal `make test-fidelity` neste branch; a matriz completa do gate (execução fresca de `shader_source_parity.py`, `p1_*`, `p110_*`, `test-donor-renderer.sh`, P6 labs `alpha_proof/material_key/replay_vertices/pool/census`, differential main×exp byte-a-byte 48 imagens, fuzz/property/golden hashes, PCM hash) **não está re-executada nem com log anexado nesta frente Phase 3**; rodar no candidato integrado sem afrouxar tolerâncias. |
| **G2 — Equivalência da mudança (D1/D2)** | **aberto** | Existem provas D1/D2 pontuais da Fase 2 (ex.: enumerações de domínio, clamps, alpha proof 265.472 casos, 24.578 pares de material) e fixtures baseline verdes. | Nenhuma mudança implementada nas outras frentes Phase 3 foi auditada neste worktree (base 187bb92 limpa); cada mudança precisa de D1 e/ou D2 (RGBA8/D24 byte-exato) nas fixtures/cenas aplicáveis, restrições do `FIDELITY_CONTRACT` §6, D5 no compilador real quando couber e documentação de custo (variantes/memória/compilação/sync). Sem prova: flag off/rejeitar. |
| **G3 — Ordem/efeitos/determinismo** | **parcial** | Fixtures baseline de `replay_state/replay_record/compositor/render_targets` passam; `baseline-host-test.log` registra replay diferencial (39 calls/6 draws), 1.200 records/3.600 poses, abort cleanup, ordenação/limites de compositor, save/reload e context loss/resume. | Para cada mudança Phase 3: hash de sequência de draws/batches/passes/clears/estado; golden replay N vezes; pausa/preview/logo/transições; abort/resume/context-loss no candidato; não há log/hash de sequência comparativo do candidato Phase 3 final. |
| **G4 — Áudio/threading/suspend** | **parcial** | `baseline-host-test.log`: `runtime_audio_fixture`, `audio_pump_clock_fixture`, `phase3_fixture` (suspend/resume, remap/deadzone/sensibilidade, ocarina latch, canais de áudio), `logic_trace_timing_fixture`, `phase5_saves_fixture` PASS; PCM16 32 kHz em dummy driver; fila/clock/token cobertos em fixtures. | Falta **hash PCM bit-idêntico** documentado para as mudanças Phase 3 (envelopes/ADPCM/soundfont/endianness/silêncio/ativo) e um gate explícito de fila/clock/token no candidato; suspend/resume/áudio audível/drops/underrun físicos são C6 (não executar agora). |
| **G5 — Build/estática/proibições** | **parcial (offline OK na base; revisão do candidato pendente)** | Build AArch64 Bootlin/sysroot passou (`BUILD_RC=0`); ELF do ZIP validado (`audit_compat`: ELF64 AArch64 EXEC, interp correto, NEEDED só 4 permitidos, sem RPATH/RUNPATH/TEXTREL/Vulkan, sem debug/host paths, GLIBC máx 2.34 ≤ 2.41, 50 imports SDL resolvidos, 149 fortes resolvidos, `e_flags=0` base AArch64/Cortex-A55), `objdump` SDK reconhece AArch64; greps NO-GO em `port/*.c/*.h` sem Vulkan/compute/SSBO/`glFinish`/`glFlush`/fences/card0 fixo/writeback/syncobj/async flip/`GL_LINEAR`/VOP2 scaler (`reports/evidence/g5_static_greps.txt`). | Reexecutar build no candidato integrado e reauditar ELF/rootfs/ZIP; revisar diffs das outras frentes contra a lista de proibições (Vulkan, compute/SSBO obrigatório, mediump, `glFinish/glFlush/fences` hot path, `card0` fixo, dois donos, writeback/syncobj/async flip, bilinear VOP2, reorder/merge, cover/prepass); documentar flags/defaults; confirmar rootfs real 0.8.1 (SDK local é 0.5.0/incompleto; toolchain glibc 2.41 confere). |
| **G6 — Licença/proveniência** | **bloqueado** | `LICENSE` não é licença ampla; LIC-01..08 abertos; 4 funções compiladas “not cleared”; contratos com `public_release_approved:false`; arte/capturas e logs privados; `ROM-free ≠ licença`. ZIP atual omite ROM/art/logs/libs, inclui notices, mas não `LICENSE`. | Decisão humana de licença do conjunto; matriz origem/licença; resolver/substituir 4 funções; aprovar/regenerar contratos privados; remover/autorizar arte/capturas; triagem de privacidade de logs; completar avisos (stb, zlib SDL2 se redistribuída, Dobra, donor); incluir `LICENSE`/aviso adequado se decidido. Ver `LICENSE_AND_PROVENANCE_STATUS.md`. |
| **G7 — Decisão de promoção física** | **não executado / pendente (C6/D6/D7)** | Nenhum teste físico, SSH, flip timestamp por CRTC ou campanha autorizada executado; não há alegação de 60 Hz/1024×768 físico. Histórico C1 da Fase 2 fica como evidência histórica, não certificação deste candidato. | Campanha física futura pareada/autorizada: 60 imagens distintas/s medidas por `DRM_EVENT_FLIP_COMPLETE`/flip por CRTC (não `host_swap_hz`), 3 poses genuínas/20 Hz, duas telas/input/touch/suspend/áudio, fidelidade pixel/D24/áudio, térmica/clock sustentado >5–10 min; sem isso, manter flags/experimento e **não aprovar G7**. |

## 2. O que é C6 (hipótese empírica dependente do aparelho)

C6 é tudo que só o RG DS Plus / BananaOS físico pode responder; nenhum item abaixo foi testado e nenhum deve ser tratado como Fato/ganho:

- **Compatibilidade 0.8.1 no aparelho:** `run-port` com marcador de 2 linhas, `panel_follow`, foco/joystick com SDL 0004, touch 0003, zero-copy ativo (`SDL_BANANA_READBACK` ausente), cache Mesa hit/miss, comportamento no plus real (e no RG DS original, se aplicável).
- **Scanout/apresentação:** `DRM_EVENT_FLIP_COMPLETE` por CRTC, 60 imagens distintas/s reais a 1024×768, latência de flip, sincronia/skew entre VPs (patch VOP2 não aplicado; 6–8 ms são hipótese), AFBC/modifier real do GBM, `EGL_EXT_buffer_age`/damage, `IN_FENCE_FD`, `REFLECT_Y` vs `ROTATE_0`.
- **GPU/memória:** custo real de composição (C), overdraw (F), `K_eff/u`, taps/filtros/cache miss/linha de cache, banda/DDR sustentada, 1 GB nominal (`MemTotal`/PSS/BOs), clock/térmica sustentada (>5–10 min), 3 poses completas a 1024.
- **KMS/lower:** backend KMS direto com BOs/CRTCs independentes e fallback SDL; DRM master/lease/input evdev/touch/suspend/retorno ao menu; lower dirty/event e gate temporal (`flip_top−flip_bottom`); RGA desligado; VOP2 BIC/BIL não serve nearest.
- **Áudio/lifecycle:** latência/underrun, fila ALSA 32 kHz/EQ, suspend/resume com flip pendente, backlight, drop de áudio; entrada física/remap/touch.
- **Licença/física não se confundem:** G6 é decisão humana/documental; G7 é campanha física futura; nenhum ganho offline (C2/C3/D3/D4) promove default ou 60 Hz.

## 3. Evidências e comandos por gate

### G0
- `logs/baseline-build.log` (workspace): linhas finais `Source-only object audit: 766 code objects; 175 inline; 173 overlay reservations`, `Source-only full ARM64 link verified (unsealed): 0ffc…`, `BUILD_RC=0`.
- `reference/baseline-player/link-report.json`: `source_commit=187bb92…`, `runtime_sha256=0ffc…`, `runtime_bytes=58349312`, `runtime_reconstruction_verified=false`, `package_approved=false`, `physical_test=false`.
- `reports/evidence/audit_compat_reference_zip.json`: checks `elf64_aarch64`, `interpreter`, `needed_allowlist`, `no_rpath_runpath`, `sdl_symbols_exported_by_rootfs_libSDL2`, `strong_symbols_resolve_in_sdk`, `glibc_requirements_satisfied`, `boot_trust_sealed`, `recipe_ranges_closure`, `zip_exact_closure` — todos pass; aviso só `license_file_included`.
- Código COMPAT: `port/banana_backlight.h` (parser 1/2 linhas), `port/platform_display.c` (clear readback/hint), `tools/run-oot-banana.sh`, `tools/prep_ui.py`; fixtures `tests/banana_backlight_fixture.c`, `tests/prep_ui_fixture.py`, `tests/sdl_fixture.c`; log `baseline-host-test.log` PASS.
- Comando reproduzível: `python3 tools/phase3/audit_compat.py /home/luiz/dev/oot-rgds-phase3/dist/oot-rgds-plus-phase3-reference.zip --sdk /home/luiz/dev/oot-rgds-phase3/sdk --json-out reports/evidence/audit_compat_reference_zip.json --md-out reports/evidence/audit_compat_reference_zip.md`.

### G1
- `logs/baseline-host-test.log`: 173 linhas `PASS`; inclui `shader_pool`, `material_key`, `alpha_proof` (265.472 casos), `replay_vertices`, `compositor`, `render_targets`, `native_audit` etc.; não há `shader_source_parity.py`, `test-donor-renderer.sh`, `p110_*`, differential main×exp 48 imagens nem hash PCM nesse log.
- `Makefile` deste branch não define `test-fidelity` (o nome é critério conceitual do roadmap); o workflow `native-monolith.yml`/`p1-donor-visual.yml` tem passos separados para parity/donor visual.
- Para fechar: rodar no candidato integrado a matriz G1 e anexar logs/hashes (sem tolerância afrouxada).

### G2
- Estado: base limpa `187bb92` sem mudanças das outras frentes; nenhum D1/D2 novo avaliado nesta frente.
- Referências de critério: `FIDELITY_CONTRACT.md` §6/§7, `FIDELITY_AND_EQUIVALENCE.md`, `IMPLEMENTATION_ROADMAP.md` §11.1; `make test` base não substitui D1/D2 por mudança.

### G3
- `logs/baseline-host-test.log`: replay diferencial 39 calls vs 180, 6 vs 9 draws, pixels idênticos; 1.200 records/3.600 poses/2.400 retires; abort cleanup; compositor dirty rows; context loss/resume; save session/PI address ownership; phase1 prep fixtures. Ainda falta hash de sequência/golden replay N no candidato Phase 3.

### G4
- `logs/baseline-host-test.log`: `runtime_audio_fixture`, `audio_pump_clock_fixture` (20/30/60 Hz, 240 ms swap stall, overload/recovery, lead cap 4 ms), `phase3_fixture` (suspend/resume, áudio paused/flushed/resync, canais independentes), `logic_trace_timing_fixture`, `phase5_saves_fixture`; PCM16 estéreo 32 kHz dummy driver.
- Falta hash PCM bit-idêntico e validação física C6.

### G5
- `logs/baseline-build.log` `BUILD_RC=0`; `reports/evidence/audit_compat_reference_zip.json` checks de ELF/dinâmico/glibc/símbolos/`objdump`; `reports/evidence/elf_tools_readelf_file_nm_objdump.txt` (readelf/file/nm/objdump SDK); `reports/evidence/g5_static_greps.txt` (sem hits de proibições no `port/` base); `reports/evidence/sdk_rootfs_provenance.txt` (SDK/rootfs incompleto).
- Falta reauditar o candidato Phase 3 integrado e revisar diffs das frentes; rootfs real 0.8.1.

### G6
- Ver `reports/LICENSE_AND_PROVENANCE_STATUS.md` (tabela LIC-01..08, evidências e recomendações); `reports/evidence/audit_compat_reference_zip.json` (`safety`, `license_file_included: warn`); `docs/development/native-monolith.md:788-822`; `contracts/romfree-*.provenance.json`.

### G7
- Não executado. Nenhum comando físico foi rodado; nenhum SSH. Critérios futuros em `FIDELITY_CONTRACT.md` §7, `KNOWN_UNKNOWNS.md`, `IMPLEMENTATION_ROADMAP.md` §11.1; **não pedir teste físico agora** e **não marcar aprovado**.

## 4. Conclusão de gate

- **G0–G5: parciais/verdes apenas offline na base 187bb92; não há gate fechado para promoção do candidato Phase 3 final** porque as mudanças das outras frentes não foram integradas/validadas aqui e faltam execuções G1/G2/G3/G4/G5 específicas do candidato.
- **G6: bloqueado** (decisão humana; nenhum release público).
- **G7: não executado** (física futura, sujeita a autorização).
- **C6** permanece o conjunto de hipóteses de aparelho listado na §2; nada offline aqui pode ser apresentado como FPS, ganho de GPU ou aprovação física.
