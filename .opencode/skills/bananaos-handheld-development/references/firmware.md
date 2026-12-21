# Referência de firmware BananaOS — RG DS Plus

## Perfil observado

**Observação passiva em 21/12/2026**, consultada por SSH com chave conhecida.
A identidade `rgds-plus` e a versão BananaOS `0.8.1` foram conferidas no
aparelho. Não foi iniciado jogo, processo, build ou teste interativo, nem
alterado o aparelho para produzir esta referência.

| Item | Estado observado |
|---|---|
| Placa/firmware | `rgds-plus`, BananaOS `0.8.1`, `aarch64`, kernel `7.2.7-banana` |
| DRM/GPU | `rockchip-drm` em `card0`; `panfrost` em `card1`, `renderD128` |
| Painéis | `DSI-1` e `DSI-2`, ambos `1024x768` |
| Toque | controlador Goodix em `event1` |
| Gamepad | `retrogame_joypad` |
| Áudio | ALSA: `rk817_hp` e `aw88166` |
| Serviços/aplicativos | `banana-ui` e `bananad` ativos |
| SDL instalada | `libSDL2-2.0.so.0.3200.10`; contém as strings `SDL_BANANA_PANELS` e `SDL_BANANA_READBACK` |

Esses dados são um retrato da unidade e da sessão observadas, não uma garantia
para outros aparelhos, imagens de firmware ou boots. “Ativo” descreve o estado
na observação; não documenta configuração persistente nem comportamento após
suspensão/retomada.

## Integridade dos scripts do firmware

Na comparação realizada, os SHA-256 instalados e públicos coincidiram:

| Artefato | SHA-256 |
|---|---|
| `run-port` | `fb3d64aa976da79601ac483f6588cf1531a772c074cdd802654dc505df546a87` |
| `one-panel` | `8111e2229d69ca913e2d5a38cd964bdaf8302241a7f2c62ff24ebc18446f2391` |

A coincidência confirma identidade desses arquivos com as cópias públicas
comparadas; não autentica, por si só, a imagem inteira nem o estado de todos os
componentes instalados.

## Referências públicas

Fontes no repositório público BananaLinux, no commit
[`c2d91a2ccc60c0635d1de1171a0ef874fece658b`](https://github.com/Bananalinux/BananaLinux/commit/c2d91a2ccc60c0635d1de1171a0ef874fece658b):

- [Patch SDL: suporte a painéis Banana](https://github.com/Bananalinux/BananaLinux/blob/c2d91a2ccc60c0635d1de1171a0ef874fece658b/buildroot/patches/sdl2/0001-banana-panels.patch)
- [Patch SDL: painéis zero-copy](https://github.com/Bananalinux/BananaLinux/blob/c2d91a2ccc60c0635d1de1171a0ef874fece658b/buildroot/patches/sdl2/0002-banana-zero-copy-panels.patch)
- [Defconfig RG DS Plus](https://github.com/Bananalinux/BananaLinux/blob/c2d91a2ccc60c0635d1de1171a0ef874fece658b/buildroot/configs/banana_rgds_plus_defconfig)
- [`run-port`](https://github.com/Bananalinux/BananaLinux/blob/c2d91a2ccc60c0635d1de1171a0ef874fece658b/system/rootfs/usr/libexec/banana/run-port)
- [`one-panel`](https://github.com/Bananalinux/BananaLinux/blob/c2d91a2ccc60c0635d1de1171a0ef874fece658b/system/rootfs/usr/libexec/banana/one-panel)

Os patches e o defconfig explicam a base pública pertinente, mas não provam que
cada opção ou patch esteja presente no binário instalado. As strings SDL
confirmam somente presença textual dos identificadores, não semântica completa
nem a configuração efetiva da aplicação.

## Limites e revalidação

- Este perfil não demonstra equivalência visual, entrada correta em jogo,
  latência, desempenho, saída de áudio ou recuperação de suspensão.
- DRM node, nomes de eventos, dispositivos ALSA e resolução são observações
  específicas; podem variar entre boots, revisões e configurações.
- Antes de uma aceitação física, reconfirmar identidade/versão, painéis e
  nodes DRM, dispositivos de entrada e áudio, processos ativos, versão e
  integridade da SDL e hashes dos scripts. Registrar método e horário.
- Separar evidência estática, estado passivamente observado e teste físico
  reproduzível. Não chamar um perfil passivo de validação do port.
- Não usar SSH, iniciar processos, fazer builds nem acessar `donor/`, ROMs ou
  saves para atualizar esta referência sem autorização explícita. A validação
  física é uma etapa distinta e deve seguir o escopo autorizado.
