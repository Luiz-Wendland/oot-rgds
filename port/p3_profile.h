#ifndef RGDS_P3_PROFILE_H
#define RGDS_P3_PROFILE_H
#include <stdint.h>

/* Phase 3 operational profiles. Launchers export the exact environment
 * flags; this module is the single documented table and an effective
 * requested/effective query for logs and tests. It does not invent
 * backend features: flags owned by other teams are exported unchanged
 * and remain inert until those modules consume them. */
enum RgdsP3ProfileId {
    RGDS_P3_PROFILE_REFERENCE,
    RGDS_P3_PROFILE_OPTIMIZED,
    RGDS_P3_PROFILE_EXPERIMENTAL_GLES,
    RGDS_P3_PROFILE_DIRECT_KMS,
    RGDS_P3_PROFILE_MAX_EXPERIMENTAL,
    RGDS_P3_PROFILE_DIAGNOSTIC,
    RGDS_P3_PROFILE_COUNT
};

struct RgdsP3Flags {
    int shader_exact;       /* RGDS_P3_SHADER_EXACT=0/1 (exact point/final clamps, integrated) */
    int texture_const;      /* RGDS_P3_TEXTURE_CONST=0/1 (constant-texture bypass, integrated) */
    int display_kms;        /* RGDS_DISPLAY_KMS=0/1 (opt-in DRM/KMS, integrated with SDL fallback) */
    int diag;               /* RGDS_P3_DIAG=0/1 */
    int audio_first;        /* RGDS_P2R_AUDIO_FIRST=0/1 (existing) */
    int budget_admission;   /* RGDS_P2R_BUDGET=0/1 (existing, opt-in) */
    int compose_clear;      /* RGDS_P2R_COMPOSE_CLEAR=0/1 (existing) */
    int keep_upper_depth;   /* RGDS_P2R_KEEP_UPPER_DEPTH=0/1 (existing) */
    int raw_registers;      /* RGDS_P2R_RAW_REGISTERS=0/1 (existing) */
    int prime_ms;           /* RGDS_P2R_PRIME_MS (existing, 32/48/64) */
    int gpu_probe_exact;    /* RGDS_P2_GPU_PROBE=exact (existing) */
    int sdl_fallback;       /* launcher retries once with SDL after KMS failure */
    int collect_logs;       /* RGDS_P3_DIAG log collection */
    int dynamic_resolution; /* always 0: no automatic resolution reduction */
    int frameskip;          /* always 0: no automatic frame skip */
    int auto_reduction;     /* always 0: no automatic quality/rate reduction */
};

struct RgdsP3Profile {
    enum RgdsP3ProfileId id;
    const char *name;
    const char *label;
    const char *launcher;
    const char *description;
    int resolution_preset;  /* 3 -> 1024x768 */
    unsigned target_hz;     /* 60 */
    int interpolation_poses;/* 3 poses per 20 Hz logic update */
    int two_panels;         /* 1 = both RG DS panels */
    struct RgdsP3Flags flags;
};

struct RgdsP3Resolved {
    const char *requested;
    int requested_valid;
    enum RgdsP3ProfileId effective;
    const struct RgdsP3Profile *profile;
    struct RgdsP3Flags flags;
    const char *display_requested;
    const char *display_effective;
    int fallback_used;
};

const struct RgdsP3Profile *rgds_p3_profile_by_id(int id);
const struct RgdsP3Profile *rgds_p3_profile_lookup(const char *name);
int rgds_p3_profile_parse(const char *name);
/* Resolve a requested name; unknown/empty requests fail closed to OPTIMIZED. */
void rgds_p3_profile_resolve(const char *requested, int fallback_used,
                             struct RgdsP3Resolved *out);
/* Read RGDS_P3_PROFILE and RGDS_P3_FALLBACK_ACTIVE from the environment. */
void rgds_p3_profile_resolve_env(struct RgdsP3Resolved *out);
/* Format one bounded log line: requested/effective profile and flags. */
int rgds_p3_profile_format(const struct RgdsP3Resolved *resolved,
                           char *buffer, uint32_t capacity);
#endif
