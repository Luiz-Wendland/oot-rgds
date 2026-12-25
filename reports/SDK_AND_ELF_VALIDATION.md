# Validação de SDK, ELF, rootfs e ZIP — Fase III (docs)

**Data:** 2026-12-25 · **Base:** `187bb92e49466f5586a6da11594ab156d599702b`
**Escopo:** inspeção estática do SDK local (`/home/luiz/dev/oot-rgds-phase3/sdk`), dos ELFs baseline/experimental disponíveis (`reference/baseline-player/runtime.fixed`, `dist/oot-rgds-plus-phase3-reference.zip`) e do snapshot fonte (`reference/oot-rgds-baseline-187bb92.tar.gz`). Nada foi baixado, instalado, executado no aparelho ou alterado no sistema; apenas leitura, `readelf`/`file`/`nm`/`objdump` e o parser Python stdlib de `tools/phase3/audit_compat.py`. Classes C2/C3.

## 1. Veredito curto

- **O ZIP de referência Phase 3 passa nas checagens estruturais de ELF/ELF-rootfs/layout/closure** (57 checks; único aviso: `LICENSE` não está dentro do pacote e o `LICENSE` atual não é licença ampla — bloqueio G6). `tools/audit_package.py` também passa e reproduz os mesmos números.
- **O `runtime.fixed` é referência interna não selada, com debug info e 97 caminhos do host** (todos em `.debug_line_str`, nenhum em seção alocada). Não é artefato distribuível; serve para o link de referência/unsealed.
- **O SDK local tem toolchain Bootlin 2025.08-1 (GCC 14.3.0, binutils 2.43.1, glibc 2.41) e headers/libs de versões corretas (SDL2 2.32.10, libdrm 2.4.131), mas o subset `sdk/rootfs` é antigo/incompleto:** é o runtime extraído da imagem **v0.5.0** (confirmado por hash/timestamp/`docs/PROVENANCE.md` do `banana-native-ports`), contém 7 DSOs reais (+ symlinks), **não contém `libc.so.6`, `libm.so.6`, `ld-linux-aarch64.so.1` nem `libgallium-25.0.7.so`**, e não traz `/etc/banana/{version,board,stage}`. Ele valida ABI/SONAMEs e link do ELF contra SDL2, **não** certifica o rootfs real 0.8.1. O `libSDL2` do subset (mesmo hash `9f0342…`) tem strings `SDL_BANANA_PANELS/TOP/READBACK/TRACE`, versão `SDL-release-2.32.10`, e Mesa 25.0.7 no EGL/GLESv2; ainda assim é a lib da imagem 0.5.0, não prova os patches 0003/0004 de 0.8.1.
- **Nenhuma falha bloqueante de ELF/dinâmico no pacote:** interpreter `/lib/ld-linux-aarch64.so.1`, `DT_NEEDED` exatamente os 4 permitidos, sem RPATH/RUNPATH/TEXTREL/Vulkan, sem paths do host, sem debug sections, arquitetura AArch64 base compatível com Cortex-A55.
- **Pendências que não são resolvidas por estática:** `runtime_reconstruction_verified: false`, `public_release_approved: false`, `physical_test: false`; reconstrução first-boot e execução no aparelho continuam não verificadas (C6/G7).

## 2. SDK local (`/home/luiz/dev/oot-rgds-phase3/sdk`)

| Componente | Achado ao vivo | Limite |
|---|---|---|
| `toolchain/` | Bootlin `aarch64--glibc--stable-2025.08-1`: GCC `14.3.0` (`Buildroot 2021.11-18033-g83947c7bb6`), binutils `2.43.1`, gdb `15.2`, glibc `2.41-70-g1502c248…`, headers Linux `5.4.296`; target `aarch64-buildroot-linux-gnu`; sysroot libc `libc.so.6` define até `GLIBC_2.41` (release 2.41) | compilador/ABI coincide com 0.6.0.1/0.8.1 (Fase 2); não é um rootfs 0.8.1 |
| `SDL2/include` | headers `SDL 2.32.10` (`SDL_version.h`: 2.32.10) | headers upstream; a lib real vem do firmware |
| `libdrm/` | fonte `2.4.131` (`meson.build`) | inspeção estática; não é biblioteca do rootfs 0.8.1 |
| `rootfs/usr/lib` | **7 arquivos regulares** (+13 symlinks): `libasound.so.2.0.0`, `libdrm.so.2.131.0`, `libEGL.so.1.0.0`, `libgbm.so.1.0.0`, `libGLESv2.so.2.0.0`, `libSDL2-2.0.so.0.3200.10`, `libudev.so.1`; mtime 2026-10-28; mesmo hash do `libSDL2` extraído do `banana-rgds-plus.img.gz` v0.5.0 em `banana-native-ports`; strings confirmam `SDL-release-2.32.10` e `libgallium-25.0.7.so` | **subset incompleto**: faltam `libc.so.6`, `libm.so.6`, `ld-linux-aarch64.so.1`, `libgallium-25.0.7.so` e metadata `/etc/banana`; `libSDL2`/`libEGL`/`libGLESv2` dependem de `libgallium-25.0.7.so`, ausente; `libSDL2` de 0.5.0 não prova 0003/0004 de 0.8.1 |

