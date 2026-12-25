#!/usr/bin/env python3
"""Phase 3 launchers, profiles, KMS fallback, diagnostics and coexistence."""
import hashlib
import importlib.util
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/phase3"))
from profile_table import PROFILES, RUNTIME_ROOT

LAUNCHERS = ROOT / "tools/phase3/launchers"
CORE = ROOT / "tools/phase3/phase3-launch.sh"
COEXIST = ROOT / "tools/phase3/coexist.py"

CAPTURE_ENV = [
    "RGDS_P3_PROFILE", "RGDS_P3_SHADER_EXACT", "RGDS_P3_TEXTURE_CONST",
    "RGDS_DISPLAY_KMS", "RGDS_P3_DIAG", "RGDS_P2R_AUDIO_FIRST", "RGDS_P2R_BUDGET",
    "RGDS_P2R_PRIME_MS", "RGDS_P2R_COMPOSE_CLEAR", "RGDS_P2R_KEEP_UPPER_DEPTH",
    "RGDS_P2R_RAW_REGISTERS", "RGDS_P2_GPU_PROBE", "RGDS_P3_NATIVE_DEFAULT",
    "RGDS_INPUT_TRACE", "RGDS_DIAG_TRACE", "RGDS_P3_FALLBACK_ACTIVE",
]


def snapshot(tree):
    result = {}
    tree = Path(tree)
    if not tree.exists():
        return result
    for path in sorted(tree.rglob("*")):
        rel = path.relative_to(tree).as_posix()
        if path.is_symlink():
            result[rel] = ("link", os.readlink(path))
        elif path.is_dir():
            result[rel] = ("dir", None)
        else:
            result[rel] = ("file", hashlib.sha256(path.read_bytes()).hexdigest(),
                           stat.S_IMODE(path.stat().st_mode))
    return result


def stage(ports, *, with_stable=False):
    root = ports / RUNTIME_ROOT
    (root / "prep").mkdir(parents=True)
    for spec in PROFILES.values():
        shutil.copy2(LAUNCHERS / spec["launcher"], ports / spec["launcher"])
        (ports / spec["launcher"]).chmod(0o755)
    shutil.copy2(CORE, root / "phase3-launch.sh")
    (root / "phase3-launch.sh").chmod(0o755)
    shutil.copy2(COEXIST, root / "phase3_coexist.py")
    (root / "phase3_coexist.py").chmod(0o755)
    (root / "recipe.json").write_text("{}\n")
    game = root / "game.elf"
    game.write_text('''#!/usr/bin/env bash
set -eu
if [[ -n "${RGDS_TEST_CAPTURE:-}" ]]; then
    {
        for name in RGDS_P3_PROFILE RGDS_P3_SHADER_EXACT RGDS_P3_TEXTURE_CONST RGDS_DISPLAY_KMS RGDS_P3_DIAG \\
            RGDS_P2R_AUDIO_FIRST RGDS_P2R_BUDGET RGDS_P2R_PRIME_MS RGDS_P2R_COMPOSE_CLEAR \\
            RGDS_P2R_KEEP_UPPER_DEPTH RGDS_P2R_RAW_REGISTERS RGDS_P2_GPU_PROBE RGDS_P3_NATIVE_DEFAULT \\
            RGDS_INPUT_TRACE RGDS_DIAG_TRACE RGDS_P3_FALLBACK_ACTIVE; do
            eval "value=\\${$name:-}"
            printf '%s=%s\\n' "$name" "$value"
        done
        printf 'args=%s\\n' "$*"
    } >> "$RGDS_TEST_CAPTURE"
    printf '%s\\n' '---' >> "$RGDS_TEST_CAPTURE"
fi
mode=${RGDS_TEST_GAME_MODE:-ok}
if [[ "$mode" == kms_fail || "$mode" == always_fail ]]; then
    if [[ "$mode" == always_fail || "${RGDS_DISPLAY_KMS:-}" == 1 && "${RGDS_P3_FALLBACK_ACTIVE:-}" != 1 ]]; then
        echo "[mock-game] backend failure kms=${RGDS_DISPLAY_KMS:-} fallback=${RGDS_P3_FALLBACK_ACTIVE:-}"
        if [[ "$mode" == kms_fail ]]; then exit 77; else exit 78; fi
    fi
fi
if [[ "$mode" == error1 ]]; then exit 1; fi
if [[ "$mode" == crash139 ]]; then exit 139; fi
echo "[mock-game] running profile=${RGDS_P3_PROFILE:-} kms=${RGDS_DISPLAY_KMS:-} fallback=${RGDS_P3_FALLBACK_ACTIVE:-}"
exit 0
''')
    game.chmod(0o755)
    prep = root / "prep"
    (prep / "prep_ui.py").write_text('''import os, sys
if os.environ.get("MOCK_PREP_FAIL"):
    print("[prep-ui] preparation failed: MISSING_ROM: BASEROM.Z64 NOT FOUND", flush=True)
    raise SystemExit(int(os.environ["MOCK_PREP_FAIL"]))
print("[prep-ui] cache valid; launching without reconstruction", flush=True)
''')
    (prep / "prep_storage.py").write_text('import sys\nprint("[prep-storage] sync ok", flush=True)\n')
    if with_stable:
        stable = ports / "oot-rgds-plus" / "oot-rgds-native"
        (stable / "saves").mkdir(parents=True)
        (stable / "config").mkdir(parents=True)
        save = bytes(range(256)) * 128
        (stable / "saves/oot-native.sram").write_bytes(save)
        (stable / "oot-native.sram").write_bytes(save)
        (stable / "config/options.txt").write_text("resolution=1\nfps=2\nvol_music=70\n")
        (stable / "cache").mkdir()
        (stable / "cache/cache-marker").write_text("must not be copied")
    return root


