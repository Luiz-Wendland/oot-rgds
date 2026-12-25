#!/usr/bin/env bash
# Phase 3 experimental core launcher. Runs from
# <Ports>/oot-rgds-plus-1024-phase3/phase3-launch.sh; profile launchers beside
# the game folder select a profile by exporting RGDS_P3_* and P2R_* flags.
# The stable <Ports>/oot-rgds-plus installation is never opened for writing.
set -eu
umask 077
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ports=$(CDPATH= cd -- "$root/.." && pwd)

refuse() { printf '[launcher] %s\n' "$1" >&2; exit 2; }
[[ "${root##*/}" == "oot-rgds-plus-1024-phase3" ]] ||
    refuse "refusing unexpected Phase 3 root name: ${root##*/}"
[[ -d "$root" && ! -L "$root" ]] || refuse "refusing symlinked experimental root"
if [[ -e "$ports/oot-rgds-plus" ]]; then
    stable_real=$(CDPATH= cd -- "$ports/oot-rgds-plus" 2>/dev/null && pwd -P || true)
    root_real=$(CDPATH= cd -- "$root" && pwd -P)
    [[ -z "$stable_real" || "$root_real" != "$stable_real" ]] ||
        refuse "experimental root aliases stable installation"
fi

# Requested/effective profile normalization. Unknown requests fail closed to
# the recommended optimized 1024/60 SDL profile.
requested_profile=${RGDS_P3_PROFILE:-unset}
case "${RGDS_P3_PROFILE:-}" in
    reference|optimized|experimental_gles|direct_kms|max_experimental|diagnostic)
        profile=$RGDS_P3_PROFILE ;;
    '')
        profile=optimized ;;
    *)
        printf '[launcher] unknown profile requested=%s; using optimized\n' "$requested_profile" >&2
        profile=optimized ;;
esac
export RGDS_P3_PROFILE="$profile"
# Profile policy defaults, used only if a launcher/core was invoked without
# explicit variables. Explicit launcher exports always win.
case "$profile" in
    reference)
        d_shader=1; d_texture=0; d_kms=0; d_diag=0; d_audio=0; d_budget=1; d_clear=1; d_depth=1; d_raw=1 ;;
    optimized)
        d_shader=1; d_texture=0; d_kms=0; d_diag=0; d_audio=1; d_budget=0; d_clear=0; d_depth=0; d_raw=0 ;;
    experimental_gles)
        d_shader=0; d_texture=1; d_kms=0; d_diag=0; d_audio=1; d_budget=0; d_clear=0; d_depth=0; d_raw=0 ;;
    direct_kms)
        d_shader=1; d_texture=0; d_kms=1; d_diag=0; d_audio=1; d_budget=0; d_clear=0; d_depth=0; d_raw=0 ;;
    max_experimental)
        d_shader=0; d_texture=1; d_kms=1; d_diag=0; d_audio=1; d_budget=1; d_clear=0; d_depth=0; d_raw=0 ;;
    diagnostic)
        d_shader=1; d_texture=0; d_kms=0; d_diag=1; d_audio=1; d_budget=0; d_clear=0; d_depth=0; d_raw=0 ;;
esac
export RGDS_P3_SHADER_EXACT="${RGDS_P3_SHADER_EXACT:-$d_shader}"
export RGDS_P3_TEXTURE_CONST="${RGDS_P3_TEXTURE_CONST:-$d_texture}"
export RGDS_DISPLAY_KMS="${RGDS_DISPLAY_KMS:-$d_kms}"
export RGDS_P3_DIAG="${RGDS_P3_DIAG:-$d_diag}"
export RGDS_P2R_AUDIO_FIRST="${RGDS_P2R_AUDIO_FIRST:-$d_audio}"
export RGDS_P2R_BUDGET="${RGDS_P2R_BUDGET:-$d_budget}"
export RGDS_P2R_PRIME_MS="${RGDS_P2R_PRIME_MS:-32}"
export RGDS_P2R_COMPOSE_CLEAR="${RGDS_P2R_COMPOSE_CLEAR:-$d_clear}"
export RGDS_P2R_KEEP_UPPER_DEPTH="${RGDS_P2R_KEEP_UPPER_DEPTH:-$d_depth}"
export RGDS_P2R_RAW_REGISTERS="${RGDS_P2R_RAW_REGISTERS:-$d_raw}"
export RGDS_P2_GPU_PROBE="${RGDS_P2_GPU_PROBE:-exact}"
export RGDS_P3_NATIVE_DEFAULT=1

