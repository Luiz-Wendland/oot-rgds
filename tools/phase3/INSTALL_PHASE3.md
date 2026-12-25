# Instalação e build do pacote experimental Phase 3

## Estado do artefato

ZIP Phase 3 experimental disponível em `dist/oot-rgds-plus-1024-phase3-experimental.zip`; os SHA-256 finais do ZIP, do ELF selado e do runtime ficam registrados nos relatórios de build/evidência e em `SHA256SUMS` (hashes do próprio pacote não podem ficar dentro dele). O ZIP de referência (`acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`) é baseline e não é o candidato Phase 3.

## Instalação no BananaOS Ports (pacote experimental existente)

1. Feche o jogo. Faça backup independente da pasta estável `oot-rgds-plus/`, incluindo ROM, saves e `oot-rgds-native/`.
2. Extraia `oot-rgds-plus-1024-phase3-experimental.zip` no diretório Ports. Mantenha os seis launchers ao lado de `oot-rgds-plus-1024-phase3/`.
3. Coloque sua ROM N64 USA 1.0 compatível (`baserom.z64`) em `oot-rgds-plus-1024-phase3/`. O pacote não deve carregar ROM, save ou cache.
4. Inicie pelo Ports **Ocarina of Time - Optimized 1024** para a configuração recomendada. O primeiro preparo requer energia estável; não requer SDK/compiler/rede no aparelho.

Launchers incluídos:

```text
Ocarina of Time - Reference 1024.sh
Ocarina of Time - Optimized 1024.sh
Ocarina of Time - Experimental GLES.sh
Ocarina of Time - Direct KMS.sh
Ocarina of Time - Max Experimental.sh
Ocarina of Time - Diagnostic.sh
oot-rgds-plus-1024-phase3/
```

## Coexistência, saves e rollback

O launcher recusa caminhos/aliases inesperados e mantém a árvore estável sem escrita. No primeiro uso, se o diretório experimental não tiver configuração/save, saves regulares e `config/options.txt` da árvore estável podem ser copiados para o espaço experimental com verificação/rollback; uma instalação experimental já usada nunca é sobrescrita por essa semeadura. Configurações existentes prevalecem sobre os novos defaults. Não compartilhe saves entre duas instâncias simultâneas.

Rollback: encerre o jogo normalmente e abra o launcher estável. Para remover a experiência, faça primeiro backup dos dados experimentais; não apague saves para consertar cache. Save canônico: `oot-rgds-native/saves/oot-native.sram`; imagem ativa: `oot-rgds-native/oot-native.sram`.

ROM ausente, incompatível ou inválida deve ser tratada pela UI de preparação. Um cache inválido pode ser reconstruído somente após validar ROM; falha de ROM não deve sobrescrever cache nem saves.

## Build, empacotamento e verificação (host)

Use um checkout experimental e donor limpo/pinado separado. Leia `reports/BUILD_REPORT.md`, `reports/INTEGRATION_FLAGS.md` e `DECISIONS.md` antes de usar `--clean`. Exemplo para o artefato final:

```bash
python3 tools/phase3/pack_phase3.py \
  --runtime /path/to/final-runtime.fixed \
  --link-report /path/to/final-link-report.json \
  --strip /path/to/aarch64-linux-strip \
  --runtime-basis phase3-runtime \
  --output /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-build-report.json

python3 tools/phase3/verify_phase3_zip.py \
  /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-verify-report.json
```

Também é aceito `--elf /path/to/game.elf --recipe /path/to/recipe.json` em vez do par runtime/link receipt. O empacotador valida closure, permissões, launchers, ELF AArch64, recipe/trust e ausência de ROM/save/cache. O artefato atual já está identificado acima; ao regenerá-lo, calcular SHA-256 novamente e atualizar os relatórios com o hash efetivo.

Reexecutar `make test`, `python3 tools/phase3/test_shaders.py`, `bash tools/phase3/test_diag.sh`, as quatro fixtures `tests/p3_profiles_*_fixture.py`, `python3 tests/phase3_pass_census_fixture.py` e coverage checker. `run_fidelity_gate.sh`/`make test-all` devem ter SKIP explicado e ser rerodados em ambiente adequado. Separar teste host, compilação ARM64, equivalência demonstrada e validação física.

## Não é certificação

G6 (licença/proveniência) está bloqueado por decisão humana. G7 físico não foi executado. Não há prova de 60 FPS ou teste de execução no aparelho. O SDK disponível traz subset rootfs v0.5.0 incompleto; compatibilidade estática ABI não substitui validação contra BananaOS v0.8.1 real. Veja `reports/GATES_G0_G7_STATUS.md` e `reports/SDK_AND_ELF_VALIDATION.md`.
