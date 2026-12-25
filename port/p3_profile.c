#include "p3_profile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FLAGS(p_dynamic, p_shader, p_texture, p_kms, p_diag, p_audio, p_budget, p_clear, p_depth, p_raw, p_prime, p_probe, p_fallback, p_logs) \
    { .shader_exact=(p_shader), .texture_const=(p_texture), .display_kms=(p_kms), .diag=(p_diag), \
      .audio_first=(p_audio), .budget_admission=(p_budget), .compose_clear=(p_clear), \
      .keep_upper_depth=(p_depth), .raw_registers=(p_raw), .prime_ms=(p_prime), \
      .gpu_probe_exact=(p_probe), .sdl_fallback=(p_fallback), .collect_logs=(p_logs), \
      .dynamic_resolution=0, .frameskip=0, .auto_reduction=0 }

static const struct RgdsP3Profile profiles[RGDS_P3_PROFILE_COUNT]={
    [RGDS_P3_PROFILE_REFERENCE]={
        .id=RGDS_P3_PROFILE_REFERENCE,.name="reference",.label="Reference 1024 (exact)",
        .launcher="Ocarina of Time - Reference 1024.sh",
        .description="1024x768/60 frozen reference path: P2 reference policy toggles, all Phase 3 shader/texture flags off, SDL backend.",
        .resolution_preset=3,.target_hz=60,.interpolation_poses=3,.two_panels=1,
        .flags=FLAGS(1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 32, 1, 0, 0)
    },
    [RGDS_P3_PROFILE_OPTIMIZED]={
        .id=RGDS_P3_PROFILE_OPTIMIZED,.name="optimized",.label="Optimized 1024 (recommended)",
        .launcher="Ocarina of Time - Optimized 1024.sh",
        .description="Recommended first test: 1024x768/60 SDL with P2 safe defaults (audio-first, budget off, exact GPU probe); all Phase 3 shader/texture/KMS flags off.",
        .resolution_preset=3,.target_hz=60,.interpolation_poses=3,.two_panels=1,
        .flags=FLAGS(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 32, 1, 0, 0)
    },
    [RGDS_P3_PROFILE_EXPERIMENTAL_GLES]={
        .id=RGDS_P3_PROFILE_EXPERIMENTAL_GLES,.name="experimental_gles",.label="Experimental GLES 1024",
        .launcher="Ocarina of Time - Experimental GLES.sh",
        .description="1024x768/60 SDL experimental shader/texture path: exact CC9 point/final clamps + constant-texture bypass (opt-in, host-proven finite domain).",
        .resolution_preset=3,.target_hz=60,.interpolation_poses=3,.two_panels=1,
        .flags=FLAGS(1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 32, 1, 0, 0)
    },
    [RGDS_P3_PROFILE_DIRECT_KMS]={
        .id=RGDS_P3_PROFILE_DIRECT_KMS,.name="direct_kms",.label="Direct KMS 1024 (experimental)",
        .launcher="Ocarina of Time - Direct KMS.sh",
        .description="1024x768/60 opt-in DRM/KMS direct scanout + independent lower, SDL backend default path; shader/texture flags off; launcher retries once with SDL if the backend fails.",
        .resolution_preset=3,.target_hz=60,.interpolation_poses=3,.two_panels=1,
        .flags=FLAGS(1, 0, 0, 1, 0, 1, 0, 0, 0, 0, 32, 1, 1, 0)
    },
    [RGDS_P3_PROFILE_MAX_EXPERIMENTAL]={
        .id=RGDS_P3_PROFILE_MAX_EXPERIMENTAL,.name="max_experimental",.label="Max Experimental 1024",
        .launcher="Ocarina of Time - Max Experimental.sh",
        .description="1024x768/60 maximum compatible opt-in combination: exact clamps + constant-texture bypass + direct KMS with SDL fallback + explicit predictive budget.",
        .resolution_preset=3,.target_hz=60,.interpolation_poses=3,.two_panels=1,
        .flags=FLAGS(1, 1, 1, 1, 0, 1, 1, 0, 0, 0, 32, 1, 1, 0)
    },
    [RGDS_P3_PROFILE_DIAGNOSTIC]={
        .id=RGDS_P3_PROFILE_DIAGNOSTIC,.name="diagnostic",.label="Diagnostic 1024 (collect logs)",
        .launcher="Ocarina of Time - Diagnostic.sh",
        .description="1024x768/60 SDL diagnostic run: input/SDL tracing plus bounded log collection into the experimental data directory; shader/texture flags off.",
        .resolution_preset=3,.target_hz=60,.interpolation_poses=3,.two_panels=1,
        .flags=FLAGS(1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 32, 1, 0, 1)
    }
};

