# ROM-free fixture build. Production module builds must use real headers.
CC ?= cc
AR ?= ar
CFLAGS ?= -O2
WARN = -std=c11 -Wall -Wextra -Werror
HOST_INC = -Icontracts -Iport
SDL_TEST_INC = -Icontracts/sdl2
SDL_TEST_LIBS ?= -l:libSDL2-2.0.so.0
SDL_TEST_GL_DRIVER ?= libGL.so.1
MODULES = gfx_rgds_gles rgds_shader_source rgds_texture_resources rgds_replay_record rgds_replay_state rgds_compositor rgds_render_targets rgds_panel banana_platform platform_identity platform_controller platform_evdev platform_lifecycle platform_display platform_settings platform_ui banana_audio frame_clock panel_frame rgds_settings rgds_settings_store rgds_settings_panel perf_overlay rgds_autosave rgds_savestate
.PHONY: all test clean target-modules host-module-census
all: test
test: build/cartridge_fixture build/native_sram_fixture build/tmem_fixture build/gpu_timer_fixture build/mote_fixture build/pose_fixture
build/logic_trace_timing_fixture: port/logic_trace_timing.h tests/logic_trace_timing_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/logic_trace_timing_fixture.c -o $@

build/pose_fixture: port/rgds_pose.h port/rgds_clip.h tests/pose_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -fsanitize=undefined -fno-sanitize-recover=undefined -Iport tests/pose_fixture.c -o $@
build/mote_fixture: port/rgds_mote_trace.h tests/mote_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/mote_fixture.c -o $@
build/gpu_timer_fixture: port/rgds_gpu_timer.h tests/gpu_timer_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/gpu_timer_fixture.c -o $@
build/tmem_fixture: port/rgds_tmem.h port/native_texture_order.h tests/tmem_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -fsanitize=undefined -fno-sanitize-recover=undefined -Iport tests/tmem_fixture.c -o $@
build/native_sram_fixture: port/native_sram.c port/native_sram.h port/rgds_autosave.h tests/native_sram_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -fsanitize=undefined -fno-sanitize-recover=undefined -Iport port/native_sram.c tests/native_sram_fixture.c -o $@
build/cartridge_fixture: port/native_cartridge.c port/native_cartridge.h tests/cartridge_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/native_cartridge.c tests/cartridge_fixture.c -o $@
# Inventory only: no compilation, assets or donor needed.
host-module-census:
	@printf 'port/%s.c\n' $(MODULES)
build:
	mkdir -p $@
build/native_vrom_lookup_fixture: port/native_vrom_lookup.c port/native_vrom_lookup.h tests/native_vrom_lookup_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -fsanitize=undefined -fno-sanitize-recover=undefined port/native_vrom_lookup.c tests/native_vrom_lookup_fixture.c -o $@

build/native_arena_fixture: port/native_arena.c port/native_arena.h tests/native_arena_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -fsanitize=undefined -fno-sanitize-recover=undefined port/native_arena.c tests/native_arena_fixture.c -o $@

build/render_targets_fixture: port/rgds_render_targets.c port/rgds_render_targets.h port/rgds_target_types.h port/gfx_rgds_gles.h port/gl_dispatch.h tests/render_targets_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/rgds_render_targets.c tests/render_targets_fixture.c -o $@

build/compositor_fixture: port/rgds_compositor.c port/rgds_compositor.h port/panel_frame.c port/panel_frame.h port/perf_overlay.h port/gfx_rgds_gles.h port/gl_dispatch.h tests/compositor_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/rgds_compositor.c port/panel_frame.c tests/compositor_fixture.c -o $@

build/replay_state_fixture: port/rgds_replay_state.c port/rgds_replay_state.h port/rgds_draw_state.h port/rgds_target_types.h port/rgds_register_state.h port/rgds_replay_record.h port/rgds_alpha_proof.h port/rgds_alpha_pass_lab.h port/rgds_batch_census.h port/rgds_replay_vertices.h port/rgds_shader_program.h port/rgds_shader_source.h port/rgds_cc9_analysis.h port/rgds_texture_resources.h port/rgds_shader_index.h port/gfx_rgds_gles.h port/gl_dispatch.h tests/replay_state_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/rgds_replay_state.c tests/replay_state_fixture.c -o $@

