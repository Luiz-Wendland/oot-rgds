#!/usr/bin/env bash
# Host-only Phase III diagnostics/telemetry test wrapper.
# The repository Makefile is owned by the integration lead; this script
# compiles the new modules/fixtures without editing it. Run with `bash`.
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/rgds-p3-diag-test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cc=${CC:-gcc}
warn="-std=c11 -O2 -Wall -Wextra -Werror -I$here/contracts -I$here/port"

echo "[p3-diag] compile p3_diag.c"
$cc $warn -c "$here/port/p3_diag.c" -o "$tmp/p3_diag.o"

echo "[p3-diag] fixture"
$cc $warn "$here/tests/p3_diag_fixture.c" "$here/port/p3_diag.c" -o "$tmp/p3_diag_fixture"
"$tmp/p3_diag_fixture"

echo "[p3-diag] crash record fixture"
mkdir -p "$tmp/crash"
set +e
"$tmp/p3_diag_fixture" --crash "$tmp/crash"
rc=$?
set -e
if [ "$rc" -ne 139 ]; then
    echo "unexpected crash child status: $rc" >&2
    exit 1
fi
grep -q '\[p3-diag\] crash signal=11' "$tmp/crash/logs/diagnostics/session-0001/errors.log"
grep -q 'stage=7 update=42' "$tmp/crash/logs/diagnostics/session-0001/errors.log"

echo "[p3-diag] telemetry gate fixture"
$cc $warn "$here/tests/p3_telemetry_fixture.c" \
    "$here/port/runtime_telemetry.c" "$here/port/p3_diag.c" \
    -o "$tmp/p3_telemetry_fixture"
"$tmp/p3_telemetry_fixture"

echo "[p3-diag] audio telemetry fixture"
$cc $warn -I"$here/contracts/sdl2" "$here/tests/p3_audio_telemetry_fixture.c" \
    "$here/port/banana_audio.c" -l:libSDL2-2.0.so.0 -lm \
    -o "$tmp/p3_audio_telemetry_fixture"
SDL_AUDIODRIVER=dummy "$tmp/p3_audio_telemetry_fixture"

echo "[p3-diag] offline analysis tools fixture"
python3 "$here/tests/p3_diag_tools_fixture.py"

echo "[p3-diag] real-session tool smoke"
mkdir -p "$tmp/session"
"$tmp/p3_diag_fixture" --write-session "$tmp/session"
python3 "$here/tools/phase3/analyze-session.py" \
    "$tmp/session/logs/diagnostics/session-0001" \
    --output "$tmp/analysis.json"
python3 "$here/tools/phase3/compare-sessions.py" \
    "$tmp/session/logs/diagnostics/session-0001" \
    "$tmp/session/logs/diagnostics/session-0001" \
    --output "$tmp/compare.json"
python3 "$here/tools/phase3/generate-report.py" \
    "$tmp/session/logs/diagnostics/session-0001" \
    "$tmp/session/logs/diagnostics/session-0001" --compare \
    --out "$tmp/report.md" --json-out "$tmp/report.json"
python3 - "$tmp" <<'PY'
import json, pathlib, sys
root = pathlib.Path(sys.argv[1])
a = json.loads((root / "analysis.json").read_text())
c = json.loads((root / "compare.json").read_text())
r = json.loads((root / "report.json").read_text())
assert a["physical_fps"] is None and a["physical_flips"] is None
assert a["performance"]["record_count"] == 2
assert a["audio"]["pump_count"] == 1
assert c["paired"] is True and c["physical_fps"] is None
assert r["physical_fps"] is None and r["comparison"]["paired"] is True
assert "unavailable" in (root / "report.md").read_text()
print("PASS: real diagnostic session analyzed, paired compared and reported offline")
PY

echo "[p3-diag] all diagnostics/telemetry host checks passed"
