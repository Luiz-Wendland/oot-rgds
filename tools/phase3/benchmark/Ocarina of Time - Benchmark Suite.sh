#!/usr/bin/env bash
# Phase 3 on-device benchmark launcher (run from BananaOS Ports menu).
set -eu
root=/data/roms/ports/oot-rgds-plus-1024-phase3/bench
mkdir -p "$root/logs" "$root/results"
if [[ $# -eq 0 && -f "$root/launch-args.txt" ]]; then
    set -- $(cat "$root/launch-args.txt")
fi
stamp=$(date +%Y%m%d-%H%M%S)
log="$root/logs/suite-$stamp.log"
set +e
env -u PYTHONPATH python3 -sB "$root/run_suite.py" "$@" >> "$log" 2>&1
rc=$?
echo "$rc" > "$root/results/last_rc"
exit "$rc"
