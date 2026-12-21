# Diagnóstico de input e runtime no handheld

Guia de investigação por camadas baseado nos nomes e gates do código rastreado
neste checkout. Uma observação isolada não prova a causa: anote versão/build,
horário, reprodução, foco, estado de lifecycle e mudanças entre tentativas.
Evite alterar várias camadas de uma vez. Os traces são opt-in e podem mudar
volume/timing; compare com uma execução de controle sem trace.

## Caminho evdev → SDL → consumidor

1. **Evdev:** identifique o dispositivo pelo nome, capabilities e caminho
   sysfs; não escolha só pelo número `/dev/input/eventN`, que pode mudar.
   Registre `EV_KEY`/`EV_ABS`, estados inicial/final e `SYN_DROPPED`. O leitor
   dedicado F2/Home/Back ressincroniza estado após `SYN_DROPPED`; não trate
   eventos perdidos como novas bordas.
2. **SDL:** acompanhe eventos joystick/controller até o consumidor. O log
   `[physical-sdl]` registra o driver de vídeo, presença de foco de teclado,
   flag de foco de teclado da janela e o hint SDL de joystick em segundo plano.
   Ele não mede foco do mouse. Registre ordem e `instance`/ID quando houver;
   a linha de evento não prova que a aplicação aceitou a entrada.
3. **Consumidor:** siga o evento até o dono da ação (controle, UI ou jogo).
   Verifique `input_suspended`, menu, probe/script, seleção do controller,
   latch/release e estado do lifecycle. Um evento em evdev ou SDL não prova
   que o estado lógico do jogo mudou.

Faça uma matriz curta com foco ganho/perdido, janela em primeiro/segundo plano,
dispositivo presente/ausente e lifecycle ativo/suspenso. Repita cada caso e
preserve logs de execuções separadas.

## Ativar os diagnósticos rastreados

- `RGDS_INPUT_TRACE=1` ativa o trace de input no runtime. O launcher também
  habilita-o se existir no diretório do jogo um arquivo vazio, regular e não
  symlink chamado `.rgds-input-trace`. `RGDS_INPUT_TRACE=0` não habilita.
  O launcher registra `[launcher] input_trace=0|1`; ao abrir a plataforma,
  o runtime registra `[physical-input] input_trace=0|1`.
- `RGDS_DIAG_TRACE=1` faz a preparação handheld definir
  `SDL_BANANA_TRACE=1`; não é o mesmo que `RGDS_INPUT_TRACE` e não habilita
  os marcadores `[physical-*]`.
- `RGDS_DIAG_READBACK=1` força `SDL_BANANA_READBACK=1`, com log de override.
  Qualquer outro valor não é o override afirmativo: a preparação remove uma
  variável herdada `SDL_BANANA_READBACK` se presente. `readback_requested`
  em `[native-display]` indica presença da variável, não validação de
  hardware nem prova de que uma leitura ocorreu.

### SDL Banana: confirmar a rota de apresentação

O patch público SDL2 BananaLinux `0002-banana-zero-copy-panels.patch`
(commit `c2d91a2ccc60c0635d1de1171a0ef874fece658b`) adiciona estes sinais,
quando `SDL_BANANA_TRACE=1`:

- `[bananapanels] EGL on GBM: 0 (ok)` e
  `[bananapanels] config: 0 (ok)` confirmam que EGL carregou sobre o device
  GBM e escolheu o config XRGB8888. `[bananapanels] gbm surface WxH ...`
  confirma a criação da superfície; é evidência de alocação, não de scanout
  bem-sucedido.
- `[bananapanels] zero-copy given up, read-back` confirma fallback após
  falha na inicialização EGL/configuração. `BP_GBM_Device()` também pode
  retornar NULL sem uma mensagem explícita (por exemplo, biblioteca/símbolos
  ausentes); nesse caso não conclua que zero-copy está ativo.
- `[bananapanels] SETCRTC ... failed` ou `[bananapanels] flip ... failed`
  são erros de publicação. A ausência desses erros não prova que ambos os
  painéis exibiram corretamente cada frame: o patch não loga confirmação
  por frame de `BP_GBM_Present()`.
- `RGDS_DIAG_READBACK=1` causa o log
  `[platform] explicit diagnostic readback override`; o patch então não tenta
  usar GBM. O patch trata qualquer `SDL_BANANA_READBACK` presente como força
  de readback, inclusive `0` ou valor vazio. A preparação handheld remove
  valores herdados e registra
  `[platform] clearing inherited SDL_BANANA_READBACK`.

