# Instalação — Phase 3 experimental

ZIP experimental verificado: `dist/oot-rgds-plus-1024-phase3-experimental.zip`

**SHA-256:** `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`

Este artefato é experimental e não tem aprovação pública. G6 está bloqueado por
licença/proveniência e G7 não foi executado. O ZIP baseline de referência
(`acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`) não é substituto.

1. Feche o jogo e faça backup independente da instalação estável `oot-rgds-plus/`.
2. Extraia o ZIP no diretório Ports, mantendo os seis launchers junto de
   `oot-rgds-plus-1024-phase3/`.
3. Forneça ROM compatível local em `oot-rgds-plus-1024-phase3/baserom.z64`; não
   está incluída no pacote.
4. Para avaliação inicial, use `Ocarina of Time - Optimized 1024.sh` (SDL, flags
   shader/textura/KMS off). Não representa desempenho certificado.

A árvore estável não deve ser escrita. A semeadura inicial de dados é descrita em
`tools/phase3/INSTALL_PHASE3.md`; dados experimentais existentes não são
sobrescritos. Rollback: feche o jogo e use o launcher estável. Não sincronize saves
experimental de volta automaticamente nem execute duas instâncias no mesmo diretório.

Limites: ELF/ZIP passaram auditoria estática, mas runtime reconstruction permanece
false; SDK rootfs é subset v0.5.0, não rootfs 0.8.1 real; nenhum hardware/SSH foi
utilizado. Não alegar 60 FPS. Consulte `PHASE3_README.md` e `reports/GATES_G0_G7_STATUS.md`.