data="$root/oot-rgds-native"
for p in "$data" "$data/cache" "$data/saves" "$data/config" "$data/logs"; do
    if [[ -L "$p" || ( -e "$p" && ! -d "$p" ) ]]; then
        refuse "refusing symlinked or non-directory experimental path: $p"
    fi
done
cache="$data/cache"
logs="$data/logs"
rom="$cache/baserom-decompressed.z64"
payload="$cache/external-data.bin"
mkdir -p "$cache" "$data/saves" "$data/config" "$logs"

# Bounded log rotation (max ~256 KiB per file, keep 3 files)
log="$logs/launch.log"
if [[ -f "$log" ]] && (( $(wc -c < "$log" 2>/dev/null || echo 0) > 262144 )); then
    [[ -f "$logs/launch.log.2" ]] && mv -f "$logs/launch.log.2" "$logs/launch.log.3" || true
    [[ -f "$logs/launch.log.1" ]] && mv -f "$logs/launch.log.1" "$logs/launch.log.2" || true
    mv -f "$log" "$logs/launch.log.1" || true
fi
exec >> "$log" 2>&1

input_trace=0
[[ "${RGDS_INPUT_TRACE:-}" == 1 ]] && input_trace=1
input_trace_marker="$root/.rgds-input-trace"
if [[ -f "$input_trace_marker" && ! -L "$input_trace_marker" && ! -s "$input_trace_marker" ]]; then
    export RGDS_INPUT_TRACE=1
    input_trace=1
fi

log_profile() {
    local fallback="$1" display_eff
    if [[ "$fallback" == 1 && "$RGDS_DISPLAY_KMS" == 1 ]]; then display_eff=sdl; else
        [[ "$RGDS_DISPLAY_KMS" == 1 ]] && display_eff=kms || display_eff=sdl
    fi
    printf '[launcher] profile requested=%s effective=%s resolution=1024x768 target=60 logic_hz=20 poses=3 panels=2 shader_exact=%s texture_const=%s display_requested=%s display_effective=%s fallback=%s audio_first=%s budget=%s compose_clear=%s keep_upper_depth=%s raw_registers=%s prime_ms=%s gpu_probe=%s diag=%s input_trace=%s dynamic_resolution=0 frameskip=0 auto_reduction=0\n' \
        "$requested_profile" "$profile" "$RGDS_P3_SHADER_EXACT" "$RGDS_P3_TEXTURE_CONST" \
        "$([[ "$RGDS_DISPLAY_KMS" == 1 ]] && echo kms || echo sdl)" "$display_eff" "$fallback" \
        "$RGDS_P2R_AUDIO_FIRST" "$RGDS_P2R_BUDGET" "$RGDS_P2R_COMPOSE_CLEAR" \
        "$RGDS_P2R_KEEP_UPPER_DEPTH" "$RGDS_P2R_RAW_REGISTERS" "$RGDS_P2R_PRIME_MS" \
        "$RGDS_P2_GPU_PROBE" "$RGDS_P3_DIAG" "$input_trace"
}

printf '[launcher] launch start mode=%s profile=%s core=phase3\n' "${root##*/}" "$profile"
printf '[launcher] input_trace=%s\n' "$input_trace"
log_profile 0

if [[ ! -x "$root/game.elf" || -L "$root/game.elf" || ! -f "$root/recipe.json" || -L "$root/recipe.json" ]]; then
    printf '[launcher] Missing runtime or recipe in %s\n' "$root" >&2
    exit 2
fi

