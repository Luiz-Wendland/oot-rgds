#!/usr/bin/env bash
# Ocarina of Time - Optimized 1024.sh -- Phase 3 profile: optimized
# Recommended first test: 1024x768/60 SDL with P2 safe defaults (audio-first, budget off, exact GPU probe); all Phase 3 shader/texture/KMS flags off.
set -eu
umask 077
ports=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export RGDS_P3_PROFILE=optimized
export RGDS_P3_SHADER_EXACT=0
export RGDS_P3_TEXTURE_CONST=0
export RGDS_DISPLAY_KMS=0
export RGDS_P3_DIAG=0
export RGDS_P2R_AUDIO_FIRST=1
export RGDS_P2R_BUDGET=0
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
