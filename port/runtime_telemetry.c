#include "runtime_telemetry.h"
#include "p3_gate.h"
#include "p3_diag.h"
#include "runtime_audio.h"
#include "frame_clock.h"
#include "gfx_rgds_gles.h"
#include "rgds_batch_census_log.h"
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include "perf_overlay.h"
#include "p3_pass_census.h"
#include <stdio.h>
#include <stdlib.h>

extern uint64_t PortRgds_MonotonicNs(void);
static uint64_t report_budget_skips,report_visible_fallbacks;
static uint64_t report_expired_draw,report_expired_wait;
static uint64_t report_owner_skips,report_owner_intermediate,report_owner_canonical;
static uint64_t report_at,report_swaps,report_draws,report_logic;
static struct RgdsFrameTiming report_timing;
static struct RgdsRenderStats report_render;
static struct RgdsBatchCensus report_batch_census;
static struct RgdsPoseHostStats report_pose_host;
static struct RgdsPanelStats report_panel;
static struct RgdsP3PassCensus report_pass_census;
static int telemetry_checked,telemetry_value;
int rgds_p3_telemetry_enabled(void){
    if(!telemetry_checked){
        telemetry_value=rgds_p3_telemetry_parse(getenv("RGDS_P3_TELEMETRY"),
                                               getenv("RGDS_P3_PROFILE"));
        telemetry_checked=1;
    }
    return telemetry_value;
}
void rgds_p3_telemetry_reload(void){telemetry_checked=0;}
void rgds_runtime_report_begin(uint64_t now){report_at=now;}
/* Versioned integer window counters avoid inferring counts from rounded
 * rates. Preserve all existing P1 log fields and their denominators. */