def parse_captures(path):
    runs, current = [], {}
    if not path.exists():
        return runs
    for line in path.read_text().splitlines():
        if line == "---":
            runs.append(current)
            current = {}
        else:
            key, value = line.split("=", 1)
            current[key] = value
    assert not current
    return runs


def run_launcher(ports, name, env_extra=None, timeout=20):
    env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    for var in CAPTURE_ENV + ["RGDS_P3_FALLBACK_ACTIVE", "RGDS_P3_DIAG", "RGDS_INPUT_TRACE",
                              "RGDS_DIAG_TRACE"]:
        env.pop(var, None)
    if env_extra:
        env.update(env_extra)
    launcher = ports / PROFILES[name]["launcher"]
    return subprocess.run(["bash", str(launcher)], env=env, capture_output=True,
                          text=True, timeout=timeout)


def test_optimized_and_all_profiles():
    with tempfile.TemporaryDirectory(prefix="p3 ports with spaces ") as td:
        base = Path(td)
        ports = base / "ports with spaces"
        ports.mkdir()
        root = stage(ports, with_stable=True)
        stable = ports / "oot-rgds-plus"
        stable_before = snapshot(stable)
        capture = base / "capture.txt"
        r = run_launcher(ports, "optimized", {"RGDS_TEST_CAPTURE": str(capture)})
        assert r.returncode == 0, (r.stdout, r.stderr)
        runs = parse_captures(capture)
        assert len(runs) == 1
        env = PROFILES["optimized"]["env"]
        for key in env:
            assert runs[0].get(key) == env[key], (key, runs[0].get(key), env[key])
        assert runs[0].get("RGDS_P3_FALLBACK_ACTIVE", "") == ""
        # dirs created, stable untouched, experimental seeded copy only saves/config
        data = root / "oot-rgds-native"
        for sub in ("cache", "saves", "config", "logs"):
            assert (data / sub).is_dir()
        assert (data / "saves/oot-native.sram").read_bytes() == (stable / "oot-rgds-native/saves/oot-native.sram").read_bytes()
        assert (data / "oot-native.sram").read_bytes() == (stable / "oot-rgds-native/oot-native.sram").read_bytes()
        assert (data / "config/options.txt").read_bytes() == (stable / "oot-rgds-native/config/options.txt").read_bytes()
        assert (data / "phase3-seed-manifest.json").is_file()
        assert not (data / "cache/cache-marker").exists()
        assert snapshot(stable) == stable_before
        log = (data / "logs/launch.log").read_text()
        assert "[launcher] launch start mode=oot-rgds-plus-1024-phase3 profile=optimized core=phase3" in log
        assert "[launcher] profile requested=optimized effective=optimized resolution=1024x768 target=60" in log
        assert "display_requested=sdl display_effective=sdl fallback=0 audio_first=1 budget=0" in log
        assert f"shader_exact={env['RGDS_P3_SHADER_EXACT']} texture_const={env['RGDS_P3_TEXTURE_CONST']}" in log
        assert "[phase3-coexist] imported" in log
        assert "[launcher] exit=0" in log
        # A second coexist pass preserves existing experimental state and stable.
        save = data / "saves/oot-native.sram"
        save.write_bytes(b"changed-in-experiment" + bytes(32768 - 21))
        r = subprocess.run([sys.executable, str(root / "phase3_coexist.py"), "--ports", str(ports)],
                           capture_output=True, text=True)
        assert r.returncode == 0 and "[phase3-coexist]" in r.stdout
        assert save.read_bytes().startswith(b"changed-in-experiment")
        assert snapshot(stable) == stable_before

        # Every profile launcher exports its documented env set.
        for name in PROFILES:
            if name == "optimized":
                continue
            capture.unlink(missing_ok=True)
            r = run_launcher(ports, name, {"RGDS_TEST_CAPTURE": str(capture)})
            assert r.returncode == 0, (name, r.stdout, r.stderr)
            runs = parse_captures(capture)
            assert len(runs) == 1, (name, len(runs))
            for key, value in PROFILES[name]["env"].items():
                assert runs[0].get(key) == value, (name, key, runs[0].get(key), value)
            if name == "diagnostic":
                assert runs[0]["RGDS_INPUT_TRACE"] == "1"
                assert runs[0]["RGDS_DIAG_TRACE"] == "1"
                diag_dir = data / "logs/diagnostic"
                assert diag_dir.is_dir() and stat.S_IMODE(diag_dir.stat().st_mode) == 0o700
                diag_logs = list(diag_dir.glob("launch-*.log"))
                meta = list(diag_dir.glob("diagnostic-*.txt"))
                assert diag_logs and meta
                assert any("[mock-game] running" in p.read_text() for p in diag_logs)
                text = meta[0].read_text()
                assert "profile_effective=diagnostic" in text and "exit_status=0" in text
                assert all(p.stat().st_size <= 262144 for p in diag_logs + meta)
            if PROFILES[name]["display"] == "kms":
                assert runs[0]["RGDS_DISPLAY_KMS"] == "1"
            assert snapshot(stable) == stable_before