Para a próxima medição, a tentativa padrão é `RGDS_DIAG_TRACE=1` sem
`RGDS_DIAG_READBACK=1`. Use conjuntamente `[native-display] stack=1
readback_requested=0`, os logs SDL acima e `[platform] stacked drawable WxH`
(também há `[p2r-mode] ... resolution=WxH ... preset=...`). `readback_requested=0`
sozinho não comprova GBM. O log explícito de fallback comprova readback; se
não houver nem sequência positiva EGL/config/surface nem fallback, classifique
a rota como **desconhecida**, não como zero-copy.

`SDL_BANANA_PANELS=stack` faz o patch calcular a janela empilhada como
`max(larguras dos painéis) × soma(alturas dos painéis)`; o patch zero-copy cria
a superfície GBM com `window->w × window->h`. `[platform] stacked drawable`
registra o drawable consultado via SDL, que o port também valida contra a
geometria solicitada. `[p2r-mode] resolution` é o preset/resolução interna
do render superior: não é a geometria do drawable nem prova do tamanho físico
de cada painel. Registre ambos separadamente; não deduza o drawable 640×480
do preset 640×480.

No caminho zero-copy, o swap EGL ocorre antes de `BP_GBM_Present()`, que
solicita page flips nos dois CRTCs. `SDL_GL_SetSwapInterval(1)` pode afetar
bloqueio/pacing do swap EGL, mas não define diretamente a cadência DRM. Os
logs existentes não separam duração do swap EGL da espera por eventos DRM;
`swap_ns` do runtime mede a chamada de swap do SDL e não deve ser rotulado
como tempo de GPU ou como medição isolada do bloqueio DRM.

## Marcadores de input: nomes e condições

As condições abaixo são as do código atual; ausência de uma linha não prova
que a camada anterior não recebeu o evento.

| Prefixo | Quando aparece / leitura correta |
|---|---|
| `[physical-input] input_trace=...` | Sempre que a plataforma abre, antes da inicialização SDL; confirma se o runtime reconheceu `RGDS_INPUT_TRACE=1`. |
| `[physical-input] mask=...` | Com input trace, handheld e não scripted, quando mask/sticks/câmera mudam na entrega lógica de input. Não é emitido em todo tick. |
| `[physical-sdl]` | Uma vez ao abrir janela handheld e com `RGDS_INPUT_TRACE=1`. `keyboard_focus` diz se `SDL_GetKeyboardFocus()` é não nulo; `window_keyboard_focus` é `SDL_WINDOW_INPUT_FOCUS` na janela do jogo. `joystick_background` é o valor booleano efetivo do hint. Não existe campo/query de foco do mouse nesta linha. |
| `[physical-focus]` | Com input trace, ao consumir evento SDL `FOCUS_LOST` ou `FOCUS_GAINED`. `suspended_before` é o valor anterior do bloqueio de foco da aplicação. O código não compara o evento contra foco de teclado ou mouse separadamente. |
| `[physical-event]` | Com input trace, para `SDL_CONTROLLERBUTTONDOWN/UP` e `SDL_JOYBUTTONDOWN/UP`. `kind`, instance, botão, direção e estados de bloqueio/seleção/latch são amostras quando o evento é visto pela fila SDL, antes dos gates de entrega ao controller. |
| `[physical-raw]` | Com input trace, somente para eventos `SDL_JOYBUTTONDOWN/UP`; loga evento joystick bruto. Não cobre por si só todos os eventos `SDL_CONTROLLER*`. |
| `[physical-axis]` | Com input trace, em `SDL_JOYAXISMOTION`/`SDL_CONTROLLERAXISMOTION` quando é a primeira amostra, muda instance/sinal, chega a zero ou a variação absoluta é ≥2048. Não é uma linha para cada amostra. |
| `[physical-button]` | Emitida pelo controller no caminho de botão conforme seu argumento de trace; informa instance, botão SDL, seleção e decisão de latch. Use-a para distinguir botão visto de botão aceito pelo latch. |
| `[physical-sample]` | Com input trace, em estágios amostrados quando mask, sticks ou câmera mudam (incluindo primeira amostra). Exibe estado lógico amostrado; não é log de todo evento físico. |
| `[physical-evdev]` | Com input trace, quando muda `available`, `down` ou `fd` (também primeira amostra), nos pontos de observação como `presentation`, `menu-tick`, `logic-tick` e `suspend-tick`. `fd` é diagnóstico local, não identidade estável do dispositivo. |
| `[physical-block]` | Com input trace nos gates de lógica/menu. `lifecycle-blocked`/`menu-lifecycle-blocked` indica owner de lifecycle; `focus-suspended` aparece como razão do bloqueio de amostragem por foco. Algumas variantes só aparecem quando a razão muda. |
| `[physical-suspend]` | Com input trace ao entrar no handler de suspensão e no restore de resume. Marca transição tratada pelo runtime, não necessariamente o instante físico em que o sistema dormiu/acordou. |
| `[input-trace] logic` | Só com `RGDS_INPUT_TRACE=1` e para um intervalo de lógica de pelo menos 32 ms. Traz `tick`, tempos monotônicos de input/update/record/residual e `start_ns`/`end_ns`; não é um registro de cada tick normal. |
| `[input-trace] n64-pad` | Com input trace quando o código de settings emite mudança/amostra do estado N64, conforme o caminho correspondente. É camada lógica, não evento bruto SDL. |
| `[native-audio-empty]` | Com input trace, em cada pump de áudio no qual a observação da fila retorna vazia. `tick` é o tick passado ao pump; `gap_ms` mede desde o pump anterior quando ancorado. `anchored=0` usa `start_ns=end_ns=now` e gap zero; isso ocorre, por exemplo, no primeiro pump após rebase. Não prova sozinho underrun audível. |

