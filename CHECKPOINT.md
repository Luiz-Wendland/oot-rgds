# CHECKPOINT — documentação final Phase 3

**Branch:** `p3/finaldocs` · **base integrada:** `6a83f30` · **worktree:** `work/wt-finaldocs` · **data:** 2026-12-25

## Estado retomável

- Visão consolidada: `PHASE3_README.md`; instalação de usuário: `INSTALL.md`; instalação/build Phase 3: `tools/phase3/INSTALL_PHASE3.md`; perfis: `tools/phase3/README_PHASE3.md`.
- A integração contém módulos/flags experimentais de perfis, KMS, shaders, diagnóstico e censo, além de ferramentas e fixtures host. O código KMS está integrado/compilado na configuração experimental, mas SDL continua o caminho de fallback; shader exact/textura/censo são opt-in.
- **Não existe runtime ARM64 Phase 3 final, ZIP final nem SHA final neste worktree.** Diretórios `dist/` e `work/player-integration-3/` não estão presentes. O lead deve obter runtime selado + recipe ou runtime + link receipt + strip, empacotar e validar. Placeholder obrigatório até então: `SHA-256 do ZIP final: a preencher no build final`.
- O ZIP baseline de referência não é o pacote integrado final e seus hashes não devem ser reaproveitados como hash Phase 3.
- **G6 bloqueado** por licença/proveniência/decisão humana. **G7 não executado**; nenhum teste físico, SSH ou campanha de FPS ocorreu. Não alegar 60 FPS.
- O SDK disponível tem toolchain apropriado para ABI, mas rootfs é subset v0.5.0 incompleto; não prova compatibilidade runtime completa com BananaOS v0.8.1.

## Evidências existentes

Os relatórios por frente estão em `reports/`: `PHASE3_PROFILES_AND_PACKAGING.md`, `BUILD_REPORT.md`, `GATES_G0_G7_STATUS.md`, `SDK_AND_ELF_VALIDATION.md`, `BANANAOS_COMPATIBILITY.md`, `SHADER_OPTIMIZATION_REPORT.md`, `BIFROST_ISA_COMPARISON.md`, `GLES_AND_RENDER_PASSES.md`, `DIRECT_SCANOUT_IMPLEMENTATION.md`, `INDEPENDENT_LOWER_SCREEN.md`, `DIAGNOSTICS_REPORT.md`, `FRAME_PACING_REPORT.md`, `AUDIO_OPTIMIZATION_REPORT.md`, `CPU_ARM64_REPORT.md`, `FIDELITY_REPORT.md`, `FID16_STATUS.md` e `LICENSE_AND_PROVENANCE_STATUS.md`. Relatórios de frente descrevem seus próprios worktrees/bases; conferir integração no HEAD antes de tratar cada execução como teste do candidato final.

Baseline documentada em `reports/BASELINE_REPORT.md`; auditorias estruturais do artefato de referência estão em `reports/evidence/`. Elas não substituem build/link/verify do candidato integrado final.

## Verificações nesta unidade de documentação

- PASS: quatro `tests/p3_profiles_*_fixture.py`, `tests/phase3_pass_census_fixture.py`, `python3 tools/phase3/test_shaders.py`, `bash tools/phase3/test_diag.sh`.
- `make test`: **não passou como suite completa**. Fixtures até a etapa FID-16 executaram; `tests/phase3_fid16_fixture.py` terminou com `FileNotFoundError` para `donor/src/code/z_play.c`, pois o donor não existe neste worktree. Não foi criado nem alterado donor. Reexecutar em ambiente com donor esperado e registrar resultado real.
- `git diff --check`: PASS.

## Próximas ações do lead (na ordem)

1. Receber artefatos runtime final e recipe/link receipt, confirmar procedência e source commit.
2. Rodar `tools/phase3/pack_phase3.py` e `verify_phase3_zip.py`; repetir os testes host e os gates aplicáveis na árvore integrada, registrando SKIPs/erros e relatórios.
3. Validar resultado, closure, permissões e conteúdo do ZIP; calcular SHA-256 real e preencher este checkpoint e os documentos de instalação.
4. Atualizar `IMPLEMENTATION_TRACKER.md` com commits, estados e evidências da integração e executar `tools/check_phase3_coverage.py`. (Este checkpoint de docs não modifica o tracker.)
5. Reexecutar `make test` com donor disponível, sem alterar donor de outra frente; revisar o resultado da suite.
6. Resolver G6 antes de qualquer distribuição pública. Manter G7 pendente até campanha física autorizada e evidência adequada.

## Commit desta unidade

Commit pequeno de documentação a registrar com prefixo `p3-docs-final:`. O worktree deve terminar limpo. Nenhuma alteração foi feita no repo principal, em outro worktree, donor, auditorias originais ou sistema.