# Release run-port's single-panel policy once, before the preparation UI.
log_backlights() {
    local p power brightness
    for p in /sys/class/backlight/*; do
        [[ -d "$p" ]] || continue
        power=?; brightness=?
        if [[ -r "$p/bl_power" ]]; then read -r power < "$p/bl_power" || true; fi
        if [[ -r "$p/actual_brightness" ]]; then read -r brightness < "$p/actual_brightness" || true; fi
        printf '[launcher] %s %s power=%s actual_brightness=%s\n' "$1" "${p##*/}" "$power" "$brightness"
    done
    if [[ -e /run/banana/panel-off ]]; then
        printf '[launcher] %s firmware panel-off marker present\n' "$1"
    fi
}
restore_lower_panel() {
    local helper=${2:-/usr/libexec/banana/one-panel}
    [[ "${BANANA_SECOND:-1}" != 0 && -r "$helper" ]] || return 0
    printf '[launcher] %s restoring both panels via firmware helper\n' "$1"
    if ! (
        . "$helper" || exit 1
        declare -F one_panel_dark >/dev/null && declare -F one_panel_restore >/dev/null || exit 1
        dark_rc=0
        one_panel_dark top '' || dark_rc=$?
        one_panel_restore || exit 1
        exit "$dark_rc"
    ); then
        printf '[launcher] %s optional one-panel helper failed; continuing\n' "$1"
    fi
}
panel_marker_valid() {
    python3 -I -S -B - "$1" <<'PY'
import re, sys
try:
    data=open(sys.argv[1],"rb").read(256)
except FileNotFoundError:
    sys.exit(0)
except OSError:
    sys.exit(1)
if len(data)>255 or b"\0" in data or not data.endswith(b"\n"):
    sys.exit(1)
lines=data[:-1].split(b"\n")
if len(lines) not in (1,2):
    sys.exit(1)
prefix=b"/sys/class/backlight/"
name=lines[0][len(prefix):] if lines[0].startswith(prefix) else b""
if not name or name in (b".",b"..") or re.fullmatch(rb"[A-Za-z0-9._-]+",name) is None:
    sys.exit(1)
if len(lines)==2 and (not lines[1] or len(lines[1])>62 or
        re.fullmatch(rb"[A-Za-z0-9._-]+",lines[1]) is None):
    sys.exit(1)
PY
}
if [[ -r /etc/banana/board && "${SDL_VIDEODRIVER:-}" != dummy ]]; then
    log_backlights before-prepare
    if [[ -e /run/banana/panel-off ]]; then
        restore_lower_panel before-prepare
        if [[ -e /run/banana/panel-off ]] && ! panel_marker_valid /run/banana/panel-off; then
            printf '[launcher] invalid BananaOS panel-off marker; refusing launch\n' >&2
            exit 2
        fi
    fi
    log_backlights preparation-display
fi

# Safe save/config coexistence: read stable tree only, seed the experimental
# tree atomically if it has no state yet. Never writes into oot-rgds-plus.
if [[ -f "$root/phase3_coexist.py" && ! -L "$root/phase3_coexist.py" ]]; then
    if ! env -u PYTHONPATH python3 -sB "$root/phase3_coexist.py" --ports "$ports" --root "$root" --data "$data"; then
        printf '[launcher] safe save/config coexistence failed; no game data changed\n' >&2
        exit 2
    fi
else
    printf '[launcher] phase3_coexist.py missing; continuing without stable-save import\n'
fi