build/shader_pool_fixture: port/rgds_shader_pool.h port/rgds_shader_index.h port/rgds_shader_program.h port/rgds_shader_source.h port/gfx_rgds_gles.h tests/shader_pool_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -fsanitize=undefined -fno-sanitize-recover=undefined tests/shader_pool_fixture.c -o $@
build/shader_pool_reference_fixture: port/rgds_shader_pool.h port/rgds_shader_index.h port/rgds_shader_program.h port/rgds_shader_source.h port/gfx_rgds_gles.h tests/shader_pool_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -DRGDS_P2_SHADER_INDEX=0 -fsanitize=undefined -fno-sanitize-recover=undefined tests/shader_pool_fixture.c -o $@

build/material_key_fixture: port/rgds_shader_source.c port/rgds_shader_source.h port/rgds_cc9_analysis.h port/rgds_material_key_lab.h port/gfx_rgds_gles.h tests/material_key_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c tests/material_key_fixture.c -o $@
build/material_key_reference_fixture: port/rgds_shader_source.c port/rgds_shader_source.h port/rgds_cc9_analysis.h port/rgds_material_key_lab.h port/gfx_rgds_gles.h tests/material_key_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -DRGDS_P2_CC9_SPECIALIZE=0 -fsanitize=undefined -fno-sanitize-recover=undefined port/rgds_shader_source.c tests/material_key_fixture.c -o $@

build/alpha_proof_fixture: port/rgds_alpha_proof.h port/rgds_alpha_pass_lab.h port/rgds_shader_source.h port/rgds_cc9_analysis.h port/gfx_rgds_gles.h tests/alpha_proof_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -fsanitize=undefined -fno-sanitize-recover=undefined tests/alpha_proof_fixture.c -o $@

build/replay_vertices_fixture: port/rgds_replay_vertices.h tests/replay_vertices_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport -fsanitize=undefined -fno-sanitize-recover=undefined tests/replay_vertices_fixture.c -o $@
build/replay_vertices_candidate_fixture: port/rgds_replay_vertices.h tests/replay_vertices_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport -DRGDS_P6_VERTEX_PACK=1 -fsanitize=undefined -fno-sanitize-recover=undefined tests/replay_vertices_fixture.c -o $@
build/replay_vertices_bench: port/rgds_replay_vertices.h tests/replay_vertices_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/replay_vertices_fixture.c -o $@

build/replay_record_fixture: port/rgds_replay_record.c port/rgds_replay_record.h port/rgds_register_state.h port/rgds_alpha_proof.h port/rgds_alpha_pass_lab.h port/rgds_batch_census.h port/rgds_replay_vertices.h port/rgds_shader_program.h port/rgds_texture_resources.h port/rgds_shader_source.h port/rgds_cc9_analysis.h port/gfx_rgds_gles.h port/gl_dispatch.h tests/replay_record_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/rgds_replay_record.c tests/replay_record_fixture.c -o $@

build/texture_resources_fixture: port/rgds_texture_resources.c port/rgds_texture_resources.h port/gfx_rgds_gles.h port/gl_dispatch.h tests/texture_resources_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/rgds_texture_resources.c tests/texture_resources_fixture.c -o $@

