# Phase 3 — Perfis, launchers e flags

Os seis launchers exportam conjuntos fixos de flags e selecionam 1024×768, alvo de 60 Hz, lógica de 20 Hz e três poses por atualização para instalação nova. São metas de configuração, não evidência de FPS ou scanout físico. Opções salvas continuam prevalecendo; no modelo RG DS Original, o fallback de resolução da plataforma pode escolher um modo suportado.

| Perfil (launcher em Ports) | Backend pedido | Resumo |
|---|---|---|
| `optimized` — `Ocarina of Time - Optimized 1024.sh` | SDL | Recomendado para avaliação; P2 defaults seguros (audio-first=1, budget=0), **todos os flags P3 de shader/textura/KMS off**. |
| `reference` — `Ocarina of Time - Reference 1024.sh` | SDL | Controle; toggles de referência P2 (audio-first=0, budget=1, compose clear/keep upper depth/raw registers=1), flags P3 off. |
| `experimental_gles` — `Ocarina of Time - Experimental GLES.sh` | SDL | Opt-in experimental: `RGDS_P3_SHADER_EXACT=1` (clamps exatos) + `RGDS_P3_TEXTURE_CONST=1` (bypass constante). |
| `direct_kms` — `Ocarina of Time - Direct KMS.sh` | KMS com fallback SDL | Opt-in KMS/lower isolado; shader/textura off. Retry SDL único apenas no código de saída dedicado 77 (falha de abertura de backend), sem loop. |
| `max_experimental` — `Ocarina of Time - Max Experimental.sh` | KMS com fallback SDL | Combinação compatível: shader exact + textura constante + KMS + budget=1. |
| `diagnostic` — `Ocarina of Time - Diagnostic.sh` | SDL | P2 defaults + tracing/coleta limitada de logs; shader/textura off; nunca coleta ROM/save/cache. |

## Flags e reversão

`tools/phase3/profile_table.py` e os launchers são a fonte de verdade para os mapas completos. Flags de runtime preexistentes exportadas: `RGDS_P2R_AUDIO_FIRST`, `RGDS_P2R_BUDGET`, `RGDS_P2R_PRIME_MS=32`, `RGDS_P2R_COMPOSE_CLEAR`, `RGDS_P2R_KEEP_UPPER_DEPTH`, `RGDS_P2R_RAW_REGISTERS`, `RGDS_P2_GPU_PROBE=exact`. Flags Phase 3 incluem `RGDS_P3_PROFILE`, `RGDS_P3_NATIVE_DEFAULT`, `RGDS_P3_SHADER_EXACT`, `RGDS_P3_TEXTURE_CONST`, `RGDS_DISPLAY_KMS` e `RGDS_P3_DIAG`; `RGDS_INPUT_TRACE`/`RGDS_DIAG_TRACE` são marcadores de diagnóstico.

O backend KMS está integrado no código e compilado pela configuração experimental; fica opt-in e mantém SDL como fallback. `RGDS_P3_SHADER_EXACT=1` controla os clamps exatos CC9 (point/final, domínio finito de bytes) e `RGDS_P3_TEXTURE_CONST=1` controla independentemente a detecção/bypass de textura constante R2-041; se `RGDS_P3_TEXTURE_CONST` não for exportado, o comportamento legado de `RGDS_P3_SHADER_EXACT=1` liga ambos. O censo de passes não pertence ao mapa normal de perfis e só é ativado com `RGDS_P3_PASS_CENSUS=1` (opcionalmente `RGDS_P3_PASS_CENSUS_OUT=arquivo.json|jsonl`). Para voltar ao comportamento de referência, escolha o launcher **Reference 1024** para controle ou **Optimized 1024** para SDL com configuração recomendada (P3 shaders off). Para desligar experimentos manualmente, use `RGDS_DISPLAY_KMS=0`, `RGDS_P3_SHADER_EXACT=0`, `RGDS_P3_TEXTURE_CONST=0` e não habilite o censo; mais simples e menos sujeito a misturas é selecionar perfil explícito.

Flags exportadas são parâmetros de execução/configuração, não prova de que o dispositivo aceitou o caminho. Veja `reports/PHASE3_PROFILES_AND_PACKAGING.md`, `reports/DIRECT_SCANOUT_IMPLEMENTATION.md` e `reports/SHADER_OPTIMIZATION_REPORT.md` para consumidores e limitações.

## Dados, preparação e segurança

O launcher usa pasta de dados experimental distinta da estável. Se estiver vazia, o primeiro uso pode copiar saves/config regulares da instalação estável, com verificação e sem sobrescrever estado experimental preexistente. ROM compatível é necessária localmente; ROM, saves, cache e credenciais não pertencem ao pacote nem a relatórios compartilhados. Logs diagnósticos são limitados e ainda devem passar por revisão antes de compartilhar.

Nenhum resultado offline representa teste físico. G6 permanece bloqueado e G7 não foi executado; 60 Hz não é promessa de 60 FPS. O SDK local usa subset rootfs v0.5.0/incompleto, não rootfs real v0.8.1.


## Artefato final e ressalvas

ZIP Phase 3 experimental SHA-256: `6bc16bd352d3b567925ffd2196916d8c28579fbf82e5a208df3d3b35ce510dec`. O launcher KMS tenta SDL novamente somente no exit dedicado `77`, uma vez; não repete em crash/erro genérico. O runtime linkado mede 58.944.728 B (SHA-256 `9a60dbd1f2c631335b161cab7430d7c6a007fe60836d5f5691d63f7e71615f54`); ELF selado SHA-256 `99682f4613bf0404427d442f2b947054101fd57138e17cbec51176db6f11e4c5`.

G6 está bloqueado, G7 não foi executado; não há validação física nem alegação de 60 FPS. Snapshot/dim de produção e lifecycle KMS conservam riscos residuais de revisão adversarial. Consulte `reports/ADVERSARIAL_REVIEW.md`.
