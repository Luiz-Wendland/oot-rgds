# CHECKPOINT — documentação final Phase 3

**Branch:** `p3/finalreports` · **snapshot:** `501cdf5` · **baseline:** `187bb92` · **data:** 2026-12-25

## Estado final retomável

- Runtime ARM64 linkado em `9f0ce05`: 58.944.728 B, SHA-256
  `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`.
- ZIP experimental `dist/oot-rgds-plus-1024-phase3-experimental.zip`, SHA-256
  `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`; ELF selado
  SHA-256 `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`.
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
