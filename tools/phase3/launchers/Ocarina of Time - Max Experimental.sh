#!/usr/bin/env bash
# Ocarina of Time - Max Experimental.sh -- Phase 3 profile: max_experimental
# 1024x768/60 maximum compatible opt-in combination: exact clamps + constant-texture bypass + direct KMS with SDL fallback + explicit predictive budget.
set -eu
umask 077
ports=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export RGDS_P3_PROFILE=max_experimental
export RGDS_P3_SHADER_EXACT=1
export RGDS_P3_TEXTURE_CONST=1
export RGDS_DISPLAY_KMS=1
export RGDS_P3_DIAG=0
export RGDS_P2R_AUDIO_FIRST=1
export RGDS_P2R_BUDGET=1
export RGDS_P2R_PRIME_MS=32
export RGDS_P2R_COMPOSE_CLEAR=0
export RGDS_P2R_KEEP_UPPER_DEPTH=0
export RGDS_P2R_RAW_REGISTERS=0
export RGDS_P2_GPU_PROBE=exact
export RGDS_P3_NATIVE_DEFAULT=1
core="$ports/oot-rgds-plus-1024-phase3/phase3-launch.sh"
if [[ ! -f "$core" || -L "$core" ]]; then
    printf "[launcher] missing Phase 3 core in %s\n" "$ports" >&2
    exit 2
fi
exec bash "$core" "$@"
