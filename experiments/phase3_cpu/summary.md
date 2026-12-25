# Resumo offline — cpu_flags_report.py

Ferramenta: aarch64-buildroot-linux-gnu-gcc.br_real (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0
Binutils/LD: GNU ld (GNU Binutils) 2.43.1
root=187bb92e49466f5586a6da11594ab156d599702b donor=2e5f586466b95fd64eb82914a1fc5e83e3de3f94

## Somas dos módulos-núcleo (bytes; size_text = campo text do GNU size)

| módulo | base_o2 | mtune_a55_o2 | base_os | mtune_a55_os | base_o3 | mtune_a55_o3 | mtune_a55_o2_sections | mtune_a55_o2_min |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| rgds_panel | 35866 | 36414 | 24250 | 24218 | 67582 | 67354 | 36097 | 34510 |
| rgds_replay_record | 5810 | 5850 | 4622 | 4622 | 5986 | 6002 | 5787 | 5378 |
| rgds_replay_state | 5280 | 5308 | 3756 | 3748 | 5316 | 5308 | 5304 | 5196 |
| gfx_rgds_gles | 35901 | 36021 | 29621 | 29613 | 37677 | 37709 | 36095 | 31941 |
| banana_game_loop | 9661 | 9557 | 6912 | 6916 | 9545 | 9489 | 9482 | 8181 |
| banana_audio | 3782 | 3798 | 3383 | 3383 | 4782 | 4750 | 3974 | 3246 |
| native_audio | 5454 | 5414 | 4727 | 4727 | 6574 | 6534 | 5327 | 4654 |
| donor_gfx_pc | 44324 | 44440 | 35383 | 35419 | 74304 | 74728 | 44701 | 42120 |
| donor_audio_microcode | 8515 | 8595 | 7088 | 7088 | 21207 | 21031 | 8404 | 7395 |
| **TOTAL size_text** | 154593 | 155397 | 119742 | 119734 | 232973 | 232905 | 155171 | 142621 |
| **TOTAL text** | 129512 | 130284 | 98896 | 98888 | 205500 | 206112 | 130168 | 130284 |
| **TOTAL rodata** | 12313 | 12337 | 10414 | 10414 | 13321 | 13249 | 12067 | 12337 |
| **TOTAL eh_frame** | 12768 | 12776 | 10432 | 10432 | 14152 | 13544 | 12936 | 0 |
| **TOTAL data** | 281 | 281 | 285 | 285 | 284 | 284 | 278 | 281 |
| **TOTAL bss** | 3127369 | 3127369 | 3127253 | 3127253 | 3127369 | 3127369 | 3127190 | 3127369 |
| **TOTAL func_sum** | 128708 | 128776 | 98896 | 98888 | 204664 | 204656 | 130168 | 128776 |

## Extra (Os seletivo) — text/rodata por módulo

| módulo | base_o2 text | mtune_os text | delta % |
|---|---:|---:|---:|
| rgds_settings_store | 2036 | 1804 | -11.4% |
| rgds_settings_panel | 2136 | 1588 | -25.7% |
| platform_ui | 7420 | 5264 | -29.1% |
| platform_identity | 1876 | 1300 | -30.7% |
| platform_settings | 2216 | 2076 | -6.3% |
| banana_platform | 13704 | 10900 | -20.5% |
| runtime_telemetry | 5400 | 5012 | -7.2% |
| runtime_audio | 1128 | 968 | -14.2% |
| perf_overlay | 15444 | 12696 | -17.8% |
| native_sram | 1208 | 964 | -20.2% |
| frame_clock | 5096 | 3916 | -23.2% |
| dobra_frame | 1548 | 1500 | -3.1% |
| rgds_compositor | 3168 | 2876 | -9.2% |
| rgds_render_targets | 6104 | 4732 | -22.5% |
| rgds_shader_source | 7728 | 6096 | -21.1% |
| rgds_texture_resources | 3340 | 2980 | -10.8% |

## Funções-chave (size/instructions/calls)

| módulo/função | base_o2 | mtune_a55_o2 | base_os | mtune_a55_os | mtune_a55_o3 |
|---|---:|---:|---:|---:|---:|
| rgds_panel/rgds_panel_draw | 12380/3096/115 | 12708/3180/115 | 9944/2486/153 | 9932/2483/153 | 19268/4820/46 |
| rgds_panel/rgds_panel_poll | 5376/1344/24 | 5344/1336/24 | 3464/866/40 | 3444/861/40 | 6860/1716/17 |
| rgds_replay_record/rgds_record_append | 3192/798/6 | 3188/800/6 | 2116/529/23 | 2116/529/23 | 3404/852/8 |
| rgds_replay_record/rgds_record_publish_sealed | 924/232/0 | 924/232/0 | 572/143/4 | 572/143/4 | 1008/252/0 |
| rgds_replay_record/rgds_record_upload | 240/62/8 | 252/64/8 | 240/60/8 | 240/60/8 | 252/64/8 |
| rgds_replay_state/rgds_replay_apply | 4932/1233/41 | 4956/1239/41 | 3048/762/47 | 3040/760/47 | 4956/1239/41 |
| gfx_rgds_gles/draw_recorded_impl | 2908/728/52 | 2884/724/52 | 1912/478/52 | 1904/476/52 | 3052/764/55 |
| gfx_rgds_gles/draw_geometry | 856/216/6 | 856/216/6 | 712/178/5 | 712/178/5 | 848/212/6 |
| gfx_rgds_gles/submit_replay_batch | 588/147/5 | 556/140/5 | 520/130/5 | 520/130/5 | 556/140/5 |
| gfx_rgds_gles/rgds_gles_record_batch | 756/191/7 | 760/192/7 | 676/169/8 | 676/169/8 | 1044/264/6 |
| gfx_rgds_gles/rgds_gles_record_seal | 440/112/10 | 440/112/10 | 368/92/9 | 368/92/9 | 808/204/12 |
| gfx_rgds_gles/rgds_gles_compose | 296/74/7 | 296/76/7 | 216/54/6 | 216/54/6 | 436/112/10 |
| gfx_rgds_gles/rgds_gles_open | 4848/1212/193 | 4848/1212/193 | 3656/914/123 | 3656/914/123 | 4848/1212/193 |
| gfx_rgds_gles/ensure_canonical | 1688/424/58 | 1688/424/58 | 1380/345/54 | 1380/345/54 | 1688/424/58 |
| banana_game_loop/logic_record | 2172/544/78 | 2108/528/78 | 1240/310/61 | 1244/311/61 | 2112/528/78 |
| banana_game_loop/PortRgds_RunUpdate | 656/164/15 | 656/164/15 | 536/134/17 | 536/134/17 | 644/161/15 |
| banana_game_loop/refresh_ranges | 440/112/8 | 432/108/8 | 368/92/7 | 368/92/7 | 432/108/8 |
| banana_game_loop/wait_until | 436/109/12 | 428/108/12 | 284/71/8 | 284/71/8 | 428/108/12 |
| banana_game_loop/service_due_audio | 336/87/12 | 340/88/12 | 92/23/4 | 92/23/4 | 324/84/11 |
| banana_game_loop/Port3ds_AudioTaskRun | 140/35/3 | 140/36/3 | 108/27/3 | 108/27/3 | 140/36/3 |
| banana_game_loop/PortRgds_AudioRangeOk | 112/31/0 | 108/28/0 | 112/28/0 | 112/28/0 | 108/28/0 |
| banana_audio/Port3ds_AudioSubmit | 908/227/7 | 900/228/7 | 704/176/10 | 704/176/10 | 1748/440/7 |
| banana_audio/rgds_audio_observe_queue | 208/52/1 | 208/52/1 | 172/43/1 | 172/43/1 | 208/52/1 |
| banana_audio/rgds_audio_stats | 136/37/1 | 136/36/1 | 128/32/1 | 128/32/1 | 136/36/1 |
| banana_audio/report_signal | 156/40/1 | 156/40/1 | 148/37/1 | 148/37/1 | 156/40/1 |
| native_audio/rgds_audio_mix_player | 368/92/3 | 368/92/3 | 352/88/2 | 352/88/2 | 956/240/18 |
| native_audio/rgds_audio_envelope | 388/97/5 | 388/100/5 | 360/90/3 | 360/90/3 | 388/100/5 |
| native_audio/sequence_bytes | 188/47/0 | 188/48/0 | 180/45/0 | 180/45/0 | 504/128/0 |
| native_audio/rgds_audio_dma_sample_data | 1072/268/3 | 1072/268/3 | 964/241/3 | 964/241/3 | 1072/268/3 |
| donor_gfx_pc/gfx_run_dl | 13020/3255/58 | 13012/3256/58 | 10600/2650/79 | 10640/2660/79 | 16056/4016/37 |
| donor_gfx_pc/gfx_sp_tri1_impl | 12540/3136/62 | 12396/3100/62 | 11284/2821/73 | 11280/2820/73 | 23260/5816/72 |
| donor_gfx_pc/gfx_pack_tri | 1144/286/2 | 1140/288/2 | 988/247/3 | 988/247/3 | 1964/492/4 |
| donor_gfx_pc/gfx_texture_cache_lookup | 1532/383/8 | 1552/388/8 | — | — | — |
| donor_gfx_pc/gfx_dp_load_tile | 2208/552/1 | 2188/548/1 | 936/234/6 | 936/234/6 | 3032/760/1 |
| donor_gfx_pc/gfx_upload_texture | 836/209/2 | 828/208/2 | 592/148/2 | 592/148/2 | 944/236/2 |
| donor_audio_microcode/PortAudio_RunTask | 1048/262/24 | 1040/260/24 | 828/207/24 | 828/207/24 | 7300/1825/31 |
| donor_audio_microcode/aADPCMdecImpl | 216/56/4 | 216/56/4 | 200/50/3 | 200/50/3 | 216/56/4 |
| donor_audio_microcode/adpcm_dec_scalar | 552/141/1 | 564/144/1 | 456/114/2 | 456/114/2 | 868/220/1 |
| donor_audio_microcode/aMixImpl | 48/12/0 | 48/12/0 | 48/12/0 | 48/12/0 | 48/12/0 |
| donor_audio_microcode/mix_scalar | 300/78/0 | 300/76/0 | 180/45/2 | 180/45/2 | 2164/544/0 |
| donor_audio_microcode/aEnvMixerImpl | 320/80/2 | 320/80/2 | 304/76/3 | 304/76/3 | 320/80/2 |
| donor_audio_microcode/envmix_scalar | 392/98/1 | 388/100/1 | 324/81/3 | 324/81/3 | 484/124/1 |
| donor_audio_microcode/aResampleImpl | 568/144/7 | 576/144/7 | 520/130/8 | 520/130/8 | 1552/388/7 |
| donor_audio_microcode/aFilterImpl | 628/160/12 | 628/160/12 | 524/131/11 | 524/131/11 | 952/240/13 |
| donor_audio_microcode/aInterleaveImpl | 156/39/0 | 156/40/0 | 148/37/0 | 148/37/0 | 916/232/0 |
| rgds_settings_store/rgds_settings_default_path | 136/34/2 | 136/36/2 | 132/33/2 | 132/33/2 | 136/36/2 |
| rgds_settings_store/rgds_settings_store_load | 1108/278/29 | 1072/268/29 | 972/243/28 | 984/246/28 | 1136/284/32 |