static void report_p2_work(const struct RgdsFrameClock *clock,uint64_t at,uint64_t nd,uint64_t ns,
                           const struct RgdsFrameTiming *timing,const struct RgdsRenderStats *rs){
    uint64_t end=clock->logic_updates;
    fprintf(stderr,"[p2-window] schema=1 start_tick=%llu end_tick=%llu elapsed_ns=%llu completed_draws=%llu swaps=%llu record_ns=%llu draw_ns=%llu wait_ns=%llu swap_ns=%llu\n",
        (unsigned long long)report_logic,(unsigned long long)end,
        (unsigned long long)(at>report_at?at-report_at:0),
        (unsigned long long)nd,(unsigned long long)ns,
        (unsigned long long)(timing->record_ns-report_timing.record_ns),
        (unsigned long long)(timing->draw_ns-report_timing.draw_ns),
        (unsigned long long)(timing->wait_ns-report_timing.wait_ns),
        (unsigned long long)(timing->swap_ns-report_timing.swap_ns));
#define WD(field) (unsigned long long)(rs->work.field-report_render.work.field)
    fprintf(stderr,"[p2-work] end_tick=%llu geometry_draws=%llu triangles=%llu canonical_clears=%llu upper_clears=%llu preview_clears=%llu canonical_draws=%llu upper_draws=%llu preview_draws=%llu canonical_triangles=%llu upper_triangles=%llu preview_triangles=%llu fbo_binds=%llu fbo_read_only_binds=%llu fbo_attachments=%llu fbo_checks=%llu rgba_read_calls=%llu rgba_read_bytes=%llu donor_tex_uploads=%llu donor_tex_bytes=%llu donor_tex_images=%llu donor_tex_subimages=%llu donor_tex_renames=%llu compositions=%llu\n",
        (unsigned long long)end,
        (unsigned long long)(rs->draws-report_render.draws),
        (unsigned long long)(rs->triangles-report_render.triangles),
        WD(pass_clears[0]),
        WD(pass_clears[1]),
        WD(pass_clears[2]),
        WD(target_draws[0]),
        WD(target_draws[1]),
        WD(target_draws[2]),
        WD(target_triangles[0]),
        WD(target_triangles[1]),
        WD(target_triangles[2]),
        WD(fbo_binds),
        WD(fbo_read_binds),
        WD(fbo_attachments),
        WD(fbo_checks),
        WD(read_calls),
        WD(read_rgba_bytes),
        WD(texture_uploads),
        WD(texture_bytes),
        WD(texture_images),
        WD(texture_subimages),
        WD(texture_renames),
        (unsigned long long)(rs->compositions-report_render.compositions));
    fprintf(stderr,"[p2-material] end_tick=%llu opaque_draws=%llu cutout_draws=%llu blend_draws=%llu decal_draws=%llu keep_draws=%llu opaque_triangles=%llu cutout_triangles=%llu blend_triangles=%llu decal_triangles=%llu keep_triangles=%llu dual_sampler_draws=%llu fog_draws=%llu discard_draws=%llu\n",
        (unsigned long long)end,
        WD(material_draws[0]),
        WD(material_draws[1]),
        WD(material_draws[2]),
        WD(material_draws[3]),
        WD(material_draws[4]),
        WD(material_triangles[0]),
        WD(material_triangles[1]),
        WD(material_triangles[2]),
        WD(material_triangles[3]),
        WD(material_triangles[4]),
        WD(dual_sampler_draws),
        WD(fog_draws),
        WD(discard_draws));
    fprintf(stderr,"[p2-overdraw] end_tick=%llu dual_sampler_blend_draws=%llu coverage_draws=%llu depth_write_draws=%llu early_depth_candidate_draws=%llu empty_scissor_draws_elided=%llu empty_scissor_triangles_elided=%llu const_alpha_draws_elided=%llu const_alpha_triangles_elided=%llu\n",
        (unsigned long long)end,
        WD(dual_sampler_blend_draws),
        WD(coverage_draws),
        WD(depth_write_draws),
        WD(early_depth_candidate_draws),
        WD(empty_scissor_draws_elided),
        WD(empty_scissor_triangles_elided),
        WD(const_alpha_draws_elided),
        WD(const_alpha_triangles_elided));
    fprintf(stderr,"[p2-texture] end_tick=%llu small_uploads=%llu small_bytes=%llu npot_uploads=%llu npot_bytes=%llu same_size_renames=%llu pool_retained=%llu pool_reuses=%llu pool_reuse_bytes=%llu\n",
        (unsigned long long)end,WD(texture_small_uploads),WD(texture_small_bytes),
        WD(texture_npot_uploads),WD(texture_npot_bytes),WD(texture_same_size_renames),
        WD(texture_pool_retained),WD(texture_pool_reuses),WD(texture_pool_reuse_bytes));
    fprintf(stderr,"[p2-tex-cache] end_tick=%llu hits=%llu misses=%llu shadow_hits=%llu shadow_misses=%llu source_bytes=%llu shadow_bytes_avoided=%llu fmt_rgba=%llu fmt_yuv=%llu fmt_ci=%llu fmt_ia=%llu fmt_i=%llu fmt_other=%llu siz4=%llu siz8=%llu siz16=%llu siz32=%llu siz_other=%llu unit0=%llu unit1=%llu unit_other=%llu wrap_repeat_axes=%llu wrap_mirror_axes=%llu wrap_clamp_axes=%llu\n",
        (unsigned long long)end,WD(texture_cache_hits),WD(texture_cache_misses),
        WD(texture_shadow_hits),WD(texture_shadow_misses),WD(texture_lookup_source_bytes),WD(texture_shadow_bytes_avoided),
        WD(texture_lookup_fmt[0]),WD(texture_lookup_fmt[1]),WD(texture_lookup_fmt[2]),
        WD(texture_lookup_fmt[3]),WD(texture_lookup_fmt[4]),WD(texture_lookup_fmt[5]),
        WD(texture_lookup_siz[0]),WD(texture_lookup_siz[1]),WD(texture_lookup_siz[2]),WD(texture_lookup_siz[3]),WD(texture_lookup_siz[4]),
        WD(texture_lookup_unit[0]),WD(texture_lookup_unit[1]),WD(texture_lookup_unit[2]),
        WD(texture_lookup_wrap[0]),WD(texture_lookup_wrap[1]),WD(texture_lookup_wrap[2]));
    fprintf(stderr,"[p2-sampling] end_tick=%llu dual_batches=%llu generation_batches=%llu sampler_batches=%llu uv_batches=%llu dual_triangles=%llu generation_triangles=%llu sampler_triangles=%llu uv_triangles=%llu\n",
        (unsigned long long)end,WD(dual_record_batches),WD(same_generation_batches),
        WD(same_sampler_batches),WD(same_uv_batches),WD(dual_record_triangles),
        WD(same_generation_triangles),WD(same_sampler_triangles),WD(same_uv_triangles));
    fprintf(stderr,"[p2-shader-host] end_tick=%llu variant_requests=%llu variant_hits=%llu create_ns=%llu create_timed=%llu clock_invalid=%llu\n",
        (unsigned long long)end,WD(draw_variant_requests),WD(draw_variant_hits),
        WD(shader_create_ns),WD(shader_create_timed),WD(shader_create_clock_invalid));
    fprintf(stderr,"[p2r-alpha-pass] end_tick=%llu examined_batches=%llu candidate_batches=%llu candidate_triangles=%llu\n",
        (unsigned long long)end,WD(alpha_pass_examined),WD(alpha_pass_candidates),WD(alpha_pass_candidate_triangles));
    fprintf(stderr,"[p2r-registers] end_tick=%llu quantized_merges=%llu fog_uniform_skips=%llu alpha_uniform_skips=%llu\n",
        (unsigned long long)end,WD(quantized_register_merges),WD(quantized_fog_uniform_skips),WD(quantized_alpha_uniform_skips));
#undef WD
}
/* Reuse the existing 1 Hz overlay snapshot. One line per actual sample
 * and no new reads. ND is not zero; CPU process 100% is one core. */
