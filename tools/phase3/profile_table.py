"""Single documented Phase 3 operational profile table.

Launchers in tools/phase3/launchers/ and port/p3_profile.c mirror this table.
Flags marked planned are exported now but inert until the owning module lands;
no new module flag is invented here beyond the agreed Phase 3 contract.
"""
from collections import OrderedDict

COMMON = OrderedDict([
    ("RGDS_P3_NATIVE_DEFAULT", "1"),
    ("RGDS_P2R_PRIME_MS", "32"),
    ("RGDS_P2_GPU_PROBE", "exact"),
])

PROFILES = OrderedDict([
    ("reference", {
        "label": "Reference 1024 (exact)",
        "launcher": "Ocarina of Time - Reference 1024.sh",
        "description": "1024x768/60 frozen reference path: P2 reference policy toggles, all Phase 3 shader/texture flags off, SDL backend.",
        "recommended": False,
        "display": "sdl",
        "sdl_fallback": False,
        "collect_logs": False,
        "env": OrderedDict([
            ("RGDS_P3_PROFILE", "reference"),
            ("RGDS_P3_SHADER_EXACT", "0"),
            ("RGDS_P3_TEXTURE_CONST", "0"),
            ("RGDS_DISPLAY_KMS", "0"),
            ("RGDS_P3_DIAG", "0"),
            ("RGDS_P2R_AUDIO_FIRST", "0"),
            ("RGDS_P2R_BUDGET", "1"),
            ("RGDS_P2R_PRIME_MS", "32"),
            ("RGDS_P2R_COMPOSE_CLEAR", "1"),
            ("RGDS_P2R_KEEP_UPPER_DEPTH", "1"),
            ("RGDS_P2R_RAW_REGISTERS", "1"),
            ("RGDS_P2_GPU_PROBE", "exact"),
            ("RGDS_P3_NATIVE_DEFAULT", "1"),
        ]),
    }),
    ("optimized", {
        "label": "Optimized 1024 (recommended)",
        "launcher": "Ocarina of Time - Optimized 1024.sh",
        "description": "Recommended first test: 1024x768/60 SDL with P2 safe defaults (audio-first, budget off, exact GPU probe); all Phase 3 shader/texture/KMS flags off.",
        "recommended": True,
        "display": "sdl",
        "sdl_fallback": False,
        "collect_logs": False,
        "env": OrderedDict([
            ("RGDS_P3_PROFILE", "optimized"),
            ("RGDS_P3_SHADER_EXACT", "0"),
            ("RGDS_P3_TEXTURE_CONST", "0"),
            ("RGDS_DISPLAY_KMS", "0"),
            ("RGDS_P3_DIAG", "0"),
            ("RGDS_P2R_AUDIO_FIRST", "1"),
            ("RGDS_P2R_BUDGET", "0"),
            ("RGDS_P2R_PRIME_MS", "32"),
            ("RGDS_P2R_COMPOSE_CLEAR", "0"),
            ("RGDS_P2R_KEEP_UPPER_DEPTH", "0"),
            ("RGDS_P2R_RAW_REGISTERS", "0"),
            ("RGDS_P2_GPU_PROBE", "exact"),
            ("RGDS_P3_NATIVE_DEFAULT", "1"),
        ]),
    }),
    ("experimental_gles", {
        "label": "Experimental GLES 1024",
        "launcher": "Ocarina of Time - Experimental GLES.sh",
        "description": "1024x768/60 SDL experimental shader/texture path: exact CC9 point/final clamps + constant-texture bypass (opt-in, host-proven finite domain).",
        "recommended": False,
        "display": "sdl",
        "sdl_fallback": False,
        "collect_logs": False,
        "env": OrderedDict([
            ("RGDS_P3_PROFILE", "experimental_gles"),
            ("RGDS_P3_SHADER_EXACT", "1"),
            ("RGDS_P3_TEXTURE_CONST", "1"),
            ("RGDS_DISPLAY_KMS", "0"),
            ("RGDS_P3_DIAG", "0"),
            ("RGDS_P2R_AUDIO_FIRST", "1"),
            ("RGDS_P2R_BUDGET", "0"),
            ("RGDS_P2R_PRIME_MS", "32"),
            ("RGDS_P2R_COMPOSE_CLEAR", "0"),
            ("RGDS_P2R_KEEP_UPPER_DEPTH", "0"),
            ("RGDS_P2R_RAW_REGISTERS", "0"),
            ("RGDS_P2_GPU_PROBE", "exact"),
            ("RGDS_P3_NATIVE_DEFAULT", "1"),
        ]),
    }),
    ("direct_kms", {
        "label": "Direct KMS 1024 (experimental)",
        "launcher": "Ocarina of Time - Direct KMS.sh",
        "description": "1024x768/60 opt-in DRM/KMS direct scanout + independent lower, SDL backend default path; shader/texture flags off; launcher retries once with SDL if the backend fails.",
        "recommended": False,
        "display": "kms",
        "sdl_fallback": True,
        "collect_logs": False,
        "env": OrderedDict([
            ("RGDS_P3_PROFILE", "direct_kms"),
            ("RGDS_P3_SHADER_EXACT", "0"),
            ("RGDS_P3_TEXTURE_CONST", "0"),
            ("RGDS_DISPLAY_KMS", "1"),
            ("RGDS_P3_DIAG", "0"),
            ("RGDS_P2R_AUDIO_FIRST", "1"),
            ("RGDS_P2R_BUDGET", "0"),
            ("RGDS_P2R_PRIME_MS", "32"),
            ("RGDS_P2R_COMPOSE_CLEAR", "0"),
            ("RGDS_P2R_KEEP_UPPER_DEPTH", "0"),
            ("RGDS_P2R_RAW_REGISTERS", "0"),
            ("RGDS_P2_GPU_PROBE", "exact"),
            ("RGDS_P3_NATIVE_DEFAULT", "1"),
        ]),
    }),
    ("max_experimental", {
        "label": "Max Experimental 1024",
        "launcher": "Ocarina of Time - Max Experimental.sh",
        "description": "1024x768/60 maximum compatible opt-in combination: exact clamps + constant-texture bypass + direct KMS with SDL fallback + explicit predictive budget.",
        "recommended": False,
        "display": "kms",
        "sdl_fallback": True,
        "collect_logs": False,
        "env": OrderedDict([
            ("RGDS_P3_PROFILE", "max_experimental"),
            ("RGDS_P3_SHADER_EXACT", "1"),
            ("RGDS_P3_TEXTURE_CONST", "1"),
            ("RGDS_DISPLAY_KMS", "1"),
            ("RGDS_P3_DIAG", "0"),
            ("RGDS_P2R_AUDIO_FIRST", "1"),
            ("RGDS_P2R_BUDGET", "1"),
            ("RGDS_P2R_PRIME_MS", "32"),
            ("RGDS_P2R_COMPOSE_CLEAR", "0"),
            ("RGDS_P2R_KEEP_UPPER_DEPTH", "0"),
            ("RGDS_P2R_RAW_REGISTERS", "0"),
            ("RGDS_P2_GPU_PROBE", "exact"),
            ("RGDS_P3_NATIVE_DEFAULT", "1"),
        ]),
    }),
    ("diagnostic", {
        "label": "Diagnostic 1024 (collect logs)",
        "launcher": "Ocarina of Time - Diagnostic.sh",
        "description": "1024x768/60 SDL diagnostic run: input/SDL tracing plus bounded log collection into the experimental data directory.",
        "recommended": False,
        "display": "sdl",
        "sdl_fallback": False,
        "collect_logs": True,
        "env": OrderedDict([
            ("RGDS_P3_PROFILE", "diagnostic"),
            ("RGDS_P3_SHADER_EXACT", "0"),
            ("RGDS_P3_TEXTURE_CONST", "0"),
            ("RGDS_DISPLAY_KMS", "0"),
            ("RGDS_P3_DIAG", "1"),
            ("RGDS_P2R_AUDIO_FIRST", "1"),
            ("RGDS_P2R_BUDGET", "0"),
            ("RGDS_P2R_PRIME_MS", "32"),
            ("RGDS_P2R_COMPOSE_CLEAR", "0"),
            ("RGDS_P2R_KEEP_UPPER_DEPTH", "0"),
            ("RGDS_P2R_RAW_REGISTERS", "0"),
            ("RGDS_P2_GPU_PROBE", "exact"),
            ("RGDS_P3_NATIVE_DEFAULT", "1"),
            ("RGDS_INPUT_TRACE", "1"),
            ("RGDS_DIAG_TRACE", "1"),
        ]),
    }),
])