Outros marcadores úteis rastreados:

- `[physical-touch]` aparece com trace em `FINGERDOWN` no handheld, informando
  `touchId` e classificação `upper ignored`, `lower` ou fallback desconhecido.
  Não lista cada motion/up. O toque da tela superior classificada é rejeitado;
  fonte desconhecida mantém fallback SDL.
- `[physical-exit]` indica saída via sinal, `SDL_QUIT` ou ação hotkey, apenas
  nos ramos de trace correspondentes.
- `[platform] focus lost; clearing input`, `[platform] suspended: ...` e
  `[platform] resumed: ...` não dependem de `RGDS_INPUT_TRACE`; são mensagens
  operacionais. As mensagens de lifecycle lid/sistema são ainda outra camada.

## SDL joystick em segundo plano: override `0`

Na inicialização handheld, o port chama
`SDL_setenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1",0)`: o último argumento
é `overwrite=0`. Portanto, o valor herdado é preservado. Se o ambiente já
contém `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0`, a tentativa do port não o
troca para `1`; `[physical-sdl] joystick_background=0` confirma o valor
booleano que SDL reporta naquele momento. Valor ausente permite ao port definir
`1`; não confunda ausência com override explícito.

Ramo prático, mudando uma variável por execução:

1. Faça a execução base sem a variável herdada e registre `[physical-sdl]`.
2. Repita com `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0` exportado antes de
   iniciar o launcher. Confirme `joystick_background=0`; se o log disser `1`,
   verifique se o launcher/preparador sanitiza ou substitui o ambiente nessa
   rota. Não conclua que o port sobrepôs `0`: a chamada SDL no código usa
   `overwrite=0`.
3. Compare botão/axis em foco ganho e perdido. O hint é sobre atualização/
   entrega de joystick em background; não remove o gate de foco do port.
   Depois de consumir `FOCUS_LOST`, `input_suspended=1` e os caminhos de
   controller, mouse e touch são filtrados até `FOCUS_GAINED`. Logo, eventos
   ausentes na lógica com foco perdido podem ser bloqueados pelo consumidor,
   mesmo quando o hint aparece como `1`.
4. Restaure o ambiente original e repita. Não deixe override de diagnóstico
   ativo ao avaliar comportamento normal.

O hint e o foco da janela são sinais diferentes. A linha `[physical-sdl]`
reporta foco de teclado (`SDL_GetKeyboardFocus` e `SDL_WINDOW_INPUT_FOCUS`);
SDL não fornece nesta linha uma leitura de foco do mouse e este código não a
consulta. O port recebe eventos SDL genéricos `SDL_WINDOWEVENT_FOCUS_LOST` /
`FOCUS_GAINED` e usa-os para `input_suspended`. Não inferir qual dispositivo
causou a transição, nem que uma janela offscreen sem foco de mouse esteja sem
foco de teclado.

## Estado suspenso e resume

Há dois gates distintos:

- **Suspensão/foco da janela:** a perda de foco SDL põe `input_suspended=1`,
  limpa estado de entrada e impede a amostragem normal. Ganho de foco limpa
  latches/hotkeys e libera esse gate. Não equivale necessariamente a suspensão
  do sistema.