static void report_sensor(const struct RgdsFrameClock *clock){
    if(rgds_perf_overlay_mode()!=RGDS_PERF_DETAILED)return;
    static uint64_t last;
    const struct RgdsPerfSnapshot *p=rgds_perf_overlay_snapshot();
    if(!p||!p->sample_ns||p->sample_ns==last)return;
    last=p->sample_ns;
    const struct RgdsPerfValue values[]={p->cpu_game_percent,p->cpu_system_percent,p->rss_mib,
        p->used_mib,p->cpu_policy0_request_mhz,p->gpu_clock_mhz,p->cpu_temp_c,p->gpu_temp_c,
        p->gpu_fragment_percent,p->gpu_tiler_percent,p->gpu_mem_resident_mib};
    char v[sizeof values/sizeof values[0]][32];
    for(unsigned i=0;i<sizeof values/sizeof values[0];i++){
        if(values[i].valid)snprintf(v[i],sizeof v[i],"%.3f",values[i].value);
        else snprintf(v[i],sizeof v[i],"ND");
    }
    fprintf(stderr,"[p2-sensor] schema=1 tick=%llu sample_ns=%llu profiling=%d cpu_game_pct=%s cpu_system_pct=%s rss_mib=%s ram_used_mib=%s cpu_mhz=%s gpu_mhz=%s cpu_c=%s gpu_c=%s fragment_pct=%s tiler_pct=%s gpu_resident_mib=%s\n",
        (unsigned long long)clock->logic_updates,(unsigned long long)last,p->gpu_profiling,
        v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10]);
}

/* Bounded output: exactly six span records per completed report
 * window, never an fprintf per draw. Shader is nested; audio gap
 * is start-to-start and overlaps all other spans. */
static void report_stall(const struct RgdsFrameClock *clock,const char *phase,struct RgdsStallSpan *s){
    fprintf(stderr,"[p2r-stall-%s] end_tick=%llu calls=%llu invalid=%llu total_ns=%llu peak_ns=%llu peak_tick=%llu peak_pose=%u peak_hidden=%u ge_slot=%llu ge_update=%llu ge_long=%llu\n",
        phase,(unsigned long long)clock->logic_updates,
        (unsigned long long)s->calls,(unsigned long long)s->invalid,
        (unsigned long long)s->total_ns,(unsigned long long)s->peak_ns,
        (unsigned long long)s->peak_tick,s->peak_pose,s->peak_hidden,
        (unsigned long long)s->ge_slot,(unsigned long long)s->ge_update,
        (unsigned long long)s->ge_long);
    *s=(struct RgdsStallSpan){0};
}

/* Optional Phase III pass/target census delta at the existing 100-update
 * report window. Disabled by default; no new logs when off. Counters are
 * observed call counts; model_bytes_d4 is a D4 uncompressed model, not a
 * hardware measurement. */
