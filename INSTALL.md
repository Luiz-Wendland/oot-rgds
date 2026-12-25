# Instalação — Phase 3 experimental

Este repositório é código e documentação da branch experimental. **Ainda não contém o ZIP/runtime Phase 3 final para instalar.** O hash do pacote final será preenchido depois do empacotamento: `a preencher no build final`. Não use o ZIP baseline de referência como substituto.

Quando o lead gerar e verificar `oot-rgds-plus-1024-phase3-experimental.zip`:

1. Feche o jogo e faça backup independente da instalação estável `oot-rgds-plus/`, incluindo ROM, saves e `oot-rgds-native/`.
2. Extraia o ZIP no diretório Ports do BananaOS, mantendo os seis launchers junto de `oot-rgds-plus-1024-phase3/`.
3. Forneça sua ROM compatível localmente como `oot-rgds-plus-1024-phase3/baserom.z64`. A ROM não faz parte do pacote.
4. Inicie `Ocarina of Time - Optimized 1024` para o perfil recomendado. Consulte `tools/phase3/README_PHASE3.md` para Reference 1024, Experimental GLES, Direct KMS, Max Experimental e Diagnostic.

A pasta estável não deve ser escrita. Na primeira execução, dados estáveis regulares podem ser copiados para a árvore experimental se esta ainda não tiver saves/config; dados experimentais preexistentes não são substituídos. Para rollback, encerre o jogo e use o launcher estável. Não execute duas instâncias sobre o mesmo diretório de dados. Nunca envie ROM, saves, cache, credenciais ou a pasta de dados completa.

Detalhes sobre preparação/ROM, coexistência, rollback, build e verificação: `tools/phase3/INSTALL_PHASE3.md`. Estado técnico e limitações: `PHASE3_README.md`.

**Limitações:** G6 está bloqueado por licença/proveniência; G7 não foi executado. O alvo 1024×768/60 Hz não é uma alegação de 60 FPS físico. A compatibilidade de runtime com BananaOS v0.8.1 e o primeiro boot no aparelho ainda precisam das verificações descritas nos relatórios.
