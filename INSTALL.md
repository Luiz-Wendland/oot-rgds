# Instalação — Phase 3 experimental

ZIP experimental verificado: `dist/oot-rgds-plus-1024-phase3-experimental.zip`

**SHA-256:** `d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`

Este artefato é experimental e a revisão de licença/proveniência (G6) continua
aberta. A matriz física de benchmark 18/18 foi executada no RG DS Plus com
BananaOS 0.8.1; a checklist visual/manual dedicada e o oráculo externo FID-05
seguem pendentes. O ZIP baseline de referência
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

Limites: ELF/ZIP passaram auditoria estática; runtime reconstruction permanece
false; o teste físico do benchmark foi em RG DS Plus / BananaOS 0.8.1, mas
NÃO representa FPS físico medido no painel nem certifica 60 FPS (1024×768/60
ficou em 11,36–13,53 Hz de lógica). Consulte `PHASE3_README.md`,
`reports/PHYSICAL_BENCHMARK_REPORT.md` e `reports/GATES_G0_G7_STATUS.md`.
