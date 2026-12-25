# Launcher, painéis e diagnóstico

## Ordem geral no BananaOS

Referência: implementação `run-port` do BananaOS. Os detalhes abaixo descrevem o fluxo observado no firmware; confirme-os na versão instalada antes de diagnosticar outra versão.

1. Se o port está no segundo SD, o launcher tenta criar um namespace de mounts e expor a pasta de ports como `/roms/ports`. Se `unshare` ou os bind mounts falharem, avisa e continua com a pasta do cartão atual; não confundir esse fallback com falha do port.
2. Prepara ambiente, carrega `one-panel` e executa `one_panel_dark top follow`.
3. Inicia o script do port em novo grupo/sessão com `setsid bash "$1"`, instala traps para `TERM`, `INT` e `HUP` e espera o processo. Ao terminar, verifica o grupo residual, tenta `TERM`, aguarda brevemente, e usa `KILL` se ainda existir.
4. Só depois da espera e da limpeza chama `one_panel_restore` e sai com o status coletado. Essa é a restauração final do `run-port`.

As traps do `run-port` enviam `TERM` ao grupo do port. Para diagnóstico, diferencie o script principal, processos filhos e o grupo: o script pode terminar enquanto um filho ainda segura a tela.

## Marcador de painel

`/run/banana/panel-off` é um sinal do estado do firmware, não prova isolada de qual processo apagou a tela. No exemplo OoT abaixo, a inspeção só ocorre quando `/etc/banana/board` pode ser lido e `SDL_VIDEODRIVER` não é `dummy`. Se o marcador existe, o script tenta primeiro a restauração opcional via helper `one-panel`; depois valida o marcador que ainda existir antes de iniciar a UI. Uma remoção concorrente durante a leitura é tratada como ausência; outros erros de abertura/leitura e conteúdo inválido são rejeitados.

Formato aceito pelo exemplo: arquivo de no máximo 255 bytes, sem NUL e terminado por newline. Deve haver uma ou duas linhas: a primeira é `/sys/class/backlight/<nome>`, com `<nome>` não vazio, diferente de `.`/`..` e composto apenas por letras ASCII, dígitos, ponto, sublinhado ou hífen; a segunda, se presente, é um identificador não vazio de até 62 bytes com os mesmos caracteres permitidos. Não remova nem altere o marcador para “testar” sem autorização.

## Exemplo OoT: launcher de preparação e jogo

Fonte: checkout local, `tools/run-oot-banana.sh`. É um exemplo específico, não contrato geral de todos os ports; a descrição abaixo deve acompanhar o arquivo efetivamente presente nesse checkout.

- Escolhe `oot-rgds-plus` por padrão. Somente quando o nome do script executado é exatamente `Ocarina of Time - Prep Test.sh`, seleciona a árvore irmã `oot-rgds-plus-prep-test`. Antes de criar diretórios, rotacionar logs ou preparar, exige que essa árvore exista como diretório e que todo o conteúdo abaixo permaneça no mesmo filesystem, sem mounts, symlinks, hardlinks ou tipos que não sejam arquivos regulares/diretórios; erro ou violação encerra com status 2. Depois cria cache, saves, config e logs e redireciona a saída para `launch.log`.
- O tracing de entrada não seleciona a árvore de teste: é opt-in independente por `RGDS_INPUT_TRACE=1` herdado ou pelo arquivo local vazio, regular e não symlink `.rgds-input-trace` na raiz selecionada. O launcher registra `input_trace=0/1`.
- Registra brilho/estado de backlights antes e depois da preparação. Com `/etc/banana/board` legível e driver SDL diferente de `dummy`, se `panel-off` existe, chama `restore_lower_panel before-prepare`. O helper opcional executa `one_panel_dark top ''` e depois `one_panel_restore`; o segundo argumento vazio é explícito porque o helper lê `$2` mesmo quando não há opção `follow`. No candidato `4790d22`, sem esse argumento, `nounset` encerrava a subshell durante `one_panel_dark`, antes da restauração. Falha é registrada como opcional e não interrompe a preparação. Essa restauração **interna ao launcher** ocorre antes da UI de preparação e não substitui nem antecipa a restauração final do `run-port`, que ocorre depois que o port termina.
- Após essa tentativa, se o marcador ainda existir, valida seu formato. Um marcador válido ainda pode ser liberado pela plataforma nativa quando SDL abre as duas telas; falha de leitura diferente de `FileNotFoundError` ou formato inválido bloqueia o lançamento (status 2). Se outro processo removeu o arquivo antes da leitura, ele equivale a marcador ausente.
- Executa `prep_ui.py`; em seguida tenta selecionar `simple_ondemand` para a GPU, lembrando o governor original. O jogo roda em primeiro plano. Depois, sincroniza saves, define o status de saída e a trap `EXIT` tenta restaurar o governor original se ele ainda estiver em `simple_ondemand`.

No launcher OoT, as traps de `TERM`, `INT` e `HUP` apenas registram os códigos convencionais (`143`, `130`, `129`); Bash as processa após o filho em primeiro plano terminar. Não inferir daí que o launcher encaminha o sinal ao jogo. O sync de saves é tentado depois do jogo, inclusive se o status dele não for zero; se falhar, registra aviso e muda status zero para 1, mas preserva status não zero já existente.

## Diagnóstico breve

Use a primeira evidência que separa as hipóteses, sem inferir causalidade só pelo estado final:

- Tela escura antes da UI: procure no `launch.log` a etapa `before-prepare`, o marcador e os valores `power`/`actual_brightness`; diferencie falha do helper de recusa por marcador inválido.
- A fixture cobre a chamada com segundo argumento vazio, restauração e ausência de erro usando funções/helper sintéticos e um `bl_power` temporário. Isso não executa o helper real nem valida device-tree, sysfs, firmware ou comportamento físico da tela.
- Tela escura ao sair do port: confirme se o grupo ainda tinha processos e se o caminho alcançou a restauração final após `wait`; a restauração interna do exemplo OoT ocorreu numa fase anterior.
- Saída inesperada: compare status do jogo, falha de sync de saves e `exit` no log. Um status de jogo zero não elimina falha na sincronização; quando o jogo já falhou, o código de saída dele prevalece sobre a falha adicional de sync.
- Diagnóstico de entrada no exemplo OoT é opt-in por `RGDS_INPUT_TRACE=1` ou pelo marcador local vazio e regular `.rgds-input-trace`; confira `input_trace=` no log. Isso não é o marcador de painel `/run/banana/panel-off`.

Não iniciar jogo, editar marcadores, mexer em backlight/governor ou enviar sinais como método de diagnóstico sem autorização explícita.