static void report_p3_pass_census(uint64_t end_tick){
    if(!rgds_p3_pass_census_enabled()||!rgds_p3_pass_census_snapshot)return;
    struct RgdsP3PassCensus cur;
    if(!rgds_p3_pass_census_snapshot(&cur))return;
    if(cur.passes_total<report_pass_census.passes_total)
        memset(&report_pass_census,0,sizeof report_pass_census);
    const struct RgdsP3PassCensus *p=&report_pass_census;
#define PD(f) (unsigned long long)(cur.f-p->f)
    uint64_t model=cur.model_pass_color_attachment_bytes_d4-p->model_pass_color_attachment_bytes_d4+
        cur.model_pass_depth_attachment_bytes_d4-p->model_pass_depth_attachment_bytes_d4+
        cur.model_geometry_clear_bytes_d4-p->model_geometry_clear_bytes_d4+
        cur.model_depth_discard_avoided_bytes_d4-p->model_depth_discard_avoided_bytes_d4+
        cur.model_compose_layer_write_bytes_d4-p->model_compose_layer_write_bytes_d4+
        cur.model_compose_clear_bytes_d4-p->model_compose_clear_bytes_d4;
    fprintf(stderr,"[p3-pass-census] end_tick=%llu schema=1 passes=%llu canonical=%llu upper=%llu upper_eager=%llu upper_lazy=%llu preview=%llu lazy_canonical=%llu hidden_canonical=%llu compose=%llu scanout_upper=%llu scanout_lower=%llu fbo_binds=%llu fbo_transitions=%llu fbo_redundant=%llu decal_entries=%llu decal_exits=%llu depth_discards=%llu compose_clears=%llu compose_full_overwrites=%llu compose_layers=%llu plain_layers=%llu effect_layers=%llu bottom_uploads=%llu bottom_bytes=%llu lazy_deferred=%llu lazy_materialized=%llu draws=%llu triangles=%llu model_bytes_d4=%llu\n",
        (unsigned long long)end_tick,
        PD(passes_total),PD(canonical_passes),PD(upper_passes),PD(upper_eager_passes),
        PD(upper_lazy_passes),PD(preview_passes),PD(lazy_canonical_passes),
        PD(hidden_canonical_passes),PD(compose_passes),PD(compose_scanout_upper_passes),
        PD(compose_scanout_lower_passes),PD(fbo_binds),PD(fbo_transitions),
        PD(fbo_redundant_binds),PD(decal_entries),PD(decal_exits),PD(depth_discards),
        PD(compose_clears),PD(compose_full_overwrites),PD(compose_layers),
        PD(compose_plain_layers),PD(compose_effect_layers),PD(bottom_uploads),
        PD(bottom_upload_bytes),PD(lazy_deferred),PD(lazy_materialized),PD(draws),
        PD(triangles),(unsigned long long)model);
#undef PD
    report_pass_census=cur;
}