const struct RgdsP3Profile *rgds_p3_profile_by_id(int id){
    return id>=0&&id<RGDS_P3_PROFILE_COUNT?&profiles[id]:NULL;
}
int rgds_p3_profile_parse(const char *name){
    if(!name||!*name)return -1;
    for(int i=0;i<RGDS_P3_PROFILE_COUNT;i++)
        if(!strcmp(name,profiles[i].name))return i;
    return -1;
}
const struct RgdsP3Profile *rgds_p3_profile_lookup(const char *name){
    int id=rgds_p3_profile_parse(name);
    return id>=0?&profiles[id]:NULL;
}
void rgds_p3_profile_resolve(const char *requested, int fallback_used,
                             struct RgdsP3Resolved *out){
    if(!out)return;
    memset(out,0,sizeof *out);
    const char *raw=(requested&&*requested)?requested:"";
    int id=rgds_p3_profile_parse(raw);
    out->requested=raw&&*raw?raw:"unset";
    out->requested_valid=id>=0;
    if(id<0)id=RGDS_P3_PROFILE_OPTIMIZED;
    out->effective=(enum RgdsP3ProfileId)id;
    out->profile=&profiles[id];
    out->flags=profiles[id].flags;
    out->display_requested=out->flags.display_kms?"kms":"sdl";
    out->fallback_used=fallback_used?1:0;
    if(fallback_used&&out->flags.display_kms){
        out->flags.display_kms=0;
        out->display_effective="sdl";
    }else{
        out->display_effective=out->flags.display_kms?"kms":"sdl";
    }
}
void rgds_p3_profile_resolve_env(struct RgdsP3Resolved *out){
    const char *raw=getenv("RGDS_P3_PROFILE");
    const char *fallback=getenv("RGDS_P3_FALLBACK_ACTIVE");
    int used=fallback&&!strcmp(fallback,"1");
    rgds_p3_profile_resolve(raw,used,out);
}
int rgds_p3_profile_format(const struct RgdsP3Resolved *r,char *buffer,uint32_t capacity){
    if(!r||!r->profile||!buffer||capacity==0)return 0;
    int n=snprintf(buffer,capacity,
        "[p3-profile] requested=%s valid=%d effective=%s resolution=%dx%d target=%u logic_hz=20 poses=%d panels=%d "
        "shader_exact=%d texture_const=%d display_requested=%s display_effective=%s fallback=%d "
        "audio_first=%d budget=%d compose_clear=%d keep_upper_depth=%d raw_registers=%d prime_ms=%d "
        "gpu_probe_exact=%d diag=%d collect_logs=%d dynamic_resolution=%d frameskip=%d auto_reduction=%d",
        r->requested,r->requested_valid,r->profile->name,
        r->profile->resolution_preset==3?1024:r->profile->resolution_preset==2?640:r->profile->resolution_preset==1?480:320,
        r->profile->resolution_preset==3?768:r->profile->resolution_preset==2?480:r->profile->resolution_preset==1?360:240,
        r->profile->target_hz,r->profile->interpolation_poses,r->profile->two_panels,
        r->flags.shader_exact,r->flags.texture_const,r->display_requested,r->display_effective,r->fallback_used,
        r->flags.audio_first,r->flags.budget_admission,r->flags.compose_clear,
        r->flags.keep_upper_depth,r->flags.raw_registers,r->flags.prime_ms,
        r->flags.gpu_probe_exact,r->flags.diag,r->flags.collect_logs,
        r->flags.dynamic_resolution,r->flags.frameskip,r->flags.auto_reduction);
    if(n<0||(uint32_t)n>=capacity){if(capacity)buffer[0]=0;return 0;}
    return n;
}
