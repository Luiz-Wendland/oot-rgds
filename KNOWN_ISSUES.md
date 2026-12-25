# Known issues — Fase III integrada

Atualizado para snapshot `501cdf5` (2026-12-25). Os testes e auditorias são offline;
nenhum hardware, SSH ou rede foi usado.

1. **G6 bloqueado:** direitos/proveniência não resolvidos; quatro funções derivadas
   do donor sem liberação e sem licença ampla. ROM-free não equivale a permissão.
2. **G7 não executado:** nenhuma campanha física, flip por CRTC ou medida de 60
   imagens distintas/s. Sem claim de 60 FPS.
3. **Rootfs incompleto:** SDK usa subset BananaOS v0.5.0; ELF máximo GLIBC 2.34 é
   evidência estática e não certifica execução em rootfs 0.8.1.
4. **Runtime reconstruction:** contrato do pacote informa `false`; ROM do usuário
   não foi usada para demonstrar reconstrução.
5. **KMS residual:** apesar de correções e fixtures offline, hotplug, `ENODEV`/
   `EACCES`, recovery/resume e DRM real seguem por validar. Snapshot/dim pinado em
   produção não está demonstrado; evitar alegar repaint/fidelidade completa.
6. **Input:** não prometer que todos os gamepads são separados corretamente do
   touchscreen nem que `SDL_BANANA_PANELS` existe em todos os ambientes.
7. **Fidelidade:** FID-05 ainda depende de oráculo externo independente/licenciado;
   FID-16 E/F têm teste offline, mas C e glows/sol em cenas reais permanecem abertos.
8. **Shader exato:** domínio não finito (NaN/Inf/`cw=0`) não provado; o teste de
   2048 chaves não é oráculo independente porque compartilha analisador.
9. **Performance:** Bifrost ISA, `ActiveTexture`, tamanhos e modelos não são tempos
   ou FPS. Pass census fixture não mede cenas retail.
10. **ZIP experimental:** estruturalmente auditado, mas não é release público.
    SHA-256 `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`.

Ver `reports/ADVERSARIAL_REVIEW.md`, `reports/GATES_G0_G7_STATUS.md` e
`reports/FINAL_ENGINEERING_REPORT.md` para matriz completa e rollback.
