#!/usr/bin/env bash
# Sourced after repo, donor and cc are set. Keep standalone ABI probes on
# the same per-source compatibility paths as the production game build.
selected="$(make -s --no-print-directory -C "$donor" -f "$repo/Makefile.native" CC="$cc" ARCH= native-donor-paths)"
bindings="$(make -s --no-print-directory -C "$donor" -f "$repo/Makefile.native" CC="$cc" ARCH= native-service-bindings)"
donor_options() {
    local source options
    local -a args
    extra=()
    if grep -Fxq "$1" <<<"$selected"; then
        extra=(-include "$repo/port/native_donor_paths.h")
    fi
    while IFS=$'\t' read -r source options; do
        if [[ "$1" == "$source" ]]; then
            read -r -a args <<<"$options"
            extra+=("${args[@]}")
            break
        fi
    done <<<"$bindings"
}
