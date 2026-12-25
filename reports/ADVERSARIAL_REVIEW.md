# Revisão adversarial integrada — R1–R10

Data: 2026-12-25. As dez revisões são avaliações independentes de snapshots
anteriores da integração e do código; este resumo distingue correção de código,
cobertura offline e validação física. Não é certificação de KMS nem licença.

## Síntese dos dez pareceres

| Revisão | Tema | Achados materiais / resultado |
|---|---|---|
| R1 | Fidelidade gráfica | KMS lower/epoch/snapshot/overlay e flags/perfis tinham discrepâncias; optimized ativava experimentos; fixtures e contratos não cobriam caminhos reais. Rejeitou promoção; aceitou apenas escopos offline delimitados. |
| R2 | Matemática e numérica | FID-05 sem oráculo externo, NaN/Inf fora do domínio, fixture de 2048 chaves circular, bypass constante com integração parcial, deltas ISA/formatting e tracker inconsistentes. |
| R3 | ARM64/memória/UB/ABI | Loader KMS e FDs, ABI/glibc, buffers alinhados, leaks/teardown, validação de geometria e cobertura dos stubs. Reprovou promoção até correção; não prova ausência global de UB. |
| R4 | GLES/Panfrost/lifecycle | Epoch, BO apagado em recovery, feedback loop, timeout, estado GL transacional, flips, censo e resume. Evidência por inspeção/mocks; C6 continua. |
| R5 | DRM/KMS | Carregamento de símbolos, fences, fechamento de FDs, snapshot não pinado e lifecycle/pending flip. Parecer “não integrável para uso físico” no snapshot avaliado. |
| R6 | Áudio/input/telemetria | Touch KMS podia aceitar gamepad e ignorar opt-out; lower dirty, telemetry/PCM claims e retry excessivo do launcher; ressalvas de lid/resume e observabilidade. |
| R7 | Metodologia/performance | Rejeitou alegações de 60 FPS/default, tracker pré-integração, gate/donor e documentação divergentes; exigiu separar modelo/ISA de medição física. |
| R8 | Integração/build/pacote | Verificador não aceitava layout Phase 3, vínculo de provenance frouxo, ABI glibc, perfis/flags e fixtures não integrados em snapshots antigos. |
| R9 | BananaOS | SDL default coerente estaticamente, mas não certificável; KMS/touch e SDK/rootfs incompleto; first-boot/patches e ordem de painéis precisavam ressalvas. |
| R10 | Licença/pacote | Quatro funções derivadas do donor sem liberação, sem licença ampla, metadados privados e arte/capturas/logs sem auditoria integral. G6 bloqueia publicação. |

## Correções e resposta após as revisões

- `acac217` e `780fd9b`: correções do KMS/lifecycle/input e fixtures relacionadas.
- `fcf6ca4`: perfis, flags e ressalvas FID-05/FID-16 alinhados.
- `3d5cab9`: verificações de ABI ELF e análise de telemetria indisponível.
- `c7e7a15`: metadados reais no diagnóstico e hardening de input/boot.
- `c7e7a15`: dependências KMS aceitas no gate de arquitetura e goldens atualizados.
- As correções de tooling/verificador/perfis e documentação foram testadas no
  `final-test-all-2.log` (RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS`, 0 FAIL/ERROR (make test isolado: 175 PASS)); o ZIP final passou
  `verify_phase3_zip.py` e `audit_compat` sem erros. Isso não fecha comportamento
  físico nem retira os limites do escopo.

## Vereditos atuais e riscos residuais

| Tópico | Veredito atual | Residual / evidência necessária |
|---|---|---|
| Default SDL e perfis | **Aprovado como configuração experimental/documentada**, não como performance | `optimized`/`reference` deixam shader exact e texture const off; `experimental_gles`/`max_experimental` ligam ambos. Não há benchmark A55/Mali. |
| KMS: load/input/lifecycle | **Corrigido em código/fixtures; ainda não aprovado fisicamente** | Hotplug, `ENODEV`/`EACCES`, reopen/recovery e comportamento com DRM real seguem C6. Revisões antigas encontraram bloqueadores; fixture final não é teste do driver. |
| Snapshot/dim/buffers | **Parcial** | Revisões apontaram snapshot `present_top` não pinado e risco de feedback loop; não afirmar snapshot/dim congelado de produção sem prova sobre a versão final do caminho real. |
| Touch/gamepad | **Parcial / C6** | Input KMS e restrição `SDL_BANANA_PANELS` dependem do firmware/dispositivos. Não prometer detecção segura universal, especialmente gamepad sem esse hint. |
| FID-05 | **Parcial, BLOCKED_EXTERNAL para oráculo** | A fixture cobre helper/replicação interna; precisa de referência externa independente com licença/proveniência e decisão sem circularidade. |
| FID-16 | **Parcial** | E/F offline; C e chamadas reais de glow/sol permanecem pendentes. `gZBuffer` não foi resolvido integralmente. |
| Shader exato | **Equivalência limitada** | Prova de domínio finito; NaN/Inf/`cw=0` estão fora. Fixture de 2048 chaves usa analisador compartilhado e é circular como oráculo independente. |
| ISA Bifrost | **Aceito como medição estática do fixture** | −40/−72/−112 instruções FS, 32 regs, 0 spills/fills; não é latência nem desempenho Mali. |
| Build/ELF/ZIP | **PASS estrutural offline** | Runtime reconstruction false; subset SDK v0.5.0, não rootfs 0.8.1 completo. Não implica compatibilidade em execução. |
| PCM | **PASS em fixture/hash no domínio testado** | Não valida ALSA, latência, underrun, suspensão ou saída física. |
| KMS C6/G7 | **Não executado** | Flips por CRTC, painéis/skew, scanout, fences, touch e suspend precisam de campanha autorizada. |
| Licença/G6 | **BLOCKED** | Quatro funções donor-derived não liberadas; sem decisão legal não há release público, mesmo com ZIP ROM-free. |

### Matriz resumida de decisão

| Área | Estado |
|---|---|
| Testes host finais | **PASS**, dentro do log/ambiente referido |
| ELF e closure do ZIP | **PASS estrutural** |
| Fidelidade global do jogo | **NÃO DEMONSTRADA** |
| KMS em hardware | **NÃO VALIDADO** |
| 1024×768/60 físico | **NÃO DEMONSTRADO** |
| G6 — licença | **BLOCKED** |
| G7 — hardware | **NEEDS_HARDWARE / NÃO EXECUTADO** |
| Release pública | **REJEITADA/BLOQUEADA nesta fase** |
