# Validação final de SDK, ELF e ZIP — Fase III

Data: 2026-12-25 · runtime linkado em `c7e7a15`; ZIP Phase 3 experimental verificado.
Inspeção offline, sem executar no BananaOS nem acessar hardware.

## SDK e rootfs

O SDK tem toolchain AArch64 com sysroot glibc 2.41, SDL2 2.32.10 e libdrm 2.4.131.
O `sdk/rootfs` é somente subset extraído do BananaOS **v0.5.0**, incompleto; não
é o rootfs 0.8.1. Portanto a validação estática de símbolos/ABI não certifica
GLES/GBM/ALSA/loader nem runtime no firmware oficial 0.8.1.

## Runtime e ELF selado

- Runtime linkado `work/player-final-2/runtime.fixed`: 58.944.728 B, SHA-256
  `eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb`.
- ELF no pacote: SHA-256 `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`.
- `ET_EXEC`, ELF64 little-endian AArch64, `e_flags=0`, interpreter
  `/lib/ld-linux-aarch64.so.1`, requisito máximo glibc **2.34**.
- `DT_NEEDED`: `libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`,
  `ld-linux-aarch64.so.1`; sem RPATH/RUNPATH segundo auditoria.
- 1006 asset sections, 173 overlay spans, 1179 recipe ranges. ELF selado ROM-free
  estruturalmente; reconstrução do runtime por ROM do usuário não verificada.

## ZIP Phase 3

`dist/oot-rgds-plus-1024-phase3-experimental.zip` SHA-256
`d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`, 17.114.875 B.
`final-package-report.json` registra `phase3_archive_verified`; auditoria de
compatibilidade final não tem erros. ZIP experimental não é release aprovado:
`public_release_approved=false`, `physical_test=false`.

O ZIP de referência legado `dist/oot-rgds-plus-phase3-reference.zip` tem SHA-256
`acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`; seu layout
é referência baseline de `187bb92`, não deve ser instalado como Phase 3.

## Limites e reprodução

`audit_compat.py` aceita ZIP Phase 3 e sua closure/ELF é avaliada pelo verificador
Phase 3. Comandos locais documentados em `FINAL_ENGINEERING_REPORT.md`. Build e
link foram realizados offline. Não houve primeiro boot, rootfs real 0.8.1,
reconstrução com ROM, teste físico ou validação de G6/G7.