build/gles_fixture.so: port/perf_overlay.c port/perf_overlay.h port/frame_clock.h port/panel_frame.c port/panel_frame.h port/panel_frame.h port/gfx_rgds_gles.c port/record_trace_timing.h port/rgds_shader_pool.h port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c port/rgds_render_targets.h port/rgds_compositor.h port/rgds_replay_state.h port/rgds_draw_state.h port/rgds_target_types.h port/rgds_register_state.h port/rgds_replay_record.h port/rgds_alpha_proof.h port/rgds_alpha_pass_lab.h port/rgds_batch_census.h port/rgds_replay_vertices.h port/rgds_shader_program.h port/rgds_texture_resources.h port/rgds_shader_source.h port/rgds_cc9_analysis.h port/gl_dispatch.h port/gfx_rgds_gles.h port/rgds_shader_index.h tests/gles_fixture.c port/p2r_stall.h | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -fPIC -shared port/perf_overlay.c port/panel_frame.c port/gfx_rgds_gles.c port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c tests/gles_fixture.c -o $@
build/gles_fixture_vertex_pack.so: port/perf_overlay.c port/perf_overlay.h port/frame_clock.h port/panel_frame.c port/panel_frame.h port/panel_frame.h port/gfx_rgds_gles.c port/record_trace_timing.h port/rgds_shader_pool.h port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c port/rgds_render_targets.h port/rgds_compositor.h port/rgds_replay_state.h port/rgds_draw_state.h port/rgds_target_types.h port/rgds_register_state.h port/rgds_replay_record.h port/rgds_alpha_proof.h port/rgds_alpha_pass_lab.h port/rgds_batch_census.h port/rgds_replay_vertices.h port/rgds_shader_program.h port/rgds_texture_resources.h port/rgds_shader_source.h port/rgds_cc9_analysis.h port/gl_dispatch.h port/gfx_rgds_gles.h port/rgds_shader_index.h tests/gles_fixture.c port/p2r_stall.h | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -DRGDS_P6_VERTEX_PACK=1 -fPIC -shared port/perf_overlay.c port/panel_frame.c port/gfx_rgds_gles.c port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c tests/gles_fixture.c -o $@
build/gles_fixture_cc9_reference.so: port/perf_overlay.c port/perf_overlay.h port/frame_clock.h port/panel_frame.c port/panel_frame.h port/panel_frame.h port/gfx_rgds_gles.c port/record_trace_timing.h port/rgds_shader_pool.h port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c port/rgds_render_targets.h port/rgds_compositor.h port/rgds_replay_state.h port/rgds_draw_state.h port/rgds_target_types.h port/rgds_register_state.h port/rgds_replay_record.h port/rgds_alpha_proof.h port/rgds_alpha_pass_lab.h port/rgds_batch_census.h port/rgds_replay_vertices.h port/rgds_shader_program.h port/rgds_texture_resources.h port/rgds_shader_source.h port/rgds_cc9_analysis.h port/gl_dispatch.h port/gfx_rgds_gles.h port/rgds_shader_index.h tests/gles_fixture.c port/p2r_stall.h | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) -DRGDS_P2_CC9_SPECIALIZE=0 -DRGDS_P2_BYTE_TEXTURES=0 -DRGDS_P2_BYTE_COLOR=0 -DRGDS_P2_DISCARD_UPPER_DEPTH=0 -DRGDS_P2_LAZY_CANONICAL=0 -DRGDS_P2_EXPLICIT_LOD=0 -DRGDS_P2_EFFECTIVE_STATE=0 -DRGDS_P2_HIDDEN_CANONICAL=0 -DRGDS_P2_BYTE_ALPHA=0 -DRGDS_P2_FOG_AFTER_ALPHA=0 -DRGDS_P2_FOG_WEIGHTS=0 -DRGDS_P2_PACKED_DITHER=0 -DRGDS_P2_FILTER_BOUNDS=0 -DRGDS_P2_SINGLE_TEXEL=0 -DRGDS_P2_DEPTH_ONLY=0 -DRGDS_P2_EARLY_CYCLE0=0 -DRGDS_P2_STRIP_FILTER=0 -DRGDS_P2_LIVE_SAMPLERS=0 -DRGDS_P2_ELIDE_NO_EFFECT=0 -DRGDS_P2_COMPOSE_DISCARD=0 -DRGDS_P2_DECAL_ALIASES=0 -DRGDS_P2_REPLAY_FBO=0 -DRGDS_P2_COMPOSE_PLAIN=0 -DRGDS_P2_PANEL_DIRTY=0 -DRGDS_P2_COMPOSE_STATE=0 -DRGDS_P2_SHADER_INDEX=0 -DRGDS_P2_SCOPED_REPLAY=0 -DRGDS_P2_DRAW_VARIANTS=0 -DRGDS_P2_DEFER_ALPHA_TEXTURES=0 -DRGDS_P2_ELIDE_EMPTY_SCISSOR=0 -DRGDS_P2_ELIDE_CONST_ALPHA=0 -fPIC -shared port/perf_overlay.c port/panel_frame.c port/gfx_rgds_gles.c port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c tests/gles_fixture.c -o $@
build/panel_fixture: port/panel_frame.c port/panel_frame.h port/panel_frame.h port/rgds_panel.c port/rgds_panel.h tests/panel_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/panel_frame.c port/rgds_panel.c tests/panel_fixture.c -lm -o $@
build/clock_fixture: port/frame_clock.c port/frame_clock.h tests/clock_fixture.c port/p2r_stall.h port/audio_pump_clock.h | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/frame_clock.c tests/clock_fixture.c -o $@
build/runtime_audio_fixture: port/runtime_audio.c port/runtime_audio.h port/audio_pump_clock.h port/p2r_stall.h port/banana_platform.h port/native_diag.h tests/runtime_audio_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/runtime_audio.c tests/runtime_audio_fixture.c -o $@