- O `audit_compat.py` compara GLIBC contra o sysroot do toolchain como fallback e registra explicitamente `glibc.available.source = toolchain-sysroot` e `rootfs.missing_expected_sonames = [libc.so.6, libm.so.6, ld-linux-aarch64.so.1, libgallium-25.0.7.so]`.
- **Conclusão de compatibilidade:** o SDK é adequado para compilar/linkar o alvo AArch64/glibc 2.41 e checar SONAME/símbolos do ELF; **não substitui** um rootfs 0.8.1 real para validar bibliotecas/GLES/GBM/ALSA/suspend do aparelho. A conclusão da Fase 2 de que a stack é a mesma e não houve quebra ABI 0.6.0.1→0.8.1 continua válida (C2 nas auditorias e nos patches acima), mas a prova de runtime físico é C6.

## 3. ELFs baseline/experimental

| Campo | `reference/baseline-player/runtime.fixed` | `game.elf` dentro do `dist/oot-rgds-plus-phase3-reference.zip` |
|---|---|---|
| Papel | link completo independente **não selado** (referência interna) | jogador ROM-free selado (source-only review candidate) |
| SHA-256 / bytes | `0ffc4f6021761e6e0416bb0c3491e2484e2154c2d74f07f4412dc2462fee8c1b` / `58.349.312` | `23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553` / `10.999.200` |
| Cabeçalho | ELF64 little-endian AArch64 `ET_EXEC`, entry `0x20004000`, flags `0x0`, 9 phdrs, 1659 seções | ELF64 LE AArch64 `ET_EXEC`, entry `0x20004000`, flags `0x0`, 9 phdrs, 1651 seções |
| Interpreter | `/lib/ld-linux-aarch64.so.1` | `/lib/ld-linux-aarch64.so.1` |
| `DT_NEEDED` | `libSDL2-2.0.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1` | idêntico (4) |
| RPATH/RUNPATH/SONAME/TEXTREL/Vulkan | ausentes / ausentes / — / ausente / sem `libvulkan.so`/`vkCreate` | idênticos |
| RELRO / BIND_NOW / GNU_STACK | GNU_RELRO presente, BIND_NOW+`FLAGS_1 NOW`, stack `RW` | idêntico |
| glibc requerido | `GLIBC_2.17` (ld/libm/libc), `GLIBC_2.27`, `GLIBC_2.33`, `GLIBC_2.34` (máx. 2.34) | idênticos; máx. 2.34 ≤ 2.41 (sysroot) |
| Símbolos dinâmicos | 159 dynsym; 149 `GLOBAL UND` + 3 `WEAK UND` (`_ITM_*`, `__gmon_start__` opcionais); 50 imports `SDL_*`, **0 ausentes** contra 839 exports do `libSDL2` do rootfs; 149 fortes resolvidos em libc/libm/ld do sysroot | idênticos (mesmo `dynsym` ABI) |
| Compilador `.comment` | `GCC: (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0` | idêntico |
| Debug / host paths | 8 seções `.debug_*` + `.symtab/.strtab`; **97 caminhos `/home/luiz/dev/oot-rgds-phase3/...`**, todos em `.debug_line_str` (`alloc=0`), 0 em seção carregada | 0 seções debug; **0 host paths**; `.symtab` presente (não-stripped) |
| Trust / restore table | 68 B `.rgds_boot_trust` **zerada (não selada)**; `.rgds_overlay_restore` 4104 B zerada | selada: page `4096 \| ROMFREE_FLAG (0x80000000)`; identity `6d3b6c70…` confere com hash do ELF após zerar trust; manifest `82bf4e10…` confere com `recipe.json`; restore table 173 spans zero |
| Arquitetura / Cortex-A55 | base AArch64, `e_flags=0`, sem notes SVE/BTI/PAC; compilado com `-march=armv8-a` (log de build); Cortex-A55 é ARMv8.2-A, compatível para baixo | idêntico; sem atributos de ISA acima do base |
| Ferramentas | `file`, `readelf 2.47`, `objdump` SDK 2.43.1 reconhecem `elf64-littleaarch64`; `nm -D` 6 exports definidos | idêntico |