- **Lifecycle do aparelho:** lid fechado ou suspensão de sistema bloqueia
  apresentação/lógica. `SIGCONT` ou salto observado do relógio BOOTTIME pode
  marcar resume; no resume o loop ressincroniza áudio, valida/restaura GLES e
  painéis e recompõe a tela. O handler de resume pode rodar sem evento de foco
  SDL; os dois estados devem ser anotados separadamente.

`[physical-suspend] transition=...` informa a transição processada; as mensagens
`[platform] lid ...` e `[platform] system resume detected (jumped=...)`
ajudam a identificar a origem observada. `[physical-evdev]` em
`suspend-tick` pode continuar mostrando o estado físico do F2 enquanto o
consumidor bloqueia o chord durante suspensão. Não interprete isso como ação
aceita. Após resume, confirme `[platform] resumed: ...`; se houver erro,
investigue restore GLES/geometria/painéis antes de atribuir o sintoma ao input.

## Teclas, touch e síntese

F2/Home/Back tem leitor evdev dedicado; o código identifica botão `BTN_Z` no
dispositivo selecionado e combina o estado com Start. Compare
`[physical-evdev]` (`available/down`) com eventos SDL/controller e gates do
chord. F1 segue caminho distinto: confirme origem e consumidor, não presuma
equivalência.

O port desativa as duas direções de síntese SDL mouse↔touch via hints
`SDL_HINT_TOUCH_MOUSE_EVENTS=0` e `SDL_HINT_MOUSE_TOUCH_EVENTS=0`. Também ignora
clique esquerdo SDL com `which == (Uint32)-1`, o ID reservado de mouse sintético.
Isso não significa que toda interação de mouse seja ignorada: o clique SDL não
sintético pode seguir o tratamento de UI, desde que `input_suspended` seja
falso. Para demonstrar duplicação, correlacione IDs/timestamps e confirme os
dois caminhos até o mesmo consumidor; um clique e um touch no mesmo teste não
provam síntese.

## GLES, áudio e pacing

- **GLES:** registre erro GL, operação e contexto; compare estado de
  lifecycle, geometria do drawable e restore. Distingua falha de apresentação
  de input ausente. Um frame atrasado isolado não prova travamento de GPU.
- **Áudio:** `[native-audio-empty]` informa observação de fila SDL vazia no
  instante do pump. Correlacione `tick`, gap e âncora com mensagens de
  suspensão/resume e telemetria de áudio; fila vazia pode ser consequência ou
  coincidência, não prova de glitch audível.
- **Pacing:** use `start_ns`/`end_ns` monotônicos quando disponíveis. Em
  `[input-trace] logic`, `total_ns` só é emitido acima do limiar documentado;
  em áudio, `anchored=0` significa que não há intervalo anterior comparável.
  Não compare relógios diferentes sem conversão.

### Comparação física entre resoluções

Compare uma resolução por execução, no mesmo build, trecho/cena, alvo de
apresentação, preset e estado de menus; descarte janelas de transição e não
misture gameplay, menu, probe ou outros modos num mesmo agregado. Registre
resolução efetiva e `host_swap_hz` separadamente: este último é cadência de
swaps observada pelo host, **não** FPS nem medição do scanout físico.

Faça execuções padrão separadas do diagnóstico de timer. `RGDS_DIAG_GPU_TIMER=1`
amostra, no máximo, uma pose visível em 30, desde o desenho registrado até a
composição, sem incluir swap. É um timer amostral de pose, não um contador de
swaps; extensão indisponível, query pendente descartada ou resumo ausente
significam tempo desconhecido. Rode o census de lotes (`RGDS_P6_BATCH_CENSUS=1`)
em **outras execuções**: é diagnóstico, percorre descritores no seal e adiciona
custo; não o combine com timer nem use esses resultados como benchmark padrão.

No Panfrost, trate profiling/counters como evidência auxiliar: podem não estar
disponíveis ou ativos, e contadores de engine são estimativas, não medição
direta de scanout ou prova isolada de gargalo. Timer queries também dependem do
suporte do driver e podem ter custo/efeitos de sincronização; não escolha um
passe para otimizar só pela tabela bruta de queries. Uma conclusão de
desempenho exige comparação física pareada, sem traces/census, e métricas
identificadas pelo que realmente medem.

Ordene tudo por tempo monotônico quando disponível; anote relógio de parede
apenas para localizar logs externos. Procure a primeira camada em que o estado
esperado desaparece e altere uma variável por vez, com execução de controle.
Os prefixos e gates deste guia são específicos do código rastreado: confirme-os
novamente se o build investigado vier de outro commit.