def test_kms_fallback_no_loop():
    with tempfile.TemporaryDirectory(prefix="p3 kms fallback ") as td:
        base = Path(td)
        ports = base / "ports"
        ports.mkdir()
        root = stage(ports)
        capture = base / "capture.txt"
        r = run_launcher(ports, "direct_kms", {"RGDS_TEST_CAPTURE": str(capture),
                                               "RGDS_TEST_GAME_MODE": "kms_fail"})
        assert r.returncode == 0, (r.stdout, r.stderr)
        runs = parse_captures(capture)
        assert len(runs) == 2, len(runs)
        assert runs[0]["RGDS_DISPLAY_KMS"] == "1" and runs[0]["RGDS_P3_FALLBACK_ACTIVE"] == ""
        assert runs[1]["RGDS_DISPLAY_KMS"] == "0" and runs[1]["RGDS_P3_FALLBACK_ACTIVE"] == "1"
        assert runs[0]["RGDS_P3_PROFILE"] == runs[1]["RGDS_P3_PROFILE"] == "direct_kms"
        log = (root / "oot-rgds-native/logs/launch.log").read_text()
        assert "display backend failure status=77; retrying once with SDL fallback" in log
        assert "display_requested=kms display_effective=sdl fallback=1" in log
        assert "[launcher] SDL fallback exit=0" in log

        capture.unlink()
        r = run_launcher(ports, "max_experimental", {"RGDS_TEST_CAPTURE": str(capture),
                                                      "RGDS_TEST_GAME_MODE": "always_fail"})
        assert r.returncode == 78, (r.returncode, r.stdout, r.stderr)
        runs = parse_captures(capture)
        assert len(runs) == 1, (len(runs), "non-77 backend exit must not trigger fallback retry")
        logs = b""
        for name in ("launch.log", "launch.log.1", "launch.log.2", "launch.log.3"):
            path = root / "oot-rgds-native/logs" / name
            if path.is_file():
                logs += path.read_bytes()
        log = logs.decode()
        latest = (root / "oot-rgds-native/logs/launch.log").read_text()
        last_section = latest.rsplit("[launcher] launch start", 1)[1]
        assert "[launcher] exit=78" in last_section and "SDL fallback" not in last_section, last_section

        for mode, expected in (("error1", 1), ("crash139", 139)):
            capture.unlink(missing_ok=True)
            r = run_launcher(ports, "direct_kms", {"RGDS_TEST_CAPTURE": str(capture),
                                                   "RGDS_TEST_GAME_MODE": mode})
            assert r.returncode == expected, (mode, r.returncode, r.stdout, r.stderr)
            runs = parse_captures(capture)
            assert len(runs) == 1, (mode, len(runs), "must not retry ordinary errors/signals")
            assert runs[0]["RGDS_DISPLAY_KMS"] == "1"