- O `reference/baseline-player/link-report.json` registra `status = source_only_full_link_verified_unsealed`, `source_commit = 187bb92…`, `runtime_sha256 = 0ffc…`, `runtime_bytes = 58349312`, `runtime_reconstruction_verified = false`, `package_approved = false`, `physical_test = false`.
- `runtime.fixed` **não deve ser distribuído**: tem debug info, caminhos do host e trust/restore table unsealed; é esperado como artefato de link interno, mas não faz parte do closure do ZIP.

## 4. Pacote `dist/oot-rgds-plus-phase3-reference.zip`

- **ZIP:** SHA-256 `acfa94e5b127b30c662283dc22bd1b5c85e16a3274bd190d30a33991ddb918e4`, 16.873.512 bytes, 33 entradas (31 arquivos + 2 diretórios), CRC `testzip()` OK.
- **Closure exata:** 31/31 arquivos esperados e 2/2 diretórios; 0 ausentes, 0 inesperados; **26 módulos `prep/*.py`** (closure AST de `prepare_rom.py`, `prepare_native.py`, `prep_ui.py`) com bytes idênticos às fontes revisadas do worktree; launcher `Ocarina of Time.sh`, `INSTALL.md`, `THIRD_PARTY_NOTICES.md`, `game.elf`, `recipe.json` presentes.
- **Permissões/paths:** arquivos `0755` só para `Ocarina of Time.sh` e `oot-rgds-plus/game.elf`, demais `0644`; diretórios `0755`; único path com espaço é o launcher (`Ocarina of Time.sh`), que usa `dirname -- "$0"` citado; nenhum path absoluto/traversal/backslash/duplicado/symlink/criptografado.
- **Segurança do conteúdo:** nenhum `.z64/.n64/.v64/.sav/.sram/.state`, nenhum `baserom.z64`, cache/save/log, imagem/arte (`.png/.jpg/.webp/.svg`) ou credencial; varredura de magia de ROM N64 e de padrões de segredo sem hits. `game.elf` tem 1.006 seções de payload **todas `SHT_NOBITS`** (sem bytes de asset) e 173 spans de overlay **zerados**.
- **`recipe.json` / trust/layout:** SHA do recipe `3c740ddd…`; `format=2`, `unresolved=[]`, `runtime_sha256 = 23e352…` confere com `game.elf`; `reference_contract_sha256 = 95ee1f7a…` confere com o gzip de `contracts/romfree-recipe.json.gz`; `ranges=1179` = 1.006 seções de payload + 173 spans `.rgds_resident_*`, com `name/address/size` idênticos; `overlay_identity_digest = da2f5227…` e `overlay_recipe_digest = 82bf4e10…` conferem com a tabela selada; loader table `gRgdsExternalRangeCount/gRgdsExternalRanges` confere; `boot_trust_code_identity` confere; `contracts/romfree-recipe.provenance.json` tem `public_release_approved: false`.
- **Avisos:** `THIRD_PARTY_NOTICES.md` (15.828 B, mesmas seções de licença/atribuição do repositório) está incluído; **`LICENSE` não está no ZIP** (e o `LICENSE` do repo tem 186 B, não é outorga ampla). O `reference/baseline-package-report.json` confirma `status=source_only_zip_review_candidate`, `runtime_reconstruction_verified=false`, `physical_test=false`, `public_release_approved=false`. O ZIP é **candidato interno de revisão**, não release público.

## 5. Snapshot fonte `reference/oot-rgds-baseline-187bb92.tar.gz`

- SHA-256 `7e24f6f56fbb2d41ff3f2532939d8240ac05dedc8244fec6c4b3b09bb9fd74ef`, 6.910.677 bytes, 588 membros (567 arquivos).
- Sem ROM/saves (`.z64/.n64/.v64/.sav/.sram` ausentes; 0 magias N64), sem credenciais detectadas; mas **não é artefato público**: contém 6 arquivos de evidência histórica (`evidence/*.zip`/log), 5 screenshots em `docs/screenshots/`, `branding/icon.webp` + SVGs de README, `contracts/romfree-*` derivados de runs privados (`public_release_approved:false`), `LICENSE` de 186 B e `docs/development/history/README.md` dizendo que os logs/arquivos não passaram por auditoria completa de privacidade. Tratar como snapshot interno (LIC-05/LIC-07).

## 6. O que falhou ou ficou bloqueado

