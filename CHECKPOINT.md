# CHECKPOINT — documentação final Phase 3

**Branch:** `p3/finalreports` · **snapshot:** `c7e7a15` · **baseline:** `187bb92` · **data:** 2026-12-25

## Estado final retomável

- Runtime ARM64 linkado em `c7e7a15`: 58.944.728 B, SHA-256
  `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb`.
- ZIP experimental `dist/oot-rgds-plus-1024-phase3-experimental.zip`, SHA-256
  `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`; ELF selado
  SHA-256 `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`.
- `make test-all`: RC=0; gate 42 PASS/0 FAIL/0 SKIP; 329 linhas `PASS` no log (make test isolado: 175 PASS), 0 FAIL/ERROR em `logs/final-test-all-2.log`.
  Execução anterior `final-test-all.log` contém falhas históricas corrigidas; não
  misturar seus resultados com o log final.
- ZIP final passou auditoria estrutural, mas `runtime_reconstruction_verified=false`,
  `physical_test=false`, `public_release_approved=false`. G6 **BLOCKED**, G7
  **NEEDS_HARDWARE / NÃO EXECUTADO**.
- SDK rootfs é subset v0.5.0 incompleto, não valida rootfs 0.8.1 real.

## Documentos principais

`PHASE3_README.md`, `INSTALL.md`, `tools/phase3/INSTALL_PHASE3.md`,
`tools/phase3/README_PHASE3.md`; resultado e respostas 1–35 em
`reports/FINAL_ENGINEERING_REPORT.md`; revisão R1–R10 em
`reports/ADVERSARIAL_REVIEW.md`; gates em `reports/GATES_G0_G7_STATUS.md`.

## Rollback e próximo passo

Uso experimental: encerrar o jogo e voltar ao launcher estável; não sobrescrever
saves/config experimentais e não sincronizar automaticamente. Nenhum teste físico
foi feito. Antes de qualquer distribuição, resolver G6; teste físico futuro depende
de autorização explícita e precisa registrar flips/poses e os demais critérios G7.
