# Gates G0–G7 — estado final integrado

Data: 2026-12-25 · snapshot documental `501cdf5` · baseline `187bb92e49466f5586a6da11594ab156d599702b`.
O runtime linkado é de `9f0ce05`; há resultado final offline e pacote experimental.
Não houve hardware, SSH ou campanha física.

| Gate | Estado | Evidência / falta |
|---|---|---|
| G0 — compatibilidade/base | **Parcial, offline estrutural** | ELF/ZIP Phase 3 auditados sem erros (`audit_compat_final_zip.json`); SDK rootfs subset v0.5.0, sem certificação de rootfs 0.8.1 nem execução no aparelho. |
| G1 — fidelidade offline | **Parcial; suite final host PASS** | `final-test-all-2.log`: RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS`, 0 FAIL/ERROR (make test isolado: 175 PASS). Fixtures são escopos delimitados e não cobrem todas as cenas/estados/ROM. |
| G2 — equivalência | **Parcial** | Há paridade/fixtures byte e pixel em domínios definidos; shader/texture e mudanças integradas não têm equivalência universal ou Mali física. FID-05 depende de oráculo externo; FID-16 C permanece aberta. |
| G3 — ordem/determinismo | **Parcial** | Golden/pass-census/lifecycle fixtures recentes passam no log final; não é prova de toda cena, persistência longa ou backend DRM real. |
| G4 — áudio/threading/suspend | **Parcial offline** | PCM hash fixture e testes de scheduling passam no escopo local. ALSA audível, underruns, suspend/resume e latência física não testados. |
| G5 — build/estática/proibições | **Parcial, build e pacote estrutural PASS** | Runtime ARM64, ELF selado, `NEEDED`/glibc e ZIP auditados; rootfs real, reconstrução e execução continuam pendentes. |
| G6 — licença/proveniência | **BLOCKED** | Quatro funções donor-derived sem autorização clara, licença ampla ausente e pendências de provenance/arte/logs. ROM-free não concede direitos. |
| G7 — promoção física | **NEEDS_HARDWARE / NÃO EXECUTADO** | Sem flips por CRTC, hardware, touch, telas, estabilidade térmica ou medida de 60 imagens distintas/s. |

## Identidade de artefatos

- Runtime linkado, não selado: 58.944.728 B, SHA-256
  `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`.
- ELF selado: `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`.
- ZIP Phase 3: `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`.
- Contrato: `physical_test=false`, `runtime_reconstruction_verified=false`,
  `public_release_approved=false`.

## C6 / G7 — ainda não demonstrado

É necessário hardware para confirmar: DRM master/CRTC/plane/BO/fences, flips
completos e distintos, 20 Hz/3 poses, sincronismo/skew, orientação e pixels dos
dois painéis, touch/input, hotplug, suspensão/retomada, compatibilidade do rootfs
0.8.1, shader/Panfrost, custo GPU/banda/cache, áudio audível e estabilidade
sustentada. `host_swap_hz`, mocks e modelos D4 não substituem flips físicos.

## Conclusão

Nenhum gate autoriza release público ou alegação de 60 FPS. A próxima etapa é
fechar G6 por decisão de direitos, validar rootfs/execução quando autorizado e
conduzir G7 pareado e reproduzível. Manter KMS e shader/textura como opt-in.