RUNTIME_ROOT = "oot-rgds-plus-1024-phase3"
ARCHIVE_NAME = "oot-rgds-plus-1024-phase3-experimental.zip"
RECOMMENDED_PROFILE = "optimized"

# Integrated opt-in flags exported by every Phase 3 launcher. Kept under the
# historical key name for verify_phase3_zip/report compatibility.
PLANNED_FLAGS = {
    "RGDS_DISPLAY_KMS": "opt-in DRM/KMS direct scanout + independent lower; SDL fallback active",
    "RGDS_P3_SHADER_EXACT": "opt-in exact CC9 point/final clamp profile (RGDS_P3_SHADER_EXACT=1); default off",
    "RGDS_P3_TEXTURE_CONST": "opt-in constant-texture detection/bypass (R2-041); default follows SHADER_EXACT unless set explicitly",
}

def launcher_text(name, spec):
    lines = [
        "#!/usr/bin/env bash",
        f"# {spec['launcher']} -- Phase 3 profile: {name}",
        f"# {spec['description']}",
        "set -eu",
        "umask 077",
        'ports=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)',
    ]
    for key, value in spec["env"].items():
        lines.append(f"export {key}={value}")
    lines += [
        f'core="$ports/{RUNTIME_ROOT}/phase3-launch.sh"',
        'if [[ ! -f "$core" || -L "$core" ]]; then',
        f'    printf "[launcher] missing Phase 3 core in %s\\n" "$ports" >&2',
        "    exit 2",
        "fi",
        'exec bash "$core" "$@"',
        "",
    ]
    return "\n".join(lines)