void rgds_runtime_report_update(struct RgdsFrameClock *clock,struct RgdsRuntimeAudio *a,
                                unsigned audio_tasks,uint32_t underruns,uint32_t drops){
    rgds_perf_overlay_set_audio(underruns,drops);
    rgds_perf_overlay_update(PortRgds_MonotonicNs(),clock);
    if(!rgds_p3_telemetry_enabled()){
        /* Reduced-overhead path: no periodic stderr schema windows and no
         * PCM signal scan. Audio queue/underrun/drop counters and the
         * diagnostic JSONL stream (if explicitly enabled) remain live. */
        if(rgds_p3_diag_enabled()&&clock->logic_updates%100==0){
            struct RgdsAudioStats as=rgds_audio_stats();
            struct RgdsAudioQueueWindow aq=rgds_audio_take_queue_window();
            struct RgdsAudioSignalStats sg=rgds_audio_signal_stats();
            rgds_p3_diag_audio_window(clock,a,&as,&aq,&sg,PortRgds_MonotonicNs());
            /* Keep window semantics identical to the legacy-telemetry path:
             * p3_diag accumulates these window values into its own totals. */
            a->audio_boundary_pumps=a->audio_wait_pumps=a->audio_late_peak=0;
            a->audio_opportunities_skipped=a->audio_deadline_exits=0;
            a->audio_pumps=a->audio_pump_ns=a->audio_pump_peak=a->audio_gap_peak=0;
        }
        return;
    }
    report_sensor(clock);
    if(clock->logic_updates%100==0){
        struct RgdsPerfStats perf=rgds_perf_overlay_stats();
        if(rgds_perf_overlay_enabled())
            fprintf(stderr,"[perf-overlay] enabled=%d samples=%llu sample_cpu_ms_total=%.3f sample_wall_ms_total=%.3f sample_wall_peak_ms=%.3f uploads=%llu draws=%llu\n",
                rgds_perf_overlay_enabled(),(unsigned long long)perf.samples,perf.sample_cpu_ns/1e6,
                perf.sample_wall_ns/1e6,perf.sample_wall_peak_ns/1e6,
                (unsigned long long)perf.texture_uploads,(unsigned long long)perf.composition_draws);
        double p95=0,p99=0;rgds_frame_clock_percentiles(clock,&p95,&p99);
        double sp95=0,sp99=0;rgds_frame_clock_swap_percentiles(clock,&sp95,&sp99);
        uint64_t at=PortRgds_MonotonicNs(),draws=clock->canonical_draws+clock->interpolated_draws;
        uint64_t nl=clock->logic_updates-report_logic,nd=draws-report_draws,ns=clock->swap_requests-report_swaps;
        double seconds=at>report_at?(at-report_at)/1e9:0;
        struct RgdsFrameTiming t=clock->timing;
        struct RgdsRenderStats rs=rgds_gles_stats();
        report_p2_work(clock,at,nd,ns,&t,&rs);
        report_p3_pass_census(clock->logic_updates);
        struct RgdsBatchCensus census;
        if(rgds_gles_batch_census(&census)){
            rgds_batch_census_log(stderr,"p6-batch-census",clock->logic_updates,&census,&report_batch_census);
            report_batch_census=census;
        }
        struct RgdsStallSpan shader_stall=rgds_gles_take_shader_stall_window();
        report_stall(clock,"record",&clock->record_stall);
        report_stall(clock,"draw",&clock->draw_stall);
        report_stall(clock,"swap",&clock->swap_stall);
        report_stall(clock,"audio",&a->audio_pump_stall);
        report_stall(clock,"audio-gap",&a->audio_gap_stall);
        report_stall(clock,"shader",&shader_stall);
        struct RgdsPoseHostStats host=rgds_platform_pose_host_stats();
#define HD(field) (unsigned long long)(host.field-report_pose_host.field)
        fprintf(stderr,"[p2-pose-host] end_tick=%llu composed=%llu hidden=%llu geometry_ns=%llu finish_ns=%llu compose_ns=%llu timed=%llu clock_invalid=%llu\n",
            (unsigned long long)clock->logic_updates,HD(composed),HD(hidden),HD(geometry_ns),
            HD(finish_ns),HD(compose_ns),HD(timed),HD(clock_invalid));
#undef HD
        report_pose_host=host;
        fprintf(stderr,"[p2-audio-schedule] end_tick=%llu pumps=%llu expired_opportunities=%llu deadline_exits=%llu\n",
            (unsigned long long)clock->logic_updates,(unsigned long long)a->audio_pumps,
            (unsigned long long)a->audio_opportunities_skipped,(unsigned long long)a->audio_deadline_exits);
        fprintf(stderr,"[p2r-runtime] end_tick=%llu boundary_pumps=%llu wait_pumps=%llu audio_late_peak_ns=%llu boundary_ns=%llu policy_skips=%llu visible_canonical_fallbacks=%llu expired_drawn_before_wait=%llu expired_drawn_after_wait=%llu owner_skips=%llu owner_interrupted_intermediates=%llu owner_interrupted_canonical=%llu owner_boundary_ns=%llu draw_cost_ns=%llu swap_cost_ns=%llu hidden_cost_ns=%llu\n",
            (unsigned long long)clock->logic_updates,(unsigned long long)a->audio_boundary_pumps,
            (unsigned long long)a->audio_wait_pumps,(unsigned long long)a->audio_late_peak,
            (unsigned long long)(t.audio_boundary_ns-report_timing.audio_boundary_ns),
            (unsigned long long)(clock->budget_intermediates-report_budget_skips),
            (unsigned long long)(clock->visible_canonical_fallbacks-report_visible_fallbacks),
            (unsigned long long)(clock->expired_drawn_before_wait-report_expired_draw),
            (unsigned long long)(clock->expired_drawn_after_wait-report_expired_wait),
            (unsigned long long)(clock->owner_skips-report_owner_skips),
            (unsigned long long)(clock->owner_interrupted_intermediates-report_owner_intermediate),
            (unsigned long long)(clock->owner_interrupted_canonical-report_owner_canonical),
            (unsigned long long)(t.owner_boundary_ns-report_timing.owner_boundary_ns),
            (unsigned long long)clock->visible_draw_cost_ns,(unsigned long long)clock->visible_swap_cost_ns,
            (unsigned long long)clock->hidden_draw_cost_ns);
        report_budget_skips=clock->budget_intermediates;
        report_visible_fallbacks=clock->visible_canonical_fallbacks;
        report_expired_draw=clock->expired_drawn_before_wait;
        report_expired_wait=clock->expired_drawn_after_wait;
        report_owner_skips=clock->owner_skips;
        report_owner_intermediate=clock->owner_interrupted_intermediates;
        report_owner_canonical=clock->owner_interrupted_canonical;
        struct RgdsAudioStats diag_as=rgds_audio_stats();
        struct RgdsAudioQueueWindow diag_aq=rgds_audio_take_queue_window();
        if(rgds_p3_diag_enabled()){
            struct RgdsAudioSignalStats diag_sg=rgds_audio_signal_stats();
            struct RgdsRuntimeAudio diag_audio=*a;
            rgds_p3_diag_audio_window(clock,&diag_audio,&diag_as,&diag_aq,&diag_sg,at);
        }
        a->audio_boundary_pumps=a->audio_wait_pumps=a->audio_late_peak=0;
        a->audio_opportunities_skipped=a->audio_deadline_exits=0;
        fprintf(stderr,"[native-phase] window_logic=%llu host_logic_hz=%.3f host_swap_hz=%.3f record_ms=%.3f draw_ms=%.3f wait_ms_per_update=%.3f swap_ms=%.3f host_swap_completion_p95_ms=%.3f p99_ms=%.3f draw_deadline_misses=%llu overrun_updates=%llu overrun_ms=%.3f gles_draws=%llu batch_state_calls=%llu texture_restores=%llu input_batches=%llu merged_batches=%llu top_clears=%llu record_deferred_calls=%llu replay_upload_bytes=%llu depth_reads=%llu pause_reads=%llu preview_reads=%llu\n",
            (unsigned long long)nl,seconds?nl/seconds:0,seconds?ns/seconds:0,
            (t.record_ns-report_timing.record_ns)/1e6/(nl?nl:1),
            (t.draw_ns-report_timing.draw_ns)/1e6/(nd?nd:1),
            (t.wait_ns-report_timing.wait_ns)/1e6/(nl?nl:1),
            (t.swap_ns-report_timing.swap_ns)/1e6/(ns?ns:1),sp95,sp99,
            (unsigned long long)(t.draw_deadline_misses-report_timing.draw_deadline_misses),
            (unsigned long long)(t.overrun_updates-report_timing.overrun_updates),
            (t.overrun_ns-report_timing.overrun_ns)/1e6,
            (unsigned long long)(rs.draws-report_render.draws),
            (unsigned long long)(rs.replay_batch_state_calls-report_render.replay_batch_state_calls),
            (unsigned long long)(rs.replay_texture_restores-report_render.replay_texture_restores),
            (unsigned long long)(rs.replay_input_batches-report_render.replay_input_batches),
            (unsigned long long)(rs.replay_merged_batches-report_render.replay_merged_batches),
            (unsigned long long)(rs.top_clears-report_render.top_clears),
            (unsigned long long)(rs.record_deferred_calls-report_render.record_deferred_calls),
            (unsigned long long)(rs.replay_upload_bytes-report_render.replay_upload_bytes),
            (unsigned long long)(rs.depth_readbacks-report_render.depth_readbacks),
            (unsigned long long)(rs.color_readbacks-report_render.color_readbacks),
            (unsigned long long)(rs.preview_readbacks-report_render.preview_readbacks));
        fprintf(stderr,"[p2-canonical] deferred=%llu materialized=%llu unneeded=%llu upper_depth_discards=%llu hidden_canonical_only=%llu single_texel_filter_bypasses=%llu depth_only_draws=%llu depth_only_triangles=%llu strip_filter_batches=%llu dead_sampler_batches=%llu elided_no_effect_draws=%llu elided_no_effect_triangles=%llu compose_clears=%llu compose_full_overwrites=%llu decal_alias_creates=%llu decal_attachment_updates=%llu decal_completeness_checks=%llu decal_target_exits=%llu replay_canonical_bind_skips=%llu\n",
            (unsigned long long)(rs.canonical_deferred-report_render.canonical_deferred),
            (unsigned long long)(rs.canonical_materialized-report_render.canonical_materialized),
            (unsigned long long)(rs.canonical_unneeded-report_render.canonical_unneeded),
            (unsigned long long)(rs.upper_depth_discards-report_render.upper_depth_discards),
            (unsigned long long)(rs.hidden_canonical_only-report_render.hidden_canonical_only),
            (unsigned long long)(rs.single_texel_filter_bypasses-report_render.single_texel_filter_bypasses),
            (unsigned long long)(rs.depth_only_draws-report_render.depth_only_draws),
            (unsigned long long)(rs.depth_only_triangles-report_render.depth_only_triangles),
            (unsigned long long)(rs.strip_filter_batches-report_render.strip_filter_batches),
            (unsigned long long)(rs.dead_sampler_batches-report_render.dead_sampler_batches),
            (unsigned long long)(rs.elided_no_effect_draws-report_render.elided_no_effect_draws),
            (unsigned long long)(rs.elided_no_effect_triangles-report_render.elided_no_effect_triangles),
            (unsigned long long)(rs.compose_clears-report_render.compose_clears),
            (unsigned long long)(rs.compose_full_overwrites-report_render.compose_full_overwrites),
            (unsigned long long)(rs.decal_alias_creates-report_render.decal_alias_creates),
            (unsigned long long)(rs.decal_attachment_updates-report_render.decal_attachment_updates),
            (unsigned long long)(rs.decal_completeness_checks-report_render.decal_completeness_checks),
            (unsigned long long)(rs.decal_target_exits-report_render.decal_target_exits),
            (unsigned long long)(rs.replay_canonical_bind_skips-report_render.replay_canonical_bind_skips));
        fprintf(stderr,"[p2-present] bottom_uploads=%llu bottom_upload_bytes=%llu bottom_unchanged=%llu bottom_partial_uploads=%llu plain_layers=%llu effects_layers=%llu compose_program_binds=%llu compose_uniform_calls=%llu flip_skips=%llu viewport_skips=%llu\n",
            (unsigned long long)(rs.bottom_uploads-report_render.bottom_uploads),
            (unsigned long long)(rs.bottom_upload_bytes-report_render.bottom_upload_bytes),
            (unsigned long long)(rs.bottom_unchanged-report_render.bottom_unchanged),
            (unsigned long long)(rs.bottom_partial_uploads-report_render.bottom_partial_uploads),
            (unsigned long long)(rs.compose_plain_layers-report_render.compose_plain_layers),
            (unsigned long long)(rs.compose_effect_layers-report_render.compose_effect_layers),
            (unsigned long long)(rs.compose_program_binds-report_render.compose_program_binds),
            (unsigned long long)(rs.compose_uniform_calls-report_render.compose_uniform_calls),
            (unsigned long long)(rs.compose_flip_skips-report_render.compose_flip_skips),
            (unsigned long long)(rs.compose_viewport_skips-report_render.compose_viewport_skips));
        fprintf(stderr,"[p2-replay-state] shader_lookups=%llu shader_probes=%llu shader_hits=%llu shader_creates=%llu uniform_revisits=%llu texture_bind_skips=%llu sampler_bind_skips=%llu\n",
            (unsigned long long)(rs.shader_lookup_requests-report_render.shader_lookup_requests),
            (unsigned long long)(rs.shader_lookup_probes-report_render.shader_lookup_probes),
            (unsigned long long)(rs.shader_lookup_hits-report_render.shader_lookup_hits),
            (unsigned long long)(rs.shader_program_creates-report_render.shader_program_creates),
            (unsigned long long)(rs.replay_uniform_revisits-report_render.replay_uniform_revisits),
            (unsigned long long)(rs.replay_texture_bind_skips-report_render.replay_texture_bind_skips),
            (unsigned long long)(rs.replay_sampler_bind_skips-report_render.replay_sampler_bind_skips));
        report_at=at;report_logic=clock->logic_updates;report_swaps=clock->swap_requests;report_draws=draws;
        fprintf(stderr,"[native-swap-phase] learned_lead_ms=%.3f completion_deadline_misses=%llu completion_late_ms=%.3f\n",
            clock->swap_lead_ns/1e6,
            (unsigned long long)(t.swap_deadline_misses-report_timing.swap_deadline_misses),
            (t.swap_late_ns-report_timing.swap_late_ns)/1e6);
        report_timing=t;report_render=rs;
        struct RgdsPanelStats ps=rgds_platform_panel_stats();
        uint64_t panel_n=ps.updates-report_panel.updates;
        fprintf(stderr,"[native-panel-phase] updates=%llu hud_redraws=%llu uploads=%llu cpu_ms=%.3f upload_ms_per_update=%.3f\n",
            (unsigned long long)panel_n,(unsigned long long)(ps.hud_redraws-report_panel.hud_redraws),
            (unsigned long long)(ps.uploads-report_panel.uploads),
            (ps.cpu_ns-report_panel.cpu_ns)/1e6/(panel_n?panel_n:1),
            (ps.upload_ns-report_panel.upload_ns)/1e6/(panel_n?panel_n:1));
        report_panel=ps;
        struct RgdsAudioStats as=diag_as;
        struct RgdsAudioQueueWindow aq=diag_aq;
        fprintf(stderr,"[p2r-audio-queue] end_tick=%llu active_samples=%llu low_samples=%llu empty_samples=%llu min_frames=%u max_frames=%u prime_frames=%u prime_completions_total=%llu\n",
            (unsigned long long)clock->logic_updates,
            (unsigned long long)aq.samples,(unsigned long long)aq.low_samples,(unsigned long long)aq.empty_samples,
            aq.min_frames,aq.max_frames,as.prime_target_frames,(unsigned long long)as.prime_completions);
        fprintf(stderr,"[native-audio-phase] window_pumps=%llu pump_avg_ms=%.3f pump_max_ms=%.3f pump_gap_max_ms=%.3f sdl_queue_frames=%u sdl_queue_ms=%.3f device_buffer_frames=%u started=%d submitted_frames_total=%llu rejected_frames_total=%llu rejected_submissions_total=%u empty_queue_observations_total=%u resyncs_total=%llu\n",
            (unsigned long long)a->audio_pumps,a->audio_pumps?a->audio_pump_ns/1e6/a->audio_pumps:0,
            a->audio_pump_peak/1e6,a->audio_gap_peak/1e6,as.queued_frames,as.queued_frames/32.0,
            as.device_buffer_frames,as.started,(unsigned long long)as.submitted_frames,
            (unsigned long long)as.rejected_frames,as.rejected_submissions,as.empty_queue_observations,
            (unsigned long long)as.resyncs);
        a->audio_pumps=a->audio_pump_ns=a->audio_pump_peak=a->audio_gap_peak=0;
        fprintf(stderr,"[native-frame] logic=%llu canonical=%llu interpolated=%llu swaps=%llu dropped=%llu suppressed=%llu missed_slots=%llu rejected=%llu late=%llu host_draw_interval_p95_ms=%.3f p99_ms=%.3f audio_tasks=%u target=%u hidden_canonical=%llu policy_skips=%llu expired_drawn=%llu owner_interrupted_drawn=%llu\n",
            (unsigned long long)clock->logic_updates,(unsigned long long)clock->canonical_draws,
            (unsigned long long)clock->interpolated_draws,(unsigned long long)clock->swap_requests,
            (unsigned long long)clock->dropped_intermediates,(unsigned long long)clock->suppressed_intermediates,
            (unsigned long long)clock->late_intermediates,(unsigned long long)clock->rejected_intermediates,
            (unsigned long long)clock->late_updates,p95,p99,audio_tasks,clock->present_hz,
            (unsigned long long)clock->hidden_canonical,(unsigned long long)clock->budget_intermediates,
            (unsigned long long)(clock->expired_drawn_before_wait+clock->expired_drawn_after_wait),
            (unsigned long long)(clock->owner_interrupted_intermediates+clock->owner_interrupted_canonical));
    }
}
