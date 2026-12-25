# PHASE3_COVERAGE — Relatório de cobertura e consistência do tracker

- **Gerado:** 2026-12-25T16:28:07Z
- **Tracker:** `/home/luiz/dev/oot-rgds-phase3/work/wt-tooling/IMPLEMENTATION_TRACKER.md`
- **Auditorias:** `/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit`
- **Resultado:** PASS
- **Itens esperados:** 325 | **linhas no tracker:** 325 | **ausentes:** 0 | **desconhecidos:** 0 | **erros:** 0 | **avisos:** 0

## Contagem por universo

| Universo | Itens | PREEXISTING | IMPLEMENTED | IMPLEMENTED_EXPERIMENTAL | VERIFIED_OFFLINE | PARTIALLY_VERIFIED | NEEDS_HARDWARE | BLOCKED_EXTERNAL | REJECTED | SUPERSEDED | NOT_APPLICABLE |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| R2 | 130 | 37 | 0 | 0 | 0 | 3 | 53 | 6 | 27 | 0 | 4 |
| OP | 47 | 12 | 0 | 0 | 0 | 2 | 24 | 2 | 5 | 1 | 1 |
| FID | 16 | 2 | 0 | 0 | 0 | 5 | 8 | 1 | 0 | 0 | 0 |
| EQ | 8 | 3 | 0 | 0 | 0 | 3 | 1 | 1 | 0 | 0 | 0 |
| ADV | 11 | 10 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 |
| RT-I | 13 | 11 | 0 | 0 | 0 | 0 | 2 | 0 | 0 | 0 | 0 |
| RT-P | 12 | 0 | 0 | 0 | 0 | 0 | 10 | 0 | 2 | 0 | 0 |
| RT-C | 27 | 9 | 0 | 0 | 0 | 1 | 12 | 0 | 5 | 0 | 0 |
| LIC | 8 | 0 | 0 | 0 | 0 | 0 | 0 | 8 | 0 | 0 | 0 |
| U2 | 45 | 1 | 0 | 0 | 0 | 2 | 36 | 2 | 4 | 0 | 0 |
| G | 8 | 2 | 0 | 0 | 0 | 4 | 1 | 1 | 0 | 0 | 0 |
| **Total** | **325** | **87** | **0** | **0** | **0** | **20** | **147** | **22** | **43** | **1** | **5** |

`status_fase3`: `AGUARDA_INTEGRACAO`=12, `EM_ANDAMENTO`=8, `NAO_SE_APLICA`=85, `PENDENTE`=220.

## Erros

Nenhum erro.

## Avisos

Nenhum aviso.

## Critérios verificados

- Universos canônicos e faixas completas (sem ausências/duplicatas/desconhecidos).
- `status` nos 10 estados contratuais e `status_fase3` nos 5 estados operacionais.
- Justificativa/decisão, ativação, risco de fidelidade e campos de componente preenchidos.
- `IMPLEMENTED`/`VERIFIED_OFFLINE`/`IMPLEMENTED_EXPERIMENTAL` exigem commit, evidência e teste; experimento exige ativação/limitação.
- `PREEXISTING` exige evidência, arquivos e commit/base; `NEEDS_HARDWARE` exige validação física/limitação; `BLOCKED_EXTERNAL` exige dependência.
- `REJECTED`/`SUPERSEDED`/`NOT_APPLICABLE` não podem declarar implementação/teste OK.
- Implementação/integração/compilação declaradas sem teste aplicável são rejeitadas.