# Diagnostic profile collects bounded text logs only (never ROM/saves/cache).
collect_diagnostics() {
    local exit_status="$1" diag_dir stamp src base
    [[ "$RGDS_P3_DIAG" == 1 ]] || return 0
    diag_dir="$logs/diagnostic"
    mkdir -p "$diag_dir"
    chmod 700 "$diag_dir" 2>/dev/null || true
    stamp=$(date -u +%Y%m%dT%H%M%SZ 2>/dev/null || printf 'run')-$$
    for src in "$logs/launch.log" "$logs/launch.log.1" "$logs/launch.log.2" "$logs/launch.log.3"; do
        [[ -f "$src" && ! -L "$src" ]] || continue
        base=${src##*/}
        tail -c 262144 "$src" > "$diag_dir/${base%.log}-$stamp.log" 2>/dev/null || true
        chmod 600 "$diag_dir/${base%.log}-$stamp.log" 2>/dev/null || true
    done
    {
        printf 'profile_requested=%s\nprofile_effective=%s\n' "$requested_profile" "$profile"
        printf 'RGDS_P3_SHADER_EXACT=%s\nRGDS_P3_TEXTURE_CONST=%s\nRGDS_DISPLAY_KMS=%s\nRGDS_P3_DIAG=%s\n' \
            "$RGDS_P3_SHADER_EXACT" "$RGDS_P3_TEXTURE_CONST" "$RGDS_DISPLAY_KMS" "$RGDS_P3_DIAG"
        printf 'RGDS_P2R_AUDIO_FIRST=%s\nRGDS_P2R_BUDGET=%s\nRGDS_P2R_PRIME_MS=%s\n' \
            "$RGDS_P2R_AUDIO_FIRST" "$RGDS_P2R_BUDGET" "$RGDS_P2R_PRIME_MS"
        printf 'exit_status=%s\n' "$exit_status"
        env -u PYTHONPATH python3 -sB - "$root/game.elf" "$root/recipe.json" <<'PY'
import hashlib, sys
for path in sys.argv[1:]:
    try:
        with open(path, "rb") as f:
            print(f"sha256_{path.rsplit('/', 1)[-1]}={hashlib.file_digest(f, 'sha256').hexdigest()}")
    except OSError as exc:
        print(f"sha256_{path.rsplit('/', 1)[-1]}=unavailable:{exc}")
PY
    } > "$diag_dir/diagnostic-$stamp.txt"
    chmod 600 "$diag_dir/diagnostic-$stamp.txt" 2>/dev/null || true
    printf '[launcher] diagnostic logs collected in %s\n' "$diag_dir"
}

prep_status=0
if env -u PYTHONPATH python3 -sB "$root/prep/prep_ui.py" \
    --rom "$root/baserom.z64" \
    --decompressed "$rom" \
    --game "$root/game.elf" \
    --recipe "$root/recipe.json" \
    --output "$payload" \
    --data-dir "$data" \
    --quiet-if-valid; then
    prep_status=0
else
    prep_status=$?
fi
if (( prep_status != 0 )); then
    printf '[launcher] preparation failed status=%s: verify baserom.z64 (USA 1.0 .z64) and cache in %s\n' "$prep_status" "$root"
    collect_diagnostics "$prep_status"
    exit "$prep_status"
fi

if [[ -r /etc/banana/board && "${SDL_VIDEODRIVER:-}" != dummy ]]; then
    log_backlights after-prepare
fi

gpu=/sys/class/devfreq/fde60000.gpu
original=
restore_gpu(){
    if [[ -n "$original" && $(cat "$gpu/governor" 2>/dev/null) == simple_ondemand ]]; then
        printf '%s\n' "$original" > "$gpu/governor" ||
            printf '[launcher] failed to restore GPU governor %s\n' "$original"
    fi
}
trap restore_gpu EXIT
interrupted=0
trap 'interrupted=143' TERM
trap 'interrupted=130' INT
trap 'interrupted=129' HUP
if [[ -w "$gpu/governor" ]] && grep -qw simple_ondemand "$gpu/available_governors" &&
   current=$(cat "$gpu/governor") && [[ "$current" != simple_ondemand ]]; then
    if printf '%s\n' simple_ondemand > "$gpu/governor"; then
        original=$current
    fi
fi
printf '[launcher] GPU governor=%s\n' "$(cat "$gpu/governor" 2>/dev/null || echo unavailable)"

status=0
printf '[launcher] preparation complete; starting game\n'
if (( !interrupted )); then
    log_profile 0
    if [[ "${RGDS_P3_FALLBACK_ACTIVE:-}" == 1 ]]; then
        env RGDS_P3_FALLBACK_ACTIVE=1 RGDS_DISPLAY_KMS=0 \
            "$root/game.elf" "$@" --rom "$rom" --data-dir "$data" || status=$?
    else
        "$root/game.elf" "$@" --rom "$rom" --data-dir "$data" || status=$?
    fi
    # Direct KMS is opt-in experimental: fall back to SDL exactly once, with
    # an explicit marker so a broken backend can never create a retry loop.
    if (( status != 0 && !interrupted )) && [[ "$RGDS_DISPLAY_KMS" == 1 &&
         "${RGDS_P3_FALLBACK_ACTIVE:-}" != 1 && "$status" != 126 && "$status" != 127 &&
         "$status" != 129 && "$status" != 130 && "$status" != 143 ]]; then
        printf '[launcher] display backend failure status=%s; retrying once with SDL fallback\n' "$status"
        log_profile 1
        status=0
        env RGDS_P3_FALLBACK_ACTIVE=1 RGDS_DISPLAY_KMS=0 \
            "$root/game.elf" "$@" --rom "$rom" --data-dir "$data" || status=$?
        printf '[launcher] SDL fallback exit=%s\n' "$status"
    fi
fi
if ! env -u PYTHONPATH python3 -sB "$root/prep/prep_storage.py" --sync-saves "$data" >/dev/null 2>&1; then
    printf '[launcher] save backup sync failed; verify storage before the next launch\n' >&2
    if (( status == 0 && !interrupted )); then status=1; fi
else
    printf '[launcher] save backup sync complete\n'
fi
if (( status == 0 )); then status=$interrupted; fi

collect_diagnostics "$status"

printf '\n[launcher] exit=%s\n' "$status"
exit "$status"
