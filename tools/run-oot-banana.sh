#!/usr/bin/env bash
# BananaOS Ports entry point. The runtime, preparation scripts and recipe
# live beside the player's baserom.z64 in oot-rgds-plus/.
set -eu
umask 077
ports=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# Only the explicitly named diagnostic entry selects the fixed isolated
# sibling. No arbitrary data path override, no links to the main cache.
case "${0##*/}" in
    'Ocarina of Time - Prep Test.sh')
        root="$ports/oot-rgds-plus-prep-test"
        # Fail before mkdir/log rotation/preparation if this test
        # tree contains aliases to the main installation. Python is
        # already required by the loader; -I -S -B prevents imports
        # from the installation or writing bytecode during validation.
        if ! python3 -I -S -B - "$root" <<'PY'
import os, stat, sys
from pathlib import Path
root=Path(sys.argv[1])
def refuse(path):
    raise ValueError("refusing non-isolated test path: "+str(path))
def onerror(exc):
    raise exc
try:
    top=root.lstat()
    if not stat.S_ISDIR(top.st_mode):
        refuse(root)
    for directory,dirs,files in os.walk(root,followlinks=False,onerror=onerror):
        for name in dirs+files:
            path=Path(directory)/name
            entry=path.lstat()
            if entry.st_dev!=top.st_dev:
                refuse(path)
            if stat.S_ISDIR(entry.st_mode):
                if os.path.ismount(path):
                    refuse(path)
            elif not stat.S_ISREG(entry.st_mode) or entry.st_nlink!=1:
                refuse(path)
except (OSError,ValueError) as exc:
    print("[launcher] "+str(exc),file=sys.stderr)
    sys.exit(2)
PY
        then
            exit 2
        fi
        ;;
    *) root="$ports/oot-rgds-plus" ;;
esac
data="$root/oot-rgds-native"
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

# Opt-in runtime input diagnostics. The marker is deliberately local to the
# game tree, empty, regular, and not a symlink; inherited environment remains
# intact unless this explicit marker enables tracing.
input_trace=0
[[ "${RGDS_INPUT_TRACE:-}" == 1 ]] && input_trace=1
input_trace_marker="$root/.rgds-input-trace"
if [[ -f "$input_trace_marker" && ! -L "$input_trace_marker" && ! -s "$input_trace_marker" ]]; then
    export RGDS_INPUT_TRACE=1
    input_trace=1
fi
printf '[launcher] input_trace=%s\n' "$input_trace"

if [[ ! -x "$root/game.elf" || ! -f "$root/recipe.json" ]]; then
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
    sys.exit(0)  # A concurrent native release is equivalent to no marker.
except OSError:
    sys.exit(1)  # Match the native parser: other read/open failures are invalid.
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
printf '[launcher] launch start mode=%s\n' "${root##*/}"
if [[ -r /etc/banana/board && "${SDL_VIDEODRIVER:-}" != dummy ]]; then
    log_backlights before-prepare
    if [[ -e /run/banana/panel-off ]]; then
        restore_lower_panel before-prepare
        # A valid marker can still be released by the native platform after
        # SDL opens both displays. Only malformed input is unrecoverable.
        if [[ -e /run/banana/panel-off ]] && ! panel_marker_valid /run/banana/panel-off; then
            printf '[launcher] invalid BananaOS panel-off marker; refusing launch\n' >&2
            exit 2
        fi
    fi
    log_backlights preparation-display
fi
env -u PYTHONPATH python3 -sB "$root/prep/prep_ui.py" \
    --rom "$root/baserom.z64" \
    --decompressed "$rom" \
    --game "$root/game.elf" \
    --recipe "$root/recipe.json" \
    --output "$payload" \
    --data-dir "$data" \
    --quiet-if-valid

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
# Bash defers these traps until the foreground child has finished flushing.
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
    "$root/game.elf" "$@" --rom "$rom" --data-dir "$data" || status=$?
fi
if ! env -u PYTHONPATH python3 -sB "$root/prep/prep_storage.py" --sync-saves "$data" >/dev/null 2>&1; then
    printf '[launcher] save backup sync failed; verify storage before the next launch\n' >&2
    if (( status == 0 && !interrupted )); then status=1; fi
else
    printf '[launcher] save backup sync complete\n'
fi
if (( status == 0 )); then status=$interrupted; fi
printf '\n[launcher] exit=%s\n' "$status"
exit "$status"
