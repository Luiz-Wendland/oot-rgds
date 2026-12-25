# Validação final de SDK, ELF e ZIP — Fase III

Data: 2026-12-25 · runtime linkado em `9f0ce05`; ZIP Phase 3 experimental verificado.
Inspeção offline, sem executar no BananaOS nem acessar hardware.

## SDK e rootfs

O SDK tem toolchain AArch64 com sysroot glibc 2.41, SDL2 2.32.10 e libdrm 2.4.131.
O `sdk/rootfs` é somente subset extraído do BananaOS **v0.5.0**, incompleto; não
é o rootfs 0.8.1. Portanto a validação estática de símbolos/ABI não certifica
GLES/GBM/ALSA/loader nem runtime no firmware oficial 0.8.1.

## Runtime e ELF selado

- Runtime linkado `work/player-final-1/runtime.fixed`: 58.944.728 B, SHA-256
  `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`.
- ELF no pacote: SHA-256 `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`.
- `ET_EXEC`, ELF64 little-endian AArch64, `e_flags=0`, interpreter
  `/lib/ld-linux-aarch64.so.1`, requisito máximo glibc **2.34**.
- `DT_NEEDED`: `libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`,
  `ld-linux-aarch64.so.1`; sem RPATH/RUNPATH segundo auditoria.
- 1006 asset sections, 173 overlay spans, 1179 recipe ranges. ELF selado ROM-free
  estruturalmente; reconstrução do runtime por ROM do usuário não verificada.

## ZIP Phase 3

`dist/oot-rgds-plus-1024-phase3-experimental.zip` SHA-256
`6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`, 17.114.224 B.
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
