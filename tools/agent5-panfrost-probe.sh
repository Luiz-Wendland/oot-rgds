#!/bin/sh
# Explicit, temporary test only. Does not start or elevate the game.
set -eu
mode=${1:-}
pid=${2:-}
seconds=${3:-60}
case "$mode" in --read-only|--profile) ;; *) echo "usage: $0 --read-only|--profile GAME_PID [seconds]" >&2; exit 2;; esac
case "$pid" in ''|*[!0-9]*) exit 2;; esac
case "$seconds" in ''|*[!0-9]*) exit 2;; esac
[ "${#seconds}" -le 3 ] && [ "$seconds" -ge 2 ] && [ "$seconds" -le 120 ] || exit 2
[ -d "/proc/$pid/fdinfo" ] || { echo "Game PID not running" >&2; exit 1; }
device=/sys/class/devfreq/fde60000.gpu/device
driver=$(readlink "$device/driver")
[ "${driver##*/}" = panfrost ] || { echo "Not Panfrost" >&2; exit 1; }
profile="$device/profiling"
original=$(cat "$profile")
case "$original" in 0|1) ;; *) exit 1;; esac
changed=0
lock=
restore(){
    if [ "$changed" -eq 1 ]; then
        if ! printf '%s\n' "$original" > "$profile" || [ "$(cat "$profile")" != "$original" ]; then
            echo "ERROR restoring profiling; manually restore $original" >&2
        fi
    fi
    if [ -n "$lock" ]; then rmdir "$lock"; fi
}
trap 'restore' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
if [ "$mode" = --profile ]; then
    [ "$(id -u)" = 0 ] && [ -w "$profile" ] || { echo "Use root SSH shell; do not elevate game" >&2; exit 1; }
    awk '/^Uid:/ { ok=($2>0 && $3>0 && $4>0 && $5>0) } END { exit !ok }' "/proc/$pid/status" ||
        { echo "Profiling requires an unprivileged game process" >&2; exit 1; }
    mkdir /run/rgds-agent5-profile.lock || { echo "Profiling experiment already locked" >&2; exit 1; }
    lock=/run/rgds-agent5-profile.lock
    original=$(cat "$profile")
    case "$original" in 0|1) ;; *) exit 1;; esac
    if [ "$original" = 0 ]; then
        changed=1
        printf '1\n' > "$profile"
        [ "$(cat "$profile")" = 1 ] || exit 1
    fi
    sleep 2
fi
echo "kernel=$(uname -r) pid=$pid original_profiling=$original mode=$mode"
i=0
while [ "$i" -le "$seconds" ]; do
    [ -d "/proc/$pid/fdinfo" ] || exit 1
    printf 'sample=%s uptime=' "$i"; cat /proc/uptime
    printf 'profiling='; cat "$profile"
    found=0
    for f in "/proc/$pid/fdinfo/"*; do
        [ -r "$f" ] || continue
        if grep -q '^drm-driver:[[:space:]]*panfrost[[:space:]]*$' "$f"; then
            found=1
            printf 'fd=%s\n' "${f##*/}"
            grep -E '^drm-(driver|client-id|engine-|cycles-|curfreq-|maxfreq-|total-memory|resident-memory|active-memory|shared-memory|purgeable-memory)' "$f" || true
        fi
    done
    [ "$found" -eq 1 ] || echo 'Panfrost fdinfo unavailable'
    [ "$i" -lt "$seconds" ] || break
    i=$((i+1))
    sleep 1
done