1. **Rootfs SDK 0.5.0 vs ABI 0.6.0.1/0.8.1:** subset com 7 DSOs de imagem 0.5.0, sem libc/libm/ld/libgallium; não há `/etc/banana/version`. Não foi possível validar contra um rootfs 0.8.1 real (não baixado por instrução). O link do ELF contra glibc 2.41 do toolchain e os símbolos SDL contra o rootfs subset passam; a validação completa do runtime 0.8.1 (patches 0003/0004, Mesa/GBM/EGL, ALSA, glibc real) permanece pendente de artefato oficial 0.8.1.
2. **`runtime.fixed` não é distribuível:** debug info, host paths em `.debug_line_str`, trust/restore unsealed; `package_approved:false`. Nenhum problema para link interno, mas deve ficar fora de ZIP/release.
3. **`LICENSE` não incluído no ZIP** e não é licença ampla (G6); `THIRD_PARTY_NOTICES.md` presente é necessário mas nãoresolve LIC-01..08.
4. **`runtime_reconstruction_verified: false`** e `physical_test: false`: a reconstrução a partir da ROM do usuário (primeiro boot) e o comportamento físico não foram validados por esta inspeção estática.
5. Símbolos `WEAK UND` `_ITM_deregisterTMCloneTable`, `_ITM_registerTMCloneTable`, `__gmon_start__` não existem nas libs do SDK, mas são opcionais por ABI (não são falha).
6. Sem `readelf`/`file`/`nm`/`objdump`? Aqui todos existiam (`readelf 2.47`, `file 5.48`, `nm 2.47`, `objdump` SDK 2.43.1); o parser stdlib é fallback e as checagens cruzadas bateram.

## 7. Ferramenta e comandos

`tools/phase3/audit_compat.py` (stdlib Python) aceita ELF, ZIP, diretório de pacote, diretório rootfs e tarball; usa parser ELF64 próprio e cruza com `readelf`/`file`/`nm`/`objdump` quando disponíveis; opções `--sdk`, `--root`, `--json-out`, `--md-out`, `--role`. Reprodução:

```bash
cd /home/luiz/dev/oot-rgds-phase3/work/wt-docs
python3 tools/phase3/audit_compat.py \
  /home/luiz/dev/oot-rgds-phase3/dist/oot-rgds-plus-phase3-reference.zip \
  --sdk /home/luiz/dev/oot-rgds-phase3/sdk \
  --json-out reports/evidence/audit_compat_reference_zip.json \
  --md-out reports/evidence/audit_compat_reference_zip.md

python3 tools/phase3/audit_compat.py \
  /home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed \
  --sdk /home/luiz/dev/oot-rgds-phase3/sdk \
  --json-out reports/evidence/audit_compat_runtime_fixed.json \
  --md-out reports/evidence/audit_compat_runtime_fixed.md

python3 tools/phase3/audit_compat.py \
  /home/luiz/dev/oot-rgds-phase3/reference/oot-rgds-baseline-187bb92.tar.gz \
  --sdk /home/luiz/dev/oot-rgds-phase3/sdk \
  --json-out reports/evidence/audit_compat_source_tar.json \
  --md-out reports/evidence/audit_compat_source_tar.md

python3 tools/phase3/audit_compat.py /home/luiz/dev/oot-rgds-phase3/sdk/rootfs \
  --sdk /home/luiz/dev/oot-rgds-phase3/sdk \
  --json-out reports/evidence/audit_compat_rootfs.json \
  --md-out reports/evidence/audit_compat_rootfs.md
```

Também executado `python3 tools/audit_package.py dist/oot-rgds-plus-phase3-reference.zip` (exit 0; saída em `reports/evidence/audit_package_reference_zip.json`), e comandos `readelf -hW/-lW/-dW/-V/-p .comment`, `file -b`, `nm -D --defined-only`, `aarch64-buildroot-linux-gnu-objdump -f` (saída bruta em `reports/evidence/elf_tools_readelf_file_nm_objdump.txt`; proveniência do SDK/rootfs em `reports/evidence/sdk_rootfs_provenance.txt`).

## 8. Evidências salvas

- `reports/evidence/audit_compat_reference_zip.{json,md}` (status `warn`, 57 checks, 1 aviso `LICENSE`)
- `reports/evidence/audit_compat_runtime_fixed.{json,md}` (status `warn`, 3 avisos internos de debug/host paths/unsealed)
- `reports/evidence/audit_compat_source_tar.{json,md}` (status `warn`, snapshot fonte com arte/evidências)
- `reports/evidence/audit_compat_rootfs.{json,md}` (status `warn`, rootfs incompleto)
- `reports/evidence/audit_compat_all.{json,md}` (quatro alvos juntos)
- `reports/evidence/audit_package_reference_zip.json`
- `reports/evidence/elf_tools_readelf_file_nm_objdump.txt`
- `reports/evidence/sdk_rootfs_provenance.txt`