build/runtime_capture_fixture: port/runtime_capture.c port/runtime_capture.h port/gfx_rgds_gles.h port/banana_platform.h port/native_texture_order.h tests/runtime_capture_fixture.c $(wildcard port/*.h) | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) port/runtime_capture.c tests/runtime_capture_fixture.c -o $@

build/audio_pump_clock_fixture: port/audio_pump_clock.h tests/audio_pump_clock_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/audio_pump_clock_fixture.c -o $@
build/sdl_fixture: $(addprefix port/,$(addsuffix .c,$(MODULES))) $(wildcard port/*.h) tests/sdl_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -DRGDS_PLATFORM_TESTING $(HOST_INC) $(SDL_TEST_INC) port/panel_frame.c port/gfx_rgds_gles.c port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c port/rgds_panel.c port/banana_platform.c port/platform_identity.c port/platform_controller.c port/platform_evdev.c port/platform_lifecycle.c port/platform_display.c port/platform_settings.c port/platform_ui.c port/banana_audio.c port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_panel.c port/perf_overlay.c tests/sdl_fixture.c $(SDL_TEST_LIBS) -lm -o $@
build/banana_backlight_fixture: port/banana_backlight.h tests/banana_backlight_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/banana_backlight_fixture.c -o $@
build/desktop_input_fixture: port/desktop_input.h tests/desktop_input_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/desktop_input_fixture.c -o $@

build/platform_evdev_fixture: port/platform_evdev.c port/platform_evdev.h port/platform_lifecycle.c port/platform_lifecycle.h port/platform_controller.c $(wildcard port/*.h) tests/platform_evdev_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport $(SDL_TEST_INC) port/platform_evdev.c port/platform_lifecycle.c port/platform_controller.c tests/platform_evdev_fixture.c $(SDL_TEST_LIBS) -o $@

build/platform_controller_fixture: port/platform_controller.c port/platform_controller.h port/banana_physical_input.h port/banana_hotkeys.h port/banana_input_remap.h port/rgds_settings.h tests/platform_controller_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport $(SDL_TEST_INC) port/platform_controller.c tests/platform_controller_fixture.c $(SDL_TEST_LIBS) -o $@

build/platform_identity_fixture: port/platform_identity.c port/platform_identity.h port/banana_physical_input.h tests/platform_identity_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/platform_identity.c tests/platform_identity_fixture.c -o $@

build/banana_physical_input_fixture: port/banana_physical_input.h tests/banana_physical_input_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/banana_physical_input_fixture.c -o $@

build/banana_hotkeys_fixture: port/banana_hotkeys.h tests/banana_hotkeys_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/banana_hotkeys_fixture.c -o $@

build/rgds_settings_store_fixture: port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h port/rgds_menu_font.h tests/rgds_settings_store_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -DRGDS_SETTINGS_TESTING -Iport port/rgds_settings.c port/rgds_settings_store.c tests/rgds_settings_store_fixture.c -o $@

build/phase3_settings_path_semantics: port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h tests/phase3_settings_path_semantics.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/rgds_settings.c port/rgds_settings_store.c tests/phase3_settings_path_semantics.c -o $@

build/rgds_settings_fixture: port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h port/rgds_menu_font.h tests/rgds_settings_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -DRGDS_SETTINGS_TESTING -Iport port/rgds_settings.c port/rgds_settings_store.c tests/rgds_settings_fixture.c -o $@

build/rgds_settings_platform_fixture: port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h port/rgds_menu_font.h port/platform_settings.c port/platform_settings.h port/rgds_panel.h port/banana_input_remap.h port/abi/port_minimap.h port/gfx_rgds_gles.h port/perf_overlay.h port/frame_clock.h port/gl_dispatch.h port/p2r_stall.h port/abi/gfx_cc.h contracts/gfx_rendering_api.h tests/rgds_settings_platform_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport -Iport/abi -Icontracts port/rgds_settings.c port/rgds_settings_store.c port/platform_settings.c tests/rgds_settings_platform_fixture.c -o $@

build/agent5_gpu_fixture: tests/agent5_gpu_fixture.c port/perf_overlay.c port/perf_overlay.h port/gl_dispatch.h port/frame_clock.h port/p2r_stall.h | build
	$(CC) $(CFLAGS) $(WARN) -Iport tests/agent5_gpu_fixture.c -o $@

build/phase3_fixture: $(addprefix port/,$(addsuffix .c,$(MODULES))) $(wildcard port/*.h) tests/phase3_suspend_input_audio_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) $(HOST_INC) $(SDL_TEST_INC) port/panel_frame.c port/gfx_rgds_gles.c port/rgds_shader_source.c port/rgds_texture_resources.c port/rgds_replay_record.c port/rgds_replay_state.c port/rgds_compositor.c port/rgds_render_targets.c port/rgds_panel.c port/banana_platform.c port/platform_identity.c port/platform_controller.c port/platform_evdev.c port/platform_lifecycle.c port/platform_display.c port/platform_settings.c port/platform_ui.c port/banana_audio.c port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_panel.c port/perf_overlay.c port/frame_clock.c tests/phase3_suspend_input_audio_fixture.c $(SDL_TEST_LIBS) -lm -o $@

build/phase4_fixture: port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h port/rgds_menu_font.h tests/phase4_enhancements_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/rgds_settings.c port/rgds_settings_store.c tests/phase4_enhancements_fixture.c -o $@

build/phase5_saves_fixture: port/rgds_autosave.c port/rgds_autosave.h port/rgds_savestate.c port/rgds_savestate.h port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h port/rgds_menu_font.h tests/phase5_saves_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -DRGDS_AUTOSAVE_TESTING -Iport port/rgds_autosave.c port/rgds_savestate.c port/rgds_settings.c port/rgds_settings_store.c tests/phase5_saves_fixture.c -o $@

build/autosave_policy_fixture: port/rgds_autosave.c port/rgds_autosave.h tests/autosave_policy_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/rgds_autosave.c tests/autosave_policy_fixture.c -o $@

build/sram_store_fixture: port/rgds_autosave.c port/rgds_autosave.h tests/sram_store_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -DRGDS_AUTOSAVE_TESTING -Iport port/rgds_autosave.c tests/sram_store_fixture.c -o $@

build/miyoo_fixes_fixture: port/rgds_surface_blend.h port/rgds_fix_rules.h port/rgds_settings.c port/rgds_settings_store.c port/rgds_settings_internal.h port/rgds_settings.h port/rgds_menu_font.h tests/miyoo_fixes_fixture.c | build
	$(CC) $(CFLAGS) $(WARN) -Iport port/rgds_settings.c port/rgds_settings_store.c tests/miyoo_fixes_fixture.c -o $@

test: build/shader_pool_fixture build/shader_pool_reference_fixture build/material_key_fixture build/material_key_reference_fixture build/alpha_proof_fixture build/replay_vertices_fixture build/replay_vertices_candidate_fixture build/native_vrom_lookup_fixture build/native_arena_fixture build/render_targets_fixture build/compositor_fixture build/replay_state_fixture build/replay_record_fixture build/texture_resources_fixture build/runtime_audio_fixture build/runtime_capture_fixture build/rgds_settings_store_fixture build/phase3_settings_path_semantics build/platform_evdev_fixture build/platform_controller_fixture build/platform_identity_fixture build/miyoo_fixes_fixture build/sram_store_fixture build/autosave_policy_fixture build/agent5_gpu_fixture build/rgds_settings_fixture build/rgds_settings_platform_fixture build/banana_hotkeys_fixture build/banana_physical_input_fixture build/gles_fixture.so build/panel_fixture build/clock_fixture build/audio_pump_clock_fixture build/sdl_fixture build/banana_backlight_fixture build/desktop_input_fixture build/phase3_fixture build/phase4_fixture build/phase5_saves_fixture build/logic_trace_timing_fixture
	python3 tests/compare_frame_windows_fixture.py
	python3 tests/run_gles.py "$(CURDIR)/build/gles_fixture.so"
	./build/panel_fixture
	./build/clock_fixture
	./build/audio_pump_clock_fixture
	./build/runtime_capture_fixture
	./build/runtime_audio_fixture
	./build/texture_resources_fixture
	./build/replay_record_fixture
	./build/alpha_proof_fixture
	./build/shader_pool_fixture
	./build/shader_pool_reference_fixture
	./build/material_key_fixture
	./build/material_key_reference_fixture
	./build/replay_vertices_fixture
	./build/replay_vertices_candidate_fixture
	./build/replay_state_fixture
	./build/compositor_fixture
	./build/render_targets_fixture
	./build/native_arena_fixture
	./build/native_vrom_lookup_fixture
	./build/cartridge_fixture
	./build/native_sram_fixture
	./build/tmem_fixture
	./build/pose_fixture
	./build/gpu_timer_fixture
	./build/mote_fixture
	./build/desktop_input_fixture build/desktop-input-test.txt
	./build/banana_backlight_fixture
	./build/banana_hotkeys_fixture
	./build/banana_physical_input_fixture
	./build/platform_identity_fixture
	./build/platform_controller_fixture
	./build/platform_evdev_fixture
	./build/rgds_settings_fixture
	./build/rgds_settings_platform_fixture
	./build/rgds_settings_store_fixture
	./build/phase3_settings_path_semantics
	./build/agent5_gpu_fixture
	./build/phase5_saves_fixture
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_VIDEO_GL_DRIVER=$(SDL_TEST_GL_DRIVER) EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 ./build/sdl_fixture
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_VIDEO_GL_DRIVER=$(SDL_TEST_GL_DRIVER) EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 ./build/phase3_fixture
	./build/phase4_fixture
	./build/autosave_policy_fixture
	./build/sram_store_fixture
	./build/miyoo_fixes_fixture
	./build/logic_trace_timing_fixture
	python3 tests/phase3_fid16_fixture.py
	python3 tests/phase3_fid05_fixture.py
	python3 tests/native_save_ownership.py
	python3 tests/phase1_prep_fixtures.py
	python3 tests/tool_fixtures.py
	python3 tests/native-overlay-gate.py
	python3 tests/p0-package-boundary.py
	python3 tests/p0-candidate.py
	python3 tests/p1-validation-gate.py
# These objects are the tested platform components, not a complete game.
# DONOR must be a checkout of the pinned source, SDL_CFLAGS must point at the
# real SDK headers, and CC/AR must belong to the desired ABI toolchain.
target-modules:
	@test -n "$(DONOR)" && test -n "$(SDL_CFLAGS)" || { echo 'Set DONOR and SDL_CFLAGS to real donor/SDK directories'; exit 2; }
	@test "$$(git -C "$(DONOR)" rev-parse HEAD)" = 2e5f586466b95fd64eb82914a1fc5e83e3de3f94 || { echo 'Wrong donor revision (use a clean pinned reference checkout)'; exit 2; }
	mkdir -p build/target
	@set -e; for module in $(MODULES); do \
	  $(CC) $(CFLAGS) $(WARN) -I"$(DONOR)/port/src/gfx" -I"$(DONOR)/port/include" -Iport $(SDL_CFLAGS) -c "port/$$module.c" -o "build/target/$$module.o"; \
	done
	$(AR) rcs build/target/librgds-platform.a $(addprefix build/target/,$(addsuffix .o,$(MODULES)))
	@echo 'Module archive only; not an installable game.'
clean:
	rm -rf build

# ===========================================================================
# PHASE3_TARGETS — alvos da Fase III (aditivos; não alteram `make test`)
# ===========================================================================
# Todo alvo é offline e usa o toolchain/SDK local. Fixtures de outras equipes
# (tests/phase3_*.py|.sh) são descobertas condicionalmente; quando não existem,
# o alvo imprime SKIP claro (ou falha com PHASE3_STRICT=1). `make test` original
# permanece inalterado.
PHASE3_STRICT ?= 0
PHASE3_UB_DIR := build/phase3-ubsan
.PHONY: test-fidelity test-shaders test-audio test-renderer test-replay \
        test-presentation test-kms-mock test-profiles test-sanitizers test-all \
        shader-isa-report shader-diff check-phase3-coverage

check-phase3-coverage:
	@python3 tools/check_phase3_coverage.py --tracker IMPLEMENTATION_TRACKER.md --reports-dir reports

test-fidelity:
	@bash tools/phase3/run_fidelity_gate.sh --worktree "$(CURDIR)" $(FIDELITY_ARGS)

test-shaders: build/shader_pool_fixture build/shader_pool_reference_fixture build/material_key_fixture build/material_key_reference_fixture build/alpha_proof_fixture
	@set -e; \
	base=0330e221fa0593c9c4409f3602e3d77121cb3ae8; \
	if git cat-file -e "$$base^{commit}" 2>/dev/null; then \
	  python3 tests/shader_source_parity.py; \
	else \
	  echo "SKIP shader_source_parity: objeto $$base ausente no clone local (offline; use clone completo/fetch explícito)" >&2; \
	fi; \
	./build/shader_pool_fixture; \
	./build/shader_pool_reference_fixture; \
	./build/material_key_fixture; \
	./build/material_key_reference_fixture; \
	./build/alpha_proof_fixture; \
	if [ -f tools/phase3/test_shaders.py ]; then python3 tools/phase3/test_shaders.py; found=1; fi; \
	found=$${found:-0}; \
	for f in tests/phase3_*shader*.py tests/phase3_*shader*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/phase3_*shader*.{py,sh} presente (baseline shader/material/alpha rodou acima)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

test-audio: build/audio_pump_clock_fixture build/runtime_audio_fixture build/phase3_fixture
	@set -e; \
	./build/audio_pump_clock_fixture; \
	./build/runtime_audio_fixture; \
	SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy SDL_VIDEO_GL_DRIVER=$(SDL_TEST_GL_DRIVER) EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 ./build/phase3_fixture; \
	if [ -f tools/phase3/test_diag.sh ]; then bash tools/phase3/test_diag.sh; found=1; fi; \
	found=$${found:-0}; \
	for f in tests/phase3_*audio*.py tests/phase3_*audio*.sh tests/phase3_*pcm*.py tests/phase3_*pcm*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/phase3_*audio*.{py,sh} presente (fixtures baseline de áudio/pump/suspend rodaram acima)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

test-renderer: build/gles_fixture.so build/compositor_fixture build/render_targets_fixture build/panel_fixture
	@set -e; \
	python3 tests/run_gles.py "$(CURDIR)/build/gles_fixture.so"; \
	./build/compositor_fixture; \
	./build/render_targets_fixture; \
	./build/panel_fixture; \
	if [ -f tests/phase3_pass_census_fixture.py ]; then python3 tests/phase3_pass_census_fixture.py; fi; \
	found=0; \
	for f in tests/phase3_*render*.py tests/phase3_*render*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/phase3_*render*.{py,sh} presente (fixtures baseline GLES/compositor/alvos/panel rodaram acima)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

test-replay: build/replay_record_fixture build/replay_state_fixture build/replay_vertices_fixture build/replay_vertices_candidate_fixture
	@set -e; \
	./build/replay_record_fixture; \
	./build/replay_state_fixture; \
	./build/replay_vertices_fixture; \
	./build/replay_vertices_candidate_fixture; \
	found=0; \
	for f in tests/phase3_*replay*.py tests/phase3_*replay*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/phase3_*replay*.{py,sh} presente (fixtures baseline de replay/record/vertentes rodaram acima)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

test-presentation: build/compositor_fixture build/render_targets_fixture build/panel_fixture
	@set -e; \
	./build/compositor_fixture; \
	./build/render_targets_fixture; \
	./build/panel_fixture; \
	found=0; \
	for f in tests/phase3_*present*.py tests/phase3_*present*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/phase3_*present*.{py,sh} presente (fixtures baseline compositor/alvos/panel rodaram acima)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

test-profiles:
	@set -e; \
	found=0; \
	for f in tests/p3_profiles_*_fixture.py tests/p3_profiles_*_fixture.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/p3_profiles_*_fixture.{py,sh} presente" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

test-kms-mock:
	@set -e; \
	found=0; \
	if [ -f tools/phase3/kms_check.sh ]; then bash tools/phase3/kms_check.sh; found=1; fi; \
	for f in tests/phase3_*kms*.py tests/phase3_*kms*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum fixture KMS mock (tests/phase3_*kms*.{py,sh}) presente; alvo não executa nada (defina PHASE3_STRICT=1 para falhar)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

# UBSan focado (mesmo conjunto do CI) + fixtures phase3_*sanitiz* opcionais.
test-sanitizers: | build
	@set -e; mkdir -p "$(PHASE3_UB_DIR)"; \
	$(CC) -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -Iport port/frame_clock.c tests/clock_fixture.c -o "$(PHASE3_UB_DIR)/clock"; \
	./$(PHASE3_UB_DIR)/clock; \
	$(CC) -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -Iport port/platform_identity.c tests/platform_identity_fixture.c -o "$(PHASE3_UB_DIR)/identity"; \
	./$(PHASE3_UB_DIR)/identity; \
	$(CC) -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -Iport tests/audio_pump_clock_fixture.c -o "$(PHASE3_UB_DIR)/audio-clock"; \
	./$(PHASE3_UB_DIR)/audio-clock; \
	$(CC) -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -DRGDS_SETTINGS_TESTING -Iport port/rgds_settings.c port/rgds_settings_store.c tests/rgds_settings_fixture.c -o "$(PHASE3_UB_DIR)/settings"; \
	./$(PHASE3_UB_DIR)/settings; \
	$(CC) -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -Icontracts -Iport tests/agent5_gpu_fixture.c -o "$(PHASE3_UB_DIR)/overlay"; \
	./$(PHASE3_UB_DIR)/overlay; \
	found=0; \
	for f in tests/phase3_*sanitiz*.py tests/phase3_*sanitiz*.sh; do \
	  [ -f "$$f" ] || continue; found=1; \
	  case "$$f" in *.py) python3 "$$f" ;; *.sh) bash "$$f" ;; esac; \
	done; \
	if [ "$$found" = 0 ]; then \
	  echo "SKIP: nenhum tests/phase3_*sanitiz*.{py,sh} presente (UBSan baseline rodou acima)" >&2; \
	  [ "$(PHASE3_STRICT)" != 1 ] || exit 2; \
	fi

# Relatórios ISA/diff de shaders: scripts fornecidos pela equipe de shaders.
# Sobrescreva SHADER_ISA_SCRIPT / SHADER_DIFF_SCRIPT se o caminho for outro.
SHADER_ISA_SCRIPT ?= $(firstword $(wildcard tools/phase3/shader_isa.py tools/phase3/shader_isa_report.py tools/phase3/shader_isa_report.sh tools/shader_isa_report.py tools/shader_isa_report.sh))
SHADER_DIFF_SCRIPT ?= $(firstword $(wildcard tools/phase3/shader_diff.py tools/phase3/shader_diff.sh tools/phase3/shader_isa.py tools/shader_diff.py tools/shader_diff.sh))
SHADER_DIFF_ARGS ?= --no-bifrost --json reports/shader_diff.json --md-shader reports/shader_diff.md --md-isa reports/shader_diff_isa.md
shader-isa-report:
	@test -n "$(SHADER_ISA_SCRIPT)" || { echo "ERRO: shader-isa-report sem script (esperado tools/phase3/shader_isa_report.py|.sh); passe SHADER_ISA_SCRIPT=... ou aguarde a entrega da equipe de shaders" >&2; exit 2; }
	@case "$(SHADER_ISA_SCRIPT)" in *.py) python3 "$(SHADER_ISA_SCRIPT)" $(SHADER_ISA_ARGS) ;; *.sh) bash "$(SHADER_ISA_SCRIPT)" $(SHADER_ISA_ARGS) ;; *) echo "ERRO: script ISA não suportado: $(SHADER_ISA_SCRIPT)" >&2; exit 2 ;; esac

shader-diff:
	@test -n "$(SHADER_DIFF_SCRIPT)" || { echo "ERRO: shader-diff sem script (esperado tools/phase3/shader_diff.py|.sh); passe SHADER_DIFF_SCRIPT=... e SHADER_DIFF_ARGS=... ou aguarde a entrega da equipe de shaders" >&2; exit 2; }
	@case "$(SHADER_DIFF_SCRIPT)" in *.py) python3 "$(SHADER_DIFF_SCRIPT)" $(SHADER_DIFF_ARGS) ;; *.sh) bash "$(SHADER_DIFF_SCRIPT)" $(SHADER_DIFF_ARGS) ;; *) echo "ERRO: script diff não suportado: $(SHADER_DIFF_SCRIPT)" >&2; exit 2 ;; esac

test-all: test test-fidelity test-shaders test-audio test-renderer test-replay test-presentation test-kms-mock test-profiles test-sanitizers
	@echo "PASS: test-all concluído (com eventuais SKIPs explícitos de fixtures ausentes)"