def test_prep_failure_and_isolation():
    with tempfile.TemporaryDirectory(prefix="p3 prep fail ") as td:
        base = Path(td)
        ports = base / "ports"
        ports.mkdir()
        root = stage(ports)
        capture = base / "capture.txt"
        r = run_launcher(ports, "optimized", {"MOCK_PREP_FAIL": "2",
                                               "RGDS_TEST_CAPTURE": str(capture)})
        assert r.returncode == 2, (r.returncode, r.stdout, r.stderr)
        assert not capture.exists(), "game must not run after failed prep"
        log = (root / "oot-rgds-native/logs/launch.log").read_text()
        assert "[prep-ui] preparation failed: MISSING_ROM" in log
        assert "[launcher] preparation failed status=2" in log
        assert "verify baserom.z64 (USA 1.0 .z64)" in log

        # Missing runtime fails cleanly.
        (root / "game.elf").unlink()
        r = run_launcher(ports, "optimized")
        assert r.returncode == 2
        # Experimental data symlink alias to stable must be refused before writes.
        stable_root = ports / "oot-rgds-plus" / "oot-rgds-native"
        stable_root.mkdir(parents=True)
        (stable_root / "sentinel").write_text("stable")
        before = snapshot(ports / "oot-rgds-plus")
        shutil.rmtree(root / "oot-rgds-native")
        (root / "oot-rgds-native").symlink_to(stable_root, target_is_directory=True)
        r = run_launcher(ports, "optimized")
        assert r.returncode == 2
        assert snapshot(ports / "oot-rgds-plus") == before


def test_coexist_rollback():
    spec = importlib.util.spec_from_file_location("phase3_coexist", COEXIST)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    with tempfile.TemporaryDirectory(prefix="p3 coexist rollback ") as td:
        ports = Path(td) / "ports"
        stable = ports / "oot-rgds-plus/oot-rgds-native"
        (stable / "saves").mkdir(parents=True)
        (stable / "config").mkdir(parents=True)
        save = bytes(range(256)) * 128
        (stable / "saves/oot-native.sram").write_bytes(save)
        (stable / "oot-native.sram").write_bytes(save)
        (stable / "config/options.txt").write_text("deadzone=12\n")
        before = snapshot(ports / "oot-rgds-plus")
        orig = mod._atomic_copy
        def failing(src, dst, created):
            if dst.name == "options.txt":
                raise OSError("simulated config copy failure")
            return orig(src, dst, created)
        mod._atomic_copy = failing
        raised = False
        try:
            mod.seed(ports)
        except OSError:
            raised = True
        finally:
            mod._atomic_copy = orig
        assert raised
        data = ports / RUNTIME_ROOT / "oot-rgds-native"
        assert not (data / "oot-native.sram").exists()
        assert not (data / "saves/oot-native.sram").exists()
        assert not (data / "config/options.txt").exists()
        assert not (data / "phase3-seed-manifest.json").exists()
        assert snapshot(ports / "oot-rgds-plus") == before
        # Clean retry imports everything once.
        result = mod.seed(ports)
        assert result["status"] == "imported"
        assert (data / "saves/oot-native.sram").read_bytes() == save
        assert (data / "config/options.txt").read_text() == "deadzone=12\n"
        assert snapshot(ports / "oot-rgds-plus") == before


test_optimized_and_all_profiles()
test_kms_fallback_no_loop()
test_prep_failure_and_isolation()
test_coexist_rollback()
print("PASS: Phase 3 profile launchers, env mapping, KMS SDL fallback, diagnostics and coexistence")
