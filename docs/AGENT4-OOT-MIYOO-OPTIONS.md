# Auditoria completa do oot-miyoomini — Agente 4

Referência [cacuracaptors/oot-miyoomini @ 2a7f379](https://github.com/cacuracaptors/oot-miyoomini/tree/2a7f3799fc56d76db6587f0770b2585de25bf8a5); base RG DS d2a07fe. Inventário de decisões, não implementação. O Miyoo usa NTSC 1.1, ARMv7, rasterizador CPU/NEON e OnionOS; nosso donor usa NTSC 1.0, AArch64 e GLES/Panfrost. Não aplicar seus scripts/binários diretamente.

Fontes: [registro](https://github.com/cacuracaptors/oot-miyoomini/blob/2a7f3799fc56d76db6587f0770b2585de25bf8a5/port/port_options.c), [menu](https://github.com/cacuracaptors/oot-miyoomini/blob/2a7f3799fc56d76db6587f0770b2585de25bf8a5/port/miyoo/menu_miyoo.c), [patches](https://github.com/cacuracaptors/oot-miyoomini/blob/2a7f3799fc56d76db6587f0770b2585de25bf8a5/tools/oot-patch.py), [patches SoH](https://github.com/cacuracaptors/oot-miyoomini/blob/2a7f3799fc56d76db6587f0770b2585de25bf8a5/tools/oot-patch-soh.py). A última coluna localiza ocorrências do identificador nos scripts (pista, não garantia de hook/compatibilidade). Padrões vêm da tabela k_padrao, não da proposta RG DS; — significa não especificado nessa tabela. As 19 correções aparecem no registro sob Enhancements e têm aba Fixes no menu; foram separadas aqui.

**234 chaves distintas, 184 expostas no menu, 50 apenas no arquivo**, além de ações. General 5; Controls 31; Enhancements 86; Fixes 19; Cheats 24; Graphics 28; Performance 33; Diagnostics 8.

## Proposta de menu

- Gráficos: quatro presets superiores, RDP dithering, CRT/scanline leve após validação; manter 4:3 e touch inferior fixo, interpolação real 60 FPS ativa.
- Melhorias: A revela diálogo, Start pula cutscenes permitidas; depois baú rápido, ocarina curta, confirmação de save curta, pausa rápida, alarme e tremor de vida baixa. Comportamento vanilla por padrão.
- Tela: HUD superior, preferência do mapa, contadores e ícones do painel quando agente 2 integrar.
- Controles: remapeamento simples, inversão de mira e vibração com agente 3.
- Áudio: volumes independentes, 100%, depois de validar áudio real.
- Performance: toggle do overlay do agente 5, sem coletor duplicado.
- Geral: aplicar/voltar/restaurar padrões; autosave seguro e saída após validar SRAM.

Não importar categorias inteiras; opção indisponível deve ficar oculta pelo registro de capacidades. As decisões são propostas, não escolhas expressamente aprovadas pelo usuário. Não mudar arquivos de outros agentes sem coordenação.

## Ações sem chave

| Ação | Decisão |
|---|---|
| Save / Load (10 slots, preview, quick state) | Futuro. Estados versionados e isolados, reconstrução de GLES/áudio e validação de memória ARM64; não copiar dumps de ARMv7. |
| Check for updates | Excluir da primeira versão; usar distribuição BananaOS/Ports. |
| Restore defaults | Manter, apenas preferências, não saves. |
| Restart game / Quit | Futuro: flush de SRAM e saída normal; não reset forçado. |
| Default buttons | Agente 3: reset de bindings preservando acesso ao menu. |
| Pause logic and sound while menu open | Coordenar agentes 2/3/5 e loop. Pausa real, reancorar relógio, neutralizar input do jogo. |
| Game Switcher / resume on restart | Futuro, estados versionados e mecanismo BananaOS. |

## General (5)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `language` | Sim | 0 | Futuro | Separar idioma do menu e do jogo; validar USA 1.0, mensagens, fontes e licença antes de importar traduções PAL/fan. | oot-patch-soh.py:134 (z_sram.c); oot-patch-soh.py:135 (z_sram.c); oot-patch-soh.py:136 (z_sram.c) |
| `frame_interpolation` | Sim | 1 | Manter | Preservar replay real de 60 FPS, lógica 20 Hz; não copiar o agendamento 30 Hz. | registro / subsistema correspondente |
| `frame_rate_steps` | Sim | 1 | Laboratório | Não copiar degraus 30–20; medir pacing e flips físicos antes de fallback. | registro / subsistema correspondente |
| `cpu_clock` | Sim | 1800 | Excluir | Clocks de outro SoC; respeitar DVFS BananaOS. | registro / subsistema correspondente |
| `menu_theme` | Sim | 1 | Futuro | Separar paleta da lógica; um tema legível primeiro. | registro / subsistema correspondente |

## Controls (31)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `dpad_smooth_turn` | Sim | 70 | Agente 3 / adiar | Miyoo emula stick com D-pad; RG DS tem analógicos. Só adaptar para mira digital se necessário. | registro / subsistema correspondente |
| `rumble` | Sim | 1 | Agente 3 | Usar solicitações Rumble Pak e hardware real, incluindo Stone of Agony. | registro / subsistema correspondente |
| `natural_aiming` | Sim | 1 | Agente 3 | Inverter Y somente na mira/primeira pessoa, padrão original. | oot-patch.py:1207 (z_player_lib.c) |
| `smooth_aiming` | Sim | 1 | Agente 3 / adiar | Miyoo emula stick com D-pad; RG DS tem analógicos. Só adaptar para mira digital se necessário. | oot-patch.py:1184 (z_player_lib.c); oot-patch.py:1245 (z_player.c) |
| `button_hold_ms` | Sim | 250 | Adiar | Separar toque e hold introduz latência; não usar inicialmente. | registro / subsistema correspondente |
| `button_a_tap` | Sim | 1 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_a_hold` | Sim | 1 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_b_tap` | Sim | 3 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_b_hold` | Sim | 3 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_x_tap` | Sim | 9 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_x_hold` | Sim | 9 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_y_tap` | Sim | 2 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_y_hold` | Sim | 2 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_l1_tap` | Sim | 4 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_l1_hold` | Sim | 4 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_r1_tap` | Sim | 5 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_r1_hold` | Sim | 5 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_l2_tap` | Sim | 10 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_l2_hold` | Sim | 10 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_r2_tap` | Sim | 11 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_r2_hold` | Sim | 12 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_start_tap` | Sim | 7 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_start_hold` | Sim | 7 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_select_tap` | Sim | 8 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `button_select_hold` | Sim | 0 | Agente 3 / adiar | Remapear ação lógica N64, preservar resposta imediata e acesso ao menu; tap/hold só após testar conflitos. | registro / subsistema correspondente |
| `auto_jump` | Sim | 1 | Não na base | Mudam movimento, colisão ou desafio; vanilla. Perfil moderno opcional somente a pedido. | oot-patch-soh.py:2144 (z_player.c) |
| `jump_strength` | Sim | 70 | Não na base | Mudam movimento, colisão ou desafio; vanilla. Perfil moderno opcional somente a pedido. | oot-patch-soh.py:2205 (z_player.c) |
| `ledge_grab` | Sim | 1 | Não na base | Mudam movimento, colisão ou desafio; vanilla. Perfil moderno opcional somente a pedido. | oot-patch-soh.py:2154 (z_player.c) |
| `air_steering` | Sim | 1 | Não na base | Mudam movimento, colisão ou desafio; vanilla. Perfil moderno opcional somente a pedido. | oot-patch-soh.py:2347 (z_player.c) |
| `sprint_speed` | Sim | 150 | Não na base | Mudam movimento, colisão ou desafio; vanilla. Perfil moderno opcional somente a pedido. | oot-patch-soh.py:2224 (z_player.c); oot-patch-soh.py:2256 (z_player.c); oot-patch-soh.py:2276 (z_player.c) |
| `quick_gear_swap` | Sim | 0 | Agente 2 | Preferir ação de equipamento por touch; validar posse e bloqueios. | oot-patch.py:1149 (z_player_lib.c); oot-patch.py:1152 (z_player_lib.c) |

## Enhancements (86)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `text_speed` | Sim | 3 | Futuro | Avançar caracteres por atualização com limite em opcodes, padrão 1x; nunca durante replay. | oot-patch-soh.py:1966 (z_message.c); oot-patch-soh.py:1967 (z_message.c) |
| `music_volume` | Sim | 100 | Agente 3 | Ganhos por sequência antes da mixagem (effects.c), padrão 100%, após saída audível. | registro / subsistema correspondente |
| `sound_volume` | Sim | 100 | Agente 3 | Ganhos por sequência antes da mixagem (effects.c), padrão 100%, após saída audível. | registro / subsistema correspondente |
| `autosave` | Sim | 10 | Futuro prioritário | Usar Sram_WriteSave com gate seguro em Play_Update, identidade de slot, flags e restauração de B; off até teste, sem salvar durante morte, transição, cutscene ou load. | oot-patch-soh.py:1309 (z_play.c); oot-patch-soh.py:1753 (graph.c); oot-patch-soh.py:1756 (graph.c) |
| `hold_b_fast_text` | Sim | 1 | Adaptar agora | Borda de A revela só caixa atual; preservar AWAIT, TEXTID, escolha, evento, ocarina e segunda pressão; não usar sTextboxSkipped. | oot-patch.py:596 (z_rcp.c); oot-patch.py:607 (z_rcp.c) |
| `skip_cutscenes` | Sim | 1 | Adaptar agora | Allowlist por script/destino e conclusão original de z_demo.c; sem pular aprendizado de músicas; distinguir intro inicial e intro da dungeon. | oot-patch.py:1079 (z_demo.c) |
| `fast_chests` | Sim | 0 | Próxima QoL | Animação curta de baú em z_player; preservar aquisição, flags, final; off. | oot-patch.py:1261 (z_player.c) |
| `tot_medallion_colors` | Sim | 0 | Futuro | Comparar NTSC 1.0/donor; visual original por padrão, sem importar assets. | oot-patch-soh.py:1306 (z_play.c) |
| `better_bombchu_shopping` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:174 (z_sram.c); oot-patch-soh.py:1529 (z_en_mag.c); oot-patch-soh.py:1533 (z_en_mag.c) |
| `quit_fishing_at_door` | Sim | 0 | Futuro | Encerrar pesca pelo fluxo original, incluindo estado da vara e cobrança. | oot-patch-soh.py:191 (z_sram.c); oot-patch-soh.py:2051 (z_fishing.c) |
| `fast_ocarina_playback` | Sim | 0 | Próxima QoL | Reduzir repetição após música reconhecida, não alterar aprendizagem, notas ou gatilhos. | oot-patch.py:611 (z_rcp.c) |
| `enemy_health_bar` | Sim | 0 | Futuro | Opcional no painel inferior; exportar HP e identidade do inimigo-alvo, sem revelar inimigos fora de combate; não modificar combate. | oot-patch.py:759 (z_message.c); oot-patch.py:767 (z_message.c) |
| `low_health_beep` | Sim | 1 | Próxima QoL | Gate somente NA_SE_SY_HITPOINT_ALARM em z_lifemeter.c, padrão ligado. | oot-patch.py:997 (z_lifemeter.c) |
| `disable_crit_wiggle` | Sim | 0 | Próxima QoL | Gate somente condição de vida crítica em z_camera.c; padrão desligado, preservar outros shakes. | oot-patch.py:1005 (z_camera.c) |
| `camera_distance` | Sim | 100 | Futuro | Multiplicador limitado nos parâmetros da câmera principal; não afetar câmera fixa, cutscene ou mira; validar colisão. | oot-patch.py:1018 (z_camera.c); oot-patch.py:1019 (z_camera.c) |
| `remember_save_location` | Sim | 0 | Futuro | Respawn exige entrada, sala, posição segura e flags; validar SRAM vanilla antes. | oot-patch-soh.py:46 (z_sram.c); oot-patch-soh.py:3551 (z_sram.c); oot-patch-soh.py:3555 (z_sram.c) |
| `remember_save_location_dungeons` | Sim | 0 | Futuro | Respawn exige entrada, sala, posição segura e flags; validar SRAM vanilla antes. | oot-patch-soh.py:3551 (z_sram.c); oot-patch-soh.py:3555 (z_sram.c) |
| `gs_token_count` | Sim | 0 | Agente 2 / futuro | Contadores do save atual no inventário inferior, evitar injetar mensagens e problemas de idioma/ordem de aquisição. | oot-patch-soh.py:160 (z_sram.c) |
| `heart_piece_count` | Sim | 0 | Agente 2 / futuro | Contadores do save atual no inventário inferior, evitar injetar mensagens e problemas de idioma/ordem de aquisição. | oot-patch-soh.py:163 (z_sram.c) |
| `heart_container_count` | Sim | 0 | Agente 2 / futuro | Contadores do save atual no inventário inferior, evitar injetar mensagens e problemas de idioma/ordem de aquisição. | oot-patch-soh.py:167 (z_sram.c) |
| `better_owl` | Sim | 0 | Futuro | Trocar escolha padrão da coruja; preservar ambas as escolhas e validar IDs. | oot-patch-soh.py:465 (z_message.c) |
| `instant_putaway` | Sim | 0 | Futuro | Encurtar guardar item em z_player; preservar estado da arma e interação. | oot-patch-soh.py:342 (z_player.c) |
| `sleeping_waterfall` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:480 (z_bg_spot03_taki.c) |
| `faster_heavy_block_lift` | Sim | 0 | Futuro | Encurtar animação de erguer bloco, preservar aquisição e release. | registro / subsistema correspondente |
| `skip_breath_animation` | Sim | 0 | Futuro | Encurtar recuperação ao emergir, preservar oxigênio e nado. | oot-patch-soh.py:355 (z_player.c) |
| `climb_speed` | Sim | 0 | Futuro | Multiplicador restrito à escalada; testar bordas e colisão. | oot-patch-soh.py:368 (z_player.c) |
| `block_push_speed` | Sim | 0 | Futuro | Aumentar deslocamento sem ultrapassar alvos, paredes ou gatilhos. | oot-patch-soh.py:394 (z_kaleido_scope.c) |
| `crawl_speed` | Sim | 1 | Futuro | Multiplicador durante rastejo, preservar colisão e saída. | oot-patch-soh.py:519 (z_en_kz.c) |
| `king_zora_speed` | Sim | 1 | Futuro | Acelerar deslocamento e animação do ator específico, manter eventos finais. | oot-patch-soh.py:512 (z_en_kz.c); oot-patch-soh.py:513 (z_en_kz.c) |
| `instant_scarecrow` | Sim | 0 | Futuro | Encurtar animação após ativação legítima, manter música e flags. | oot-patch-soh.py:502 (z_en_kakasi2.c) |
| `no_skulltula_freeze` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:171 (z_sram.c); oot-patch-soh.py:320 (z_en_si.c); oot-patch-soh.py:325 (z_en_si.c) |
| `skip_save_confirmation` | Sim | 0 | Próxima QoL | Reduzir somente confirmação após escrita bem-sucedida em Kaleido; manter escolha de salvar. | oot-patch-soh.py:377 (z_kaleido_scope.c); oot-patch-soh.py:385 (z_kaleido_scope.c); oot-patch-soh.py:389 (z_kaleido_scope.c) |
| `forge_time_days` | Sim | 3 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:447 (z_en_go2.c) |
| `door_locks_both_sides` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:595 (z_en_door.c) |
| `remember_minimap` | Sim | 0 | Agente 2 | Persistir preferência de visibilidade, não cache antigo do mapa/andar. | oot-patch-soh.py:607 (z_construct.c) |
| `dynamic_wallet_icon` | Sim | 0 | Agente 2 | Exportar nível da carteira e colorir ícone inferior opcional. | oot-patch-soh.py:672 (z_parameter.c); oot-patch-soh.py:674 (z_parameter.c) |
| `visual_agony` | Sim | 0 | Agentes 2/3 | Usar evento real de segredo com Stone of Agony; ícone inferior opcional, rumble real. | oot-patch-soh.py:634 (z_file_choose.c); oot-patch-soh.py:692 (z_player.c) |
| `file_select_time_flow` | Sim | 0 | Futuro | Animação cosmética de seleção; não alterar relógio do save. | oot-patch-soh.py:617 (z_file_choose.c) |
| `no_dropped_ocarina_inputs` | Sim | 0 | Agente 3 | Testar notas, soltura e simultaneidade; corrigir perda real sem alterar reconhecimento. | oot-patch-soh.py:708 (general.c) |
| `persistent_masks` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:732 (z_player.c); oot-patch-soh.py:742 (z_player.c) |
| `nuts_explode_bombs` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:717 (z_en_bom.c) |
| `no_first_person_bombchus` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:751 (z_player.c) |
| `skip_arrow_animation` | Sim | 0 | Futuro | Encurtar animação de troca de flecha, preservar magia e mira. | oot-patch-soh.py:803 (z_kaleido_item.c) |
| `fast_boomerang` | Sim | 0 | Não na base | Retorno instantâneo muda combate e temporização. | oot-patch-soh.py:758 (z_player.c) |
| `better_roll` | Sim | 0 | Não na base | Mudam movimento, colisão ou desafio; vanilla. Perfil moderno opcional somente a pedido. | oot-patch-soh.py:2294 (z_player.c); oot-patch-soh.py:2325 (z_player.c) |
| `better_farore` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:818 (z_parameter.c); oot-patch-soh.py:831 (z_demo.c) |
| `fast_farores` | Sim | 0 | Futuro | Encurtar animação, manter destino e custo de magia. | oot-patch-soh.py:765 (z_player.c); oot-patch-soh.py:773 (z_player.c); oot-patch-soh.py:777 (z_player.c) |
| `faster_pause_menu` | Sim | 0 | Próxima QoL | Encurtar animação de abrir/trocar página de Kaleido; 20 Hz mantidos, testar preview e captura. | oot-patch-soh.py:2493 (z_kaleido_scope.c); oot-patch-soh.py:2504 (z_kaleido_scope.c); oot-patch-soh.py:2511 (z_kaleido_scope.c) |
| `faster_bottle_empty` | Sim | 0 | Futuro | Encurtar animação; manter consumo, spawn e efeito. | oot-patch-soh.py:2522 (z_player.c) |
| `faster_rupee_counter` | Sim | 0 | Futuro | Aumentar passo do acumulador em z_parameter sem alterar total ou teto. | oot-patch-soh.py:2531 (z_parameter.c) |
| `faster_shadow_ship` | Sim | 0 | Futuro | Acelerar barco sem quebrar colisão, percurso ou gatilhos. | oot-patch-soh.py:2549 (z_bg_haka_ship.c); oot-patch-soh.py:2553 (z_bg_haka_ship.c) |
| `rebottle_blue_fire` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2667 (z_en_ice_hono.c) |
| `no_heart_animation` | Sim | 0 | Futuro | Somente pulsação visual, preservar HP e feedback. | oot-patch-soh.py:2564 (z_lifemeter.c) |
| `disable_title_card` | Sim | 0 | Futuro | Gate somente nome de área, não lógica de entrada. | oot-patch-soh.py:2576 (z_player.c) |
| `dampe_all_night` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2585 (z_en_door.c); oot-patch-soh.py:2603 (z_en_tk.c) |
| `daytime_gold_skulltulas` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2624 (z_en_tk.c); oot-patch-soh.py:2648 (z_en_sw.c); oot-patch-soh.py:2654 (z_en_wood02.c) |
| `shops_open_all_hours` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2588 (z_en_door.c) |
| `fast_drops` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2683 (z_player.c) |
| `skip_navi_forced_talk` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2693 (z_player.c) |
| `skip_npc_forced_talk` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2722 (z_en_wonder_talk2.c); oot-patch-soh.py:2730 (z_en_wonder_talk2.c); oot-patch-soh.py:2740 (z_en_ge3.c) |
| `skip_warp_cutscenes` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2770 (z_actor.c) |
| `skip_tower_escape` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2787 (z_demo.c) |
| `skip_child_stealth` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2793 (z_demo.c) |
| `skip_jabu_fish` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:2809 (z_en_jj.c) |
| `market_sneak` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:121 (z_sram.c); oot-patch-soh.py:2843 (z_en_heishi4.c) |
| `arrow_cycle` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:3034 (z_player_lib.c); oot-patch-soh.py:3043 (z_player_lib.c); oot-patch-soh.py:3057 (z_en_arrow.c) |
| `bow_reticle` | Sim | 0 | Futuro | Retícula opcional baseada no raycast real da mira; não contradizer colisão. | oot-patch-soh.py:2946 (z_player_lib.c) |
| `hookshot_reticle_color` | Sim | 0 | Futuro | Retícula opcional baseada no raycast real da mira; não contradizer colisão. | oot-patch-soh.py:2878 (z_en_heishi4.c) |
| `time_travel` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:3074 (z_en_arrow.c) |
| `pause_warp` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:3143 (z_player.c) |
| `mask_select` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:3222 (z_player.c) |
| `mm_bunny_hood` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:3257 (z_player.c); oot-patch-soh.py:3266 (z_face_reaction.c) |
| `ask_to_equip` | Sim | 0 | Não na base | Muda economia, interação, inventário, eventos ou progressão; avaliar individualmente apenas com pedido explícito após campanha vanilla validada. | oot-patch-soh.py:3287 (z_face_reaction.c); oot-patch-soh.py:3359 (z_player.c) |
| `minimal_ui` | Sim | 0 | Agente 2 | HUD superior on/off; manter inferior e bloqueios. | oot-patch-soh.py:3404 (z_construct.c); oot-patch-soh.py:3410 (z_parameter.c) |
| `red_ganon_blood` | Sim | 0 | Futuro | Comparar NTSC 1.0/donor; visual original por padrão, sem importar assets. | oot-patch-soh.py:1009 (z_boss_ganon.c); oot-patch-soh.py:1020 (z_boss_ganon2.c) |
| `pulsate_boss_icon` | Sim | 0 | Agente 2 / futuro | Animação do marcador de boss no painel; original padrão. | oot-patch-soh.py:1030 (z_lmap_mark.c) |
| `frogs_note_timer` | Sim | 1 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1175 (z_en_fr.c); oot-patch-soh.py:1177 (z_en_fr.c) |
| `lost_woods_customize` | Sim | 0 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1186 (general.c); oot-patch-soh.py:1191 (general.c) |
| `lost_woods_starting_notes` | Sim | 5 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1191 (general.c) |
| `lost_woods_round1_notes` | Sim | 5 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1187 (general.c) |
| `lost_woods_round2_notes` | Sim | 6 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1188 (general.c) |
| `lost_woods_round3_notes` | Sim | 8 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1188 (general.c) |
| `fishing_guarantee_bite` | Sim | 0 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1223 (z_fishing.c) |
| `fishing_fish_never_escape` | Sim | 0 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1228 (z_fishing.c) |
| `fishing_min_weight_child` | Sim | 0 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1199 (general.c); oot-patch-soh.py:1211 (z_fishing.c) |
| `fishing_min_weight_adult` | Sim | 0 | Não na base | Altera desafio/recompensa de minigame. | oot-patch-soh.py:1198 (general.c); oot-patch-soh.py:1213 (z_fishing.c) |

## Fixes (19)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `fix_gravedigging_tour` | Sim | 1 | Auditar bugfix | En_Tk: persistência do prêmio de Dampé. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:1048 (z_en_tk.c) |
| `fix_floor_switches` | Sim | 1 | Auditar bugfix | Obj_Switch: posição/colisão de switches. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:1059 (z_obj_switch.c) |
| `fix_zora_hint` | Sim | 1 | Auditar bugfix | En_Zo: flag de diálogo. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:848 (z_en_zo.c) |
| `fix_vine_fall` | Sim | 1 | Auditar bugfix | z_player: estado de soltar trepadeira. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:1103 (z_parameter.c) |
| `fix_enemy_spawns_water` | Sim | 1 | Auditar bugfix | En_Encount1: profundidade e spawn. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:857 (z_en_encount1.c) |
| `fix_deku_nut_upgrade` | Sim | 1 | Auditar bugfix | z_parameter/En_Dnt_Demo: flags de upgrade. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:1069 (z_parameter.c); oot-patch-soh.py:1077 (z_en_dnt_demo.c) |
| `fix_broken_giants_knife` | Sim | 1 | Auditar bugfix | z_parameter: bits de inventário das espadas. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:1095 (z_parameter.c) |
| `fix_camera_drift` | Sim | 1 | Auditar bugfix | z_camera/z_olib: revisar trigonometria existente. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:865 (z_camera.c); oot-patch-soh.py:909 (z_olib.c) |
| `fix_camera_swing` | Sim | 1 | Auditar bugfix | z_camera: colisão/transição perto da parede. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:880 (z_camera.c) |
| `fix_camera_surface_hop` | Sim | 1 | Auditar bugfix | z_camera: transição ao emergir. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:2088 (z_camera.c); oot-patch-soh.py:2118 (z_camera.c) |
| `fix_ledge_swing_rate` | Sim | 1 | Auditar bugfix | z_camera: câmera pendurada. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:903 (z_camera.c) |
| `fix_menu_lr` | Sim | 1 | Auditar bugfix | Kaleido: cores L/R (agente 2). Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:924 (z_kaleido_scope.c) |
| `fix_dungeon_entrance_icons` | Sim | 1 | Auditar bugfix | z_map_exp: marcadores (agente 2). Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:936 (z_map_exp.c) |
| `fix_two_handed_idle` | Sim | 1 | Auditar bugfix | z_player: idle/equipamento. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:1145 (z_player.c) |
| `fix_gerudo_warrior_clothes` | Sim | 1 | Auditar bugfix | En_Ge3: comparar revisões N64. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:949 (z_en_ge3.c) |
| `fix_eyes_open_sleeping` | Sim | 1 | Auditar bugfix | z_player: olhos em cue da intro. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:960 (z_player.c) |
| `fix_silver_rupee_jingle` | Sim | 1 | Auditar bugfix | En_G_Switch: som (agente 3). Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:969 (z_en_g_switch.c) |
| `fix_darunia_dance` | Sim | 1 | Auditar bugfix | En_Du: sincronização de animação. Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | oot-patch-soh.py:990 (z_en_du.c); oot-patch-soh.py:995 (z_en_du.c); oot-patch-soh.py:999 (z_en_du.c) |
| `fix_vanishing_paths` | Sim | 1 | Auditar bugfix | Renderer: fidelidade de caminhos (agente 1). Reproduzir no donor USA 1.0 antes de corrigir; sem toggle de bug. | registro / subsistema correspondente |

## Cheats (24)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `cheat_infinite_money` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_infinite_health` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_infinite_ammo` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_infinite_magic` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_infinite_nayrus_love` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_freeze_time` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_no_item_restrictions` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_disable_sandstorm` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_moon_jump_on_l` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_bomb_timer_percent` | Sim | 100 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_hookshot_reach_percent` | Sim | 100 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_no_redead_freeze` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_fireproof_deku_shield` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_infinite_epona_boost` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_deku_stick` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_hookshot_everything` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_super_tunic` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_shield_two_handed` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_drops_dont_despawn` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_no_fish_despawn` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_no_bugs_despawn` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_gs_targetable` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_no_keese_guay_target` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | registro / subsistema correspondente |
| `cheat_dampe_always_win` | Sim | 0 | Não na base | Trapaça explícita altera dificuldade/regras; preservar vanilla. | oot-patch-soh.py:1164 (z_en_tk.c); oot-patch-soh.py:1169 (z_en_tk.c) |

## Graphics (28)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `max_resolution` | Sim | 640 | Adaptar agora / agente 1 | Quatro presets fixos top 4:3; 320/480/640/1024 de largura; touch inferior fixo. | registro / subsistema correspondente |
| `retro_filter` | Sim | 0 | Agente 1 / próxima QoL | Scanlines ou CRT leve na composição superior; intensidade opcional, off; sem RGB mask/grid ou resolução forçada. | registro / subsistema correspondente |
| `retro_filter_strength` | Sim | 50 | Agente 1 / próxima QoL | Scanlines ou CRT leve na composição superior; intensidade opcional, off; sem RGB mask/grid ou resolução forçada. | registro / subsistema correspondente |
| `retro_filter_tv` | Sim | 1 | Futuro | Curvatura/cantos podem ocultar imagem; shader opcional só após comparação. | registro / subsistema correspondente |
| `retro_filter_brightness_base` | Não | -1 | Excluir | Contabilidade interna de gamma OnionOS. | registro / subsistema correspondente |
| `resolution_target_ms` | Sim | 30 | Laboratório | DRS exige recriação segura de FBO, memória, histerese e medição Mali; presets primeiro. | registro / subsistema correspondente |
| `brightness` | Sim | 0 | Não na base | Política de display BananaOS; gamma top neutro só se pedido, não usar registradores Miyoo. | registro / subsistema correspondente |
| `screen_contrast` | Sim | -1 | Não na base | Política de display BananaOS; gamma top neutro só se pedido, não usar registradores Miyoo. | registro / subsistema correspondente |
| `screen_hue` | Sim | -1 | Não na base | Política de display BananaOS; gamma top neutro só se pedido, não usar registradores Miyoo. | registro / subsistema correspondente |
| `screen_saturation` | Sim | -1 | Não na base | Política de display BananaOS; gamma top neutro só se pedido, não usar registradores Miyoo. | registro / subsistema correspondente |
| `texture_filter` | Sim | 1 | Agente 1 | Tabelas de rasterizador CPU não transferem; manter three-point RDP fiel. | registro / subsistema correspondente |
| `exact_filter_close` | Sim | 6 | Agente 1 | Tabelas de rasterizador CPU não transferem; manter three-point RDP fiel. | registro / subsistema correspondente |
| `close_filter_mode` | Sim | 0 | Agente 1 | Tabelas de rasterizador CPU não transferem; manter three-point RDP fiel. | registro / subsistema correspondente |
| `dither` | Sim | 1 | Adaptar agora / agente 1 | Comando RDP original (conceito Miyoo modo 2), não Bayer genérico nem GL_DITHER; inferior intocado. | registro / subsistema correspondente |
| `pause_menu_320` | Não | 1 | Agentes 1/2 / laboratório | Avaliar alvos UI separados e captura; coordenadas originais, sem toggles prematuros. | registro / subsistema correspondente |
| `file_select_320` | Não | 1 | Agentes 1/2 / laboratório | Avaliar alvos UI separados e captura; coordenadas originais, sem toggles prematuros. | registro / subsistema correspondente |
| `sharp_text_boxes` | Sim | 0 | Agentes 1/2 / laboratório | Avaliar alvos UI separados e captura; coordenadas originais, sem toggles prematuros. | registro / subsistema correspondente |
| `opaque_text_boxes` | Sim | 0 | Não na base | Suprime transparência original para economizar CPU. | oot-patch.py:621 (z_message.c); oot-patch.py:623 (z_message.c); oot-patch.py:625 (z_message.c) |
| `opaque_pause_menu` | Sim | 0 | Não na base | Suprime transparência original para economizar CPU. | registro / subsistema correspondente |
| `opaque_title_logo` | Não | 0 | Não na base | Suprime transparência original para economizar CPU. | oot-patch.py:874 (z_en_mag.c); oot-patch.py:880 (z_en_mag.c); oot-patch.py:883 (z_en_mag.c) |
| `light_halo_tolerance` | Sim | 100 | Agente 1 / laboratório | Diagnosticar consulta depth, não mascarar bugs com tolerância arbitrária. | oot-patch.py:926 (z_lights.c) |
| `old_reflections` | Não | 0 | Agente 1 | Corrigir texgen/reflexos; sem modo legado incorreto. | registro / subsistema correspondente |
| `fast_magnified_textures` | Não | 0 | Excluir | Referência relata regressão no Miyoo; sem evidência GPU. | registro / subsistema correspondente |
| `light_hit_marks` | Sim | 1 | Agente 1 / laboratório | Só eliminar trabalho comprovadamente invisível; preservar frames visíveis. | oot-patch-soh.py:2460 (z_eff_ss_hitmark.c) |
| `lens_flare` | Sim | 1 | Agente 1 | Preservar efeito original e corrigir halo/oclusão. | oot-patch.py:971 (z_kankyo.c); oot-patch.py:987 (z_kankyo.c) |
| `crack_fill` | Não | 1 | Agente 1 / laboratório | Diagnosticar seams de geometria/depth em GLES; não copiar preenchimento CPU. | registro / subsistema correspondente |
| `hd_title_logo` | Não | 1 | Excluir | Muda visual e depende de assets de terceiros. | registro / subsistema correspondente |
| `text_box_320` | Não | 0 | Agentes 1/2 / laboratório | Avaliar alvos UI separados e captura; coordenadas originais, sem toggles prematuros. | registro / subsistema correspondente |

## Performance (33)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `clock_guard` | Não | 1 | Excluir | Clocks de outro SoC; respeitar DVFS BananaOS. | registro / subsistema correspondente |
| `half_res_magnified` | Não | 1 | Excluir | Atalhos CPU reduzem qualidade; sem evidência Panfrost. | registro / subsistema correspondente |
| `half_res_cutout` | Não | 1 | Excluir | Atalhos CPU reduzem qualidade; sem evidência Panfrost. | registro / subsistema correspondente |
| `half_res_sky` | Não | 1 | Excluir | Atalhos CPU reduzem qualidade; sem evidência Panfrost. | registro / subsistema correspondente |
| `half_res_transparent` | Não | 1 | Excluir | Atalhos CPU reduzem qualidade; sem evidência Panfrost. | registro / subsistema correspondente |
| `half_res_water` | Não | 1 | Excluir | Atalhos CPU reduzem qualidade; sem evidência Panfrost. | registro / subsistema correspondente |
| `half_res_blend` | Não | 1 | Excluir | Atalhos CPU reduzem qualidade; sem evidência Panfrost. | registro / subsistema correspondente |
| `present_delay` | Não | 1 | Agente 5 / laboratório | Medir flips, swaps e deadlines; adiar apresentação custa latência. | registro / subsistema correspondente |
| `resolution_controller` | Não | 2 | Laboratório | DRS exige recriação segura de FBO, memória, histerese e medição Mali; presets primeiro. | registro / subsistema correspondente |
| `hud_accelerator` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `hud_small_on_accelerator` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `hud_changing_on_accelerator` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `lazy_triangle_setup` | Não | 0 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |
| `bg_accelerator` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `hud_fade_on_accelerator` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `text_box_accelerator` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `title_logo_320` | Não | 1 | Agentes 1/2 / laboratório | Acelerador 2D específico não transferível; aproveitar cache por conteúdo e composição GPU existentes. | registro / subsistema correspondente |
| `direct_color` | Não | 1 | Agente 1 / laboratório | Comparar caminho GLES, depth-point e captura canônica; sem readback integral por frame. | registro / subsistema correspondente |
| `direct_render` | Não | 1 | Agente 1 / laboratório | Comparar caminho GLES, depth-point e captura canônica; sem readback integral por frame. | registro / subsistema correspondente |
| `depth_points` | Não | 1 | Agente 1 / laboratório | Comparar caminho GLES, depth-point e captura canônica; sem readback integral por frame. | registro / subsistema correspondente |
| `always_downscale` | Não | 0 | Agente 1 / laboratório | Comparar caminho GLES, depth-point e captura canônica; sem readback integral por frame. | registro / subsistema correspondente |
| `deferred_real_frame` | Não | 1 | Agente 5 / laboratório | Medir flips, swaps e deadlines; adiar apresentação custa latência. | registro / subsistema correspondente |
| `sort_opaque` | Não | 1 | Excluir | Reordenação de display lists arrisca blend/depth; preservar coalescência adjacente ordenada. | registro / subsistema correspondente |
| `sort_batch` | Não | 120 | Excluir | Reordenação de display lists arrisca blend/depth; preservar coalescência adjacente ordenada. | registro / subsistema correspondente |
| `fused_draw` | Não | 1 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |
| `sky_premix` | Não | 1 | Agente 1 / laboratório | Avaliar equivalente shader/cache com teste de pixels e timing físico, não copiar CPU. | registro / subsistema correspondente |
| `premix_scrolling` | Não | 2 | Agente 1 / laboratório | Avaliar equivalente shader/cache com teste de pixels e timing físico, não copiar CPU. | registro / subsistema correspondente |
| `crop_transparent` | Não | 1 | Agente 1 / laboratório | Avaliar equivalente shader/cache com teste de pixels e timing físico, não copiar CPU. | registro / subsistema correspondente |
| `stream_draw` | Não | 1 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |
| `steal_lines` | Não | 1 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |
| `pin_cores` | Não | 1 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |
| `realtime_priority` | Não | 1 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |
| `realtime_draw` | Não | 0 | Excluir porte direto | Raster CPU/divisão de cores distinta; sem afinidade ou RT arbitrários. | registro / subsistema correspondente |

## Diagnostics (8)

| Chave | Menu | Padrão Miyoo | Decisão | Implementação / motivo RG DS | Pista nos scripts da referência |
|---|---|---|---|---|---|
| `reload_overlays` | Não | 1 | Correção estrutural | Reset estático do overlay é requisito de runtime; conferir donor e patches existentes. | registro / subsistema correspondente |
| `perf_trace` | Não | 0 | Agente 5 / laboratório | Coleta opt-in e logs privados; usar telemetria existente, sem duplicar. | registro / subsistema correspondente |
| `frame_trace` | Não | 0 | Agente 5 / laboratório | Coleta opt-in e logs privados; usar telemetria existente, sem duplicar. | registro / subsistema correspondente |
| `test_warp` | Não | -1 | Laboratório | Modo privado com save isolado; nunca menu público ou SRAM real. | registro / subsistema correspondente |
| `test_warp_adult` | Não | 0 | Laboratório | Modo privado com save isolado; nunca menu público ou SRAM real. | registro / subsistema correspondente |
| `hidden_stats` | Não | 0 | Agente 5 / laboratório | Coleta opt-in e logs privados; usar telemetria existente, sem duplicar. | registro / subsistema correspondente |
| `slow_capture_ms` | Não | 0 | Agente 5 / laboratório | Coleta opt-in e logs privados; usar telemetria existente, sem duplicar. | registro / subsistema correspondente |
| `slow_capture_after` | Não | 0 | Agente 5 / laboratório | Coleta opt-in e logs privados; usar telemetria existente, sem duplicar. | registro / subsistema correspondente |

## Aceite

1. Integrar interfaces existentes sem tocar em área alheia; esconder opções sem efeito e reportar falha de persistência.
2. A: verificar quebra de página, escolha, AWAIT, TEXTID, evento, ocarina, texto não pulável e A mantido. Start: intro inicial, entrada da dungeon, transição original, flags, save, aprendizado de música e comportamento fora do contexto.
3. Adicionar QoL selecionadas uma a uma; ROM-free/CI não prova gameplay real. Comparar donor com USA 1.0 e validar aparelho.
4. Resolução, dither e CRT: comparar topo, inferior e touch, mesma cena, poses distintas e p95/p99; distinguir swap de flip físico.

Nenhum código ou asset da referência foi importado nesta auditoria; nenhum recurso novo está declarado integrado.
