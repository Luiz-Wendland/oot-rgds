---
name: bananaos-handheld-development
description: Desenvolver, depurar, empacotar e validar ports Linux ARM64 no Anbernic RG DS Plus com BananaOS. Use para launcher, duas telas, SDL2 offscreen, controles, toque, áudio, GLES/Panfrost e builds Buildroot.
---

# Ports para BananaOS no RG DS Plus

Antes de alterar código, leia as regras do projeto e identifique o port, a revisão, a versão do firmware e o sintoma reproduzível. Se houver apenas evidência de host, registre a versão do aparelho como desconhecida ou histórica. A referência inicial é o BananaOS 0.8.1.

## Escolha o roteiro pelo problema

| Pergunta | Referência | Resultado esperado |
| --- | --- | --- |
| O que existe no aparelho e o que o firmware implementa? | [Perfil e fontes](references/firmware.md) | Versão, origem e limites de cada afirmação |
| O port abre com uma tela apagada ou sai durante a preparação? | [Inicialização e painéis](references/launcher.md) | Última etapa concluída, responsável pelo painel e status de saída |
| O controle aparece mas não responde? Há toque duplicado, estalos ou quadros atrasados? | [Diagnóstico](references/diagnostico.md) | Primeira etapa em que a entrada, o áudio ou a imagem diverge |
| Qual build testar e o que é possível afirmar? | [Validação](references/validacao.md) | Resultado separado por host, alvo ARM64 e aparelho |

## Como conduzir a investigação

1. Registre o comportamento esperado, o observado e a origem da evidência. Confirme primeiro os contratos do firmware e do port. Perfis de outros sistemas, inclusive ROCKNIX no mesmo hardware, servem para formular hipóteses.
2. Escolha uma observação que separe duas explicações. Exemplo: se Start falha, compare evento SDL, estado consultado e amostra entregue ao consumidor no mesmo intervalo. Um controle enumerado só comprova descoberta.
3. Para cada correção, descreva um caso que falharia antes e um controle que deve continuar funcionando. Priorize dados sintéticos e agrupe a validação. Reserve testes de desempenho para depois da funcionalidade básica.
4. Informe o que foi confirmado, o que continua inferido e qual observação falta. Preserve versão, método e data ao atualizar um perfil. Mantenha particularidades de cada port na documentação dele.

## Limites de operação

- A skill não concede acesso ao aparelho. Só use SSH com autorização para a tarefa e conforme as regras locais. Verifique a chave conhecida, a placa `rgds-plus` e a versão antes de prosseguir. Interrompa em caso de divergência. Nunca grave credenciais ou endereços pessoais na skill.
- O usuário inicia o jogo e realiza o teste físico. Uma consulta passiva não autoriza deploy, captura, injeção de eventos, alterações de volume, energia ou serviços. Não leia ROMs, saves ou perfis pessoais para inventário.
- Colete apenas os campos necessários. Remova dados privados de trechos de log. Mantenha ferramentas de diagnóstico fora do executável e do pacote de distribuição, salvo decisão explícita do projeto.

## Origem

Guia independente em português. Referência metodológica: [SBC Handheld Development Skill, revisão fcace86](https://github.com/Producdevity/sbc-handheld-development-skill/tree/fcace8677540471f6cf99ad9309db5711c601c85). Funciona sem instalar a skill externa ou executar seus scripts. Para reutilizar código dela, confira a [licença MIT](https://github.com/Producdevity/sbc-handheld-development-skill/blob/fcace8677540471f6cf99ad9309db5711c601c85/LICENSE) e preserve os avisos aplicáveis.
