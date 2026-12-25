# BUILD_REPORT — build integrado final da Fase III

**Data:** 2026-12-25 · **Branch/snapshot documental:** `p3/finalreports` / `c7e7a15` · **Baseline:** `187bb92e49466f5586a6da11594ab156d599702b`.
O runtime final foi linkado em `c7e7a1574c3e2b415ad1a7e50c8057823bbc7c70`.
Este relatório reflete evidência integrada, e não os primeiros checkpoints `p3/tooling`.

## Resultado

- Build/link ARM64 ROM-free: completo offline. Runtime não selado em
  `work/player-final-2/runtime.fixed`: **58.944.728 B**, SHA-256
  `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb`.
- Comparação baseline: 58.349.312 B, SHA-256
  `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b`; delta
  **+595.416 B / +1,02%**. É tamanho em disco, não RAM nem tempo de frame.
- Build usa `-march=armv8-a -mtune=cortex-a55`; `-mtune` não prova benefício de
  ciclos no Cortex-A55. O experimento `.text` registrado é +0,60%.
- Pacote integrado: `dist/oot-rgds-plus-1024-phase3-experimental.zip`, SHA-256
  `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`.
  ELF selado: SHA-256 `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`.
- `make test-all`: `logs/final-test-all-2.log`, **RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS` no log (make test isolado: 175 PASS), 0 FAIL/ERROR**.
  Não confundir com `final-test-all.log`, execução anterior que teve falhas e foi
  seguida por correções/reexecução. PASS agregado não é validação física.
- `final-package-report.json` e `audit_compat_final_zip.json` registram pacote
  experimental, sem erros estruturais, mas `physical_test=false`,
  `runtime_reconstruction_verified=false`, `public_release_approved=false`.

## Correções de tooling e falhas históricas

Houve erro inicial de `AARCH64_CC` ausente em wrapper; foi corrigido sem alterar
os testes. A integração corrigiu gate de arquitetura, perfil/flags, diagnóstico,
verificador de ELF/ZIP e goldens (ver `acac217`, `780fd9b`, `3d5cab9`, `fcf6ca4`,
`c7e7a15`, `c7e7a15`). O log anterior `final-test-all.log` teve 3 falhas no
fidelity gate e terminou com falha do `make test-fidelity`; não o reclassificar
retroativamente como sucesso. O run mais recente é o de `final-test-all-2.log`.

## SDK, base de árvore e reprodução

A árvore nativa de referência esperada pelo contrato é `d39a497` (não a antiga
`97f23445…`). `build-reference.sh` exige checkout baseline apropriado, e não deve
compilar silenciosamente o HEAD experimental sob rótulo de referência. O SDK
local combina toolchain com glibc 2.41 e um subset de rootfs BananaOS **v0.5.0**;
este não é um rootfs 0.8.1 completo. Build/link contra SDK não certifica execução
no firmware 0.8.1.

O ZIP final aceita a ferramenta Phase 3 e `audit_compat` reconhece seu layout;
verificações registradas em `reports/evidence/final-package-report.json` e
`reports/evidence/audit_compat_final_zip.json`. A referência baseline continua
sendo `dist/oot-rgds-plus-phase3-reference.zip` (SHA-256
`acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`), não o ZIP
Phase 3 final.

## Limites

G6 permanece bloqueado por direitos/proveniência; G7 não foi executado. Não houve
execução em BananaOS, validação de reconstrução por ROM, benchmark físico, prova
de 60 FPS ou aprovação de distribuição pública. Ver `GATES_G0_G7_STATUS.md` e
`FINAL_ENGINEERING_REPORT.md`.
