# PHASE3_COVERAGE — Relatório de cobertura e consistência do tracker

- **Gerado:** 2026-12-25T17:47:07Z
- **Tracker:** `/home/luiz/dev/oot-rgds-phase3/work/wt-finaltracker/IMPLEMENTATION_TRACKER.md`
- **Auditorias:** `/home/luiz/dev/oot-rgds-audit-phase2-20261225/audit`
- **Resultado:** PASS
- **Itens esperados:** 325 | **linhas no tracker:** 325 | **ausentes:** 0 | **desconhecidos:** 0 | **erros:** 0 | **avisos:** 0

## Contagem por universo

| Universo | Itens | PREEXISTING | IMPLEMENTED | IMPLEMENTED_EXPERIMENTAL | VERIFIED_OFFLINE | PARTIALLY_VERIFIED | NEEDS_HARDWARE | BLOCKED_EXTERNAL | REJECTED | SUPERSEDED | NOT_APPLICABLE |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| R2 | 130 | 30 | 0 | 9 | 2 | 14 | 39 | 5 | 27 | 0 | 4 |
| OP | 47 | 10 | 0 | 1 | 1 | 3 | 23 | 2 | 5 | 1 | 1 |
| FID | 16 | 0 | 0 | 0 | 1 | 8 | 7 | 0 | 0 | 0 | 0 |
| EQ | 8 | 1 | 0 | 0 | 0 | 5 | 1 | 1 | 0 | 0 | 0 |
| ADV | 11 | 10 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 0 |
| RT-I | 13 | 11 | 0 | 0 | 0 | 0 | 2 | 0 | 0 | 0 | 0 |
| RT-P | 12 | 0 | 0 | 0 | 0 | 0 | 10 | 0 | 2 | 0 | 0 |
| RT-C | 27 | 6 | 0 | 0 | 0 | 4 | 12 | 0 | 5 | 0 | 0 |
| LIC | 8 | 0 | 0 | 0 | 0 | 0 | 0 | 8 | 0 | 0 | 0 |
| U2 | 45 | 1 | 0 | 0 | 0 | 3 | 35 | 2 | 4 | 0 | 0 |
| G | 8 | 0 | 0 | 0 | 0 | 6 | 1 | 1 | 0 | 0 | 0 |
| **Total** | **325** | **69** | **0** | **10** | **4** | **43** | **130** | **20** | **43** | **1** | **5** |

`status_fase3`: `AGUARDA_INTEGRACAO`=12, `CONCLUIDO`=16, `EM_ANDAMENTO`=33, `NAO_SE_APLICA`=85, `PENDENTE`=179.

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
