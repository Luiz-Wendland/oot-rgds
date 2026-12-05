#!/usr/bin/env bash
# BananaOS calls Ports launchers with Bash. Set the GPU policy for this game
# only; BananaOS can restore its own UI policy once the port returns.
set -eu
ports=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root="$ports/oot-special-da9d639"
log=$(mktemp "$root/launch.log.XXXXXX")
exec >> "$log" 2>&1

gpu=/sys/class/devfreq/fde60000.gpu
original=
restore_gpu(){
    if [[ -n "$original" && $(cat "$gpu/governor" 2>/dev/null) == simple_ondemand ]]; then
        printf '%s\n' "$original" > "$gpu/governor" ||
            printf '[launcher] failed to restore GPU governor %s\n' "$original"
    fi
}
trap restore_gpu EXIT
if [[ -w "$gpu/governor" ]] && grep -qw simple_ondemand "$gpu/available_governors" &&
   current=$(cat "$gpu/governor") && [[ "$current" != simple_ondemand ]]; then
    if printf '%s\n' simple_ondemand > "$gpu/governor"; then
        original=$current
    fi
fi
printf '[launcher] GPU governor=%s\n' "$(cat "$gpu/governor" 2>/dev/null || echo unavailable)"

status=0
"$root/game.elf" --rom "$ports/oot-rgds-native/baserom-decompressed.z64" --data-dir "$root/oot-rgds-native" || status=$?
printf '\n[launcher] exit=%s\n' "$status"
exit "$status"
