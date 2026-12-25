# Phase 3 — perfis, launchers e pacote integrado

Data: 2026-12-25 · snapshot de relatório `c7e7a15`; runtime linkado em `c7e7a15`.
Sem hardware, SSH, instalação no sistema ou publicação.

## Perfis

| Perfil | Backend | Shader exact | Texture const | Observação |
|---|---|---:|---:|---|
| `reference` | SDL | off | off | controle com toggles P2 de referência |
| `optimized` | SDL | off | off | recomendado para avaliação inicial, não performance certificada |
| `experimental_gles` | SDL | on | on | clamps exatos e bypass constante, opt-in |
| `direct_kms` | KMS opt-in | off | off | retry SDL somente se backend retorna exit 77 |
| `max_experimental` | KMS opt-in | on | on | combinação experimental, mais budget explícito |
| `diagnostic` | SDL | off | off | tracing/diagnóstico limitado |

Todos os perfis da instalação nova configuram alvo 1024×768, 60 Hz, lógica 20 Hz,
3 poses, duas telas; isso é configuração, não resultado físico. No launcher KMS,
exit 77 dispara uma tentativa SDL única; outros exits não são reexecutados pelo
fallback. `RGDS_P3_PASS_CENSUS=1` continua opt-in.

`RGDS_P3_SHADER_EXACT` e `RGDS_P3_TEXTURE_CONST` são controles separados e
integrados. `optimized`, `reference` e `direct_kms` deixam ambos OFF; os perfis
`experimental_gles` e `max_experimental` ligam ambos. Não interpretar flags como
aprovação de fidelidade universal.

## Artefatos finais

ZIP `dist/oot-rgds-plus-1024-phase3-experimental.zip`: SHA-256
`d963cd756c58fcd129fb303ab8d99831e5b82cbe054ab6a3746f190a2e0d2e85`, 17.114.224 B.
ELF selado SHA-256 `fe300b3de414799d37d74fb9101f2ca807ce5434a3f4a1b042340ecec944baaf`.
Runtime linkado, unsealed: 58.944.728 B, SHA-256
`eb6ed3b59150e57d95a567192621739c3dbec10226ce55f61f8c246ccc2d34bb`.
`reports/evidence/final-package-report.json` e
`reports/evidence/audit_compat_final_zip.json` são as evidências de fechamento
estrutural. `physical_test`, `runtime_reconstruction_verified` e
`public_release_approved` continuam false.

ZIP de referência `dist/oot-rgds-plus-phase3-reference.zip`, SHA-256
`acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`, é legado
baseline `187bb92`, não pacote Phase 3 para instalação.

## Verificação / reprodução

```bash
python3 tools/phase3/verify_phase3_zip.py dist/oot-rgds-plus-1024-phase3-experimental.zip
python3 tools/phase3/audit_compat.py dist/oot-rgds-plus-1024-phase3-experimental.zip --sdk sdk
sha256sum dist/oot-rgds-plus-1024-phase3-experimental.zip
```

`build-reference.sh` exige baseline correto; base de árvore donor documentada é
`d39a497`. SDK local usa toolchain glibc 2.41, mas rootfs é subset v0.5.0 e não
rootfs 0.8.1. Build/link e auditoria são offline; não certificam o firmware real.

## Instalação, rollback e status

Consulte `INSTALL.md` e `tools/phase3/INSTALL_PHASE3.md`. Instalar lado a lado na
pasta Phase 3, preservar `oot-rgds-plus/` estável e fornecer ROM local compatível.
Rollback: fechar jogo e iniciar launcher estável; não apagar saves/cache nem
sincronizar experimental de volta automaticamente.

G6 permanece bloqueado por licença/proveniência; G7 não foi executado. O ZIP é
experimental de revisão, não release público nem autorização de distribuição.
