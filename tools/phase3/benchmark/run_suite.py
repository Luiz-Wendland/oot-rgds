#!/usr/bin/env python3
"""On-device OOT-RGDS Phase 3 benchmark suite (3 maps x 6 presets = 18 passes).

Adapts the historical P2.1.1 matrix to the current Phase 3 experimental runtime.
The benchmark-capable ELF boots directly into each map with the in-memory debug
save, replays a tick-exact route, warms up for 200 logic updates and measures
400 updates. It does not read or write the canonical SRAM.

Stdlib only. Run on the RG DS Plus from the Ports launcher so BananaOS releases
the panels before starting. Host-side swap/logic rates are not physical panel
FPS or measured scanout flips.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import time
from datetime import datetime, timezone
import zipfile

HERE = Path(__file__).resolve().parent
DATA = HERE / "oot-rgds-native"
ELF = HERE / "bench-game.elf"
RECIPE = HERE / "bench-recipe.json"
ROM = DATA / "cache" / "baserom-decompressed.z64"
PAYLOAD = DATA / "cache" / "external-data.bin"
ROUTE_DIR = HERE / "routes"
RESULTS_ROOT = HERE / "results"
GPU_DEV = Path("/sys/class/devfreq/fde60000.gpu")

MAPS = [
    # folder name, RGDS_BENCH_MAP, scene label, scene id (hex), route filename
    ("kakariko", "kakariko", "spot01", "52", "route-kakariko.txt"),
    ("zoras-domain", "zoras", "spot07", "58", "route-zoras-domain.txt"),
    ("hyrule-field", "hyrule", "spot00", "51", "route-hyrule-field.txt"),
]
PRESETS = [
    # folder name, resolution index, fps index, width, height, target hz
    ("320x240-60", 0, 2, 320, 240, 60),
    ("480x360-60", 1, 2, 480, 360, 60),
    ("640x480-30", 2, 1, 640, 480, 30),
    ("640x480-60", 2, 2, 640, 480, 60),
    ("1024x768-20", 3, 0, 1024, 768, 20),
    ("1024x768-60", 3, 2, 1024, 768, 60),
]

# Entrances chosen to match the historical P2.1.1 routes/positions:
# Kakariko 0x0DC (same spawn as 0x0DB but skips the entrance intro cutscene),
# Zora's Domain 0x153 (ledge near the falls), Hyrule Field 0x0CD.
MAP_ENTRANCES = {
    "kakariko": "0x0DC",
    "zoras": "0x153",
    "hyrule": "0x0CD",
}

PROFILE_ENV = {
    "RGDS_P3_NATIVE_DEFAULT": "1",
    "RGDS_P3_PROFILE": "optimized",
    "RGDS_P3_SHADER_EXACT": "0",
    "RGDS_P3_TEXTURE_CONST": "0",
    "RGDS_DISPLAY_KMS": "0",
    "RGDS_P3_DIAG": "0",
    "RGDS_P2R_AUDIO_FIRST": "1",
    "RGDS_P2R_BUDGET": "0",
    "RGDS_P2R_PRIME_MS": "32",
    "RGDS_P2R_COMPOSE_CLEAR": "0",
    "RGDS_P2R_KEEP_UPPER_DEPTH": "0",
    "RGDS_P2R_RAW_REGISTERS": "0",
    "RGDS_P2_GPU_PROBE": "exact",
}


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def read_text(path):
    try:
        return Path(path).read_text(errors="replace").strip()
    except OSError:
        return ""


def tokens(line):
    return {m.group(1): m.group(2)
            for m in re.finditer(r"([A-Za-z0-9_]+)=([^\s]+)", line)}


def as_int(value, default=None):
    try:
        return int(str(value), 0)
    except (TypeError, ValueError):
        return default


def as_float(value, default=None):
    try:
        return float(str(value))
    except (TypeError, ValueError):
        return default


def read_temperatures():
    values = {}
    for zone in sorted(Path("/sys/class/thermal").glob("thermal_zone*")):
        name = read_text(zone / "type")
        raw = read_text(zone / "temp")
        if name and raw:
            try:
                values[name] = round(int(raw) / 1000.0, 2)
            except ValueError:
                pass
    return values


def device_snapshot():
    return {
        "captured_utc": datetime.now(timezone.utc).isoformat(),
        "uname": read_text("/proc/sys/kernel/osrelease"),
        "board": read_text("/etc/banana/board"),
        "banana_version": read_text("/etc/banana/version"),
        "elf_sha256": sha256(ELF),
        "recipe_sha256": sha256(RECIPE),
        "rom_sha256": sha256(ROM),
        "payload_sha256": sha256(PAYLOAD),
        "temperatures_c": read_temperatures(),
        "gpu_governor": read_text(GPU_DEV / "governor"),
    }


def write_options(resolution_index, fps_index):
    options = (
        f"resolution={resolution_index}\n"
        f"fps={fps_index}\n"
        "dithering=1\n"
        "fast_text=0\n"
        "skip_cutscenes=1\n"
        "overlay=1\n"
        "overlay_mode=2\n"
        "filter_mode=0\n"
        "filter_intensity=2\n"
        "autosave=0\n"
        "autosave_on_exit=0\n"
    )
    path = DATA / "config" / "options.txt"
    tmp = path.with_suffix(".tmp")
    tmp.write_text(options)
    os.replace(tmp, path)


def make_env(map_key, route_path, warmup, measure, desktop_offscreen):
    env = os.environ.copy()
    for key in ("SDL_VIDEODRIVER", "SDL_AUDIODRIVER", "EGL_PLATFORM",
                "SDL_BANANA_PANELS", "SDL_BANANA_READBACK", "SDL_BANANA_TOP"):
        env.pop(key, None)
    env.setdefault("HOME", "/data/home")
    env.setdefault("XDG_DATA_HOME", "/data/home/.local/share")
    env.setdefault("XDG_CONFIG_HOME", "/data/home/.config")
    env.setdefault("XDG_RUNTIME_DIR", "/run")
    env.update(PROFILE_ENV)
    env.update({
        "RGDS_BENCH_MAP": map_key,
        "RGDS_DESKTOP_INPUT": str(route_path),
        "RGDS_BENCH_WARMUP": str(warmup),
        "RGDS_BENCH_MEASURE": str(measure),
    })
    if map_key in MAP_ENTRANCES:
        env["RGDS_BENCH_ENTRANCE"] = MAP_ENTRANCES[map_key]
    if desktop_offscreen:
        env.update({
            "SDL_VIDEODRIVER": "offscreen",
            "SDL_AUDIODRIVER": "dummy",
            "EGL_PLATFORM": "surfaceless",
        })
        env.pop("SDL_BANANA_PANELS", None)
    return env


def parse_pass_log(log_path, preset, map_entry, warmup, measure, rc, timed_out):
    name, resolution_index, fps_index, width, height, target_hz = preset
    folder, map_key, scene_label, scene_hex, route_name = map_entry
    total = warmup + measure
    text = log_path.read_text(errors="replace")
    lines = text.splitlines()
    config = None
    checks = []
    measure_start = None
    measure_end = None
    windows = []
    phases = []
    frames = []
    modes = []
    processes = []
    current_end = None
    scripted_loaded = None
    for line in lines:
        if line.startswith("[bench] CONFIG "):
            config = tokens(line)
        elif line.startswith("[bench] CHECK "):
            d = tokens(line)
            pos = d.get("pos", "").split(",")
            try:
                scene_value = int(d.get("scene", ""), 16)
            except ValueError:
                scene_value = -1
            checks.append({
                "tick": as_int(d.get("tick")),
                "scene": scene_value,
                "room": as_int(d.get("room"), -1),
                "pos": [as_float(v, 0.0) for v in pos] if len(pos) == 3 else [0.0, 0.0, 0.0],
                "yaw": as_int(d.get("yaw"), 0),
            })
        elif line.startswith("[bench] MEASURE_START "):
            measure_start = as_int(tokens(line).get("tick"))
        elif line.startswith("[bench] MEASURE_END "):
            d = tokens(line)
            measure_end = {"tick": as_int(d.get("tick")), "seconds": as_float(d.get("seconds"), 0.0)}
        elif line.startswith("[bench] loaded "):
            scripted_loaded = line
        elif line.startswith("[p2-window]"):
            d = tokens(line)
            current_end = as_int(d.get("end_tick"))
            windows.append({
                "start_tick": as_int(d.get("start_tick")),
                "end_tick": current_end,
                "elapsed_ns": as_int(d.get("elapsed_ns"), 0),
                "completed_draws": as_int(d.get("completed_draws"), 0),
                "swaps": as_int(d.get("swaps"), 0),
                "record_ns": as_int(d.get("record_ns"), 0),
                "draw_ns": as_int(d.get("draw_ns"), 0),
                "wait_ns": as_int(d.get("wait_ns"), 0),
                "swap_ns": as_int(d.get("swap_ns"), 0),
            })
        elif line.startswith("[native-phase]"):
            d = tokens(line)
            phases.append({
                "end_tick": current_end,
                "host_logic_hz": as_float(d.get("host_logic_hz")),
                "host_swap_hz": as_float(d.get("host_swap_hz")),
                "p95_ms": as_float(d.get("host_swap_completion_p95_ms")),
                "p99_ms": as_float(d.get("p99_ms")),
                "draw_deadline_misses": as_int(d.get("draw_deadline_misses"), 0),
                "overrun_updates": as_int(d.get("overrun_updates"), 0),
            })
        elif line.startswith("[native-frame]"):
            d = tokens(line)
            frames.append({
                "end_tick": current_end,
                "logic": as_int(d.get("logic")),
                "canonical": as_int(d.get("canonical")),
                "swaps": as_int(d.get("swaps")),
                "dropped": as_int(d.get("dropped")),
                "missed_slots": as_int(d.get("missed_slots")),
                "rejected": as_int(d.get("rejected")),
                "late": as_int(d.get("late")),
                "p95_ms": as_float(d.get("host_draw_interval_p95_ms")),
                "p99_ms": as_float(d.get("p99_ms")),
                "target": as_int(d.get("target")),
            })
        elif line.startswith("[p2r-mode]"):
            d = tokens(line)
            modes.append({
                "tick": as_int(d.get("tick")),
                "resolution": d.get("resolution"),
                "preset": as_int(d.get("preset")),
                "target": as_int(d.get("target")),
            })
        elif line.startswith("[boot] process exit status="):
            processes.append(as_int(line.rsplit("=", 1)[1]))
        elif "Input/output error" in line or "MESA: error:" in line:
            pass

    measured_windows = [w for w in windows
                        if w["start_tick"] is not None and w["end_tick"] is not None
                        and w["start_tick"] >= warmup and w["end_tick"] <= total]
    measured_phases = [p for p in phases if p["end_tick"] is not None
                       and p["end_tick"] > warmup and p["end_tick"] <= total]
    measured_frames = [f for f in frames if f["end_tick"] is not None
                       and f["end_tick"] > warmup and f["end_tick"] <= total]
    total_elapsed_ns = sum(w["elapsed_ns"] for w in measured_windows)
    total_swaps = sum(w["swaps"] for w in measured_windows)
    total_draws = sum(w["completed_draws"] for w in measured_windows)
    window_logic_hz = (measure / (total_elapsed_ns / 1e9)) if total_elapsed_ns else None
    window_swap_hz = (total_swaps / (total_elapsed_ns / 1e9)) if total_elapsed_ns else None
    window_draw_hz = (total_draws / (total_elapsed_ns / 1e9)) if total_elapsed_ns else None
    seconds = measure_end["seconds"] if measure_end else None
    logic_hz = (measure / seconds) if seconds and seconds > 0 else window_logic_hz

    deltas = {}
    frame_at_warm = next((f for f in frames if f["end_tick"] == warmup), None)
    last_frame = measured_frames[-1] if measured_frames else (frames[-1] if frames else None)
    if frame_at_warm and last_frame:
        for key in ("dropped", "missed_slots", "rejected", "late"):
            if frame_at_warm.get(key) is not None and last_frame.get(key) is not None:
                deltas[key] = last_frame[key] - frame_at_warm[key]
    avg = lambda seq: (sum(seq) / len(seq)) if seq else None
    p95_values = [p["p95_ms"] for p in measured_phases if p["p95_ms"] is not None]
    p99_values = [p["p99_ms"] for p in measured_phases if p["p99_ms"] is not None]
    frame_p95 = [f["p95_ms"] for f in measured_frames if f["p95_ms"] is not None]
    frame_p99 = [f["p99_ms"] for f in measured_frames if f["p99_ms"] is not None]
    expected_scene = int(scene_hex, 16)
    notes = []
    if timed_out:
        notes.append("timeout")
    if rc != 0:
        notes.append("nonzero-exit")
    if not (measure_start == warmup and measure_end and measure_end["tick"] == total):
        notes.append("missing-bench-window")
    if len(measured_windows) < max(1, measure // 100):
        notes.append(f"windows={len(measured_windows)}")
    if config and as_int(config.get("warmup")) != warmup:
        notes.append("warmup-mismatch")
    if config and as_int(config.get("measure")) != measure:
        notes.append("measure-mismatch")
    if config and config.get("map") != map_key:
        notes.append("map-mismatch")
    if not scripted_loaded:
        notes.append("route-not-loaded")
    mode_ok = any(m["resolution"] == f"{width}x{height}" and m["target"] == target_hz
                  for m in modes)
    if not mode_ok:
        notes.append("mode-mismatch")
    if not checks:
        notes.append("no-checkpoints")
    else:
        if any(c["scene"] != expected_scene for c in checks):
            notes.append("scene-changed")
        start_pos = checks[0]["pos"]
        moved = max(((c["pos"][0] - start_pos[0]) ** 2 +
                     (c["pos"][1] - start_pos[1]) ** 2 +
                     (c["pos"][2] - start_pos[2]) ** 2) ** 0.5 for c in checks)
        if moved < 20.0:
            notes.append(f"low-movement={moved:.1f}")
    if processes and processes[-1] != 0:
        notes.append("exit-status-line")
    status = "PASS" if not notes else "FAIL"

    return {
        "preset": name,
        "map": folder,
        "map_key": map_key,
        "bench_entrance": MAP_ENTRANCES.get(map_key),
        "scene_label": scene_label,
        "scene_expected_hex": scene_hex,
        "resolution_index": resolution_index,
        "fps_index": fps_index,
        "resolution": f"{width}x{height}",
        "target_hz": target_hz,
        "warmup_updates": warmup,
        "measure_updates": measure,
        "process_rc": rc,
        "timed_out": timed_out,
        "status": status,
        "notes": notes,
        "measure_seconds": seconds,
        "logic_hz": logic_hz,
        "window_logic_hz": window_logic_hz,
        "host_swap_hz": window_swap_hz,
        "host_draw_hz": window_draw_hz,
        "measured_windows": len(measured_windows),
        "completed_draws": total_draws,
        "swaps": total_swaps,
        "dropped_delta": deltas.get("dropped"),
        "missed_slots_delta": deltas.get("missed_slots"),
        "rejected_delta": deltas.get("rejected"),
        "late_delta": deltas.get("late"),
        "phase_avg_p95_ms": avg(p95_values),
        "phase_avg_p99_ms": avg(p99_values),
        "frame_avg_p95_ms": avg(frame_p95),
        "frame_avg_p99_ms": avg(frame_p99),
        "checkpoints": checks,
        "modes": modes,
        "config": config,
        "windows": measured_windows,
        "phases": measured_phases,
        "frames": measured_frames,
    }


def write_protocol(outdir, snapshot, args):
    lines = [
        "OOT-RGDS Phase 3 on-device benchmark suite",
        f"started_utc={snapshot['started_utc']}",
        f"profile=optimized (P2 defaults; exact GPU probe; shader_exact=0 texture_const=0 kms=0)",
        f"matrix=3 maps x 6 presets = 18 passes",
        "maps=kakariko(spot01), zoras-domain(spot07), hyrule-field(spot00)",
        "presets=320x240/60, 480x360/60, 640x480/30, 640x480/60, 1024x768/20, 1024x768/60",
        f"warmup_updates={args.warmup} measure_updates={args.measure} logic_hz=20",
        "options=dithering=1 overlay=on filter=0 gpu_governor=simple_ondemand panels=2 (physical mode)",
        "boot=DDR-free? in-memory Sram_InitDebugSave direct scene boot; benchmark writes no canonical SRAM",
        "input=existing tick-exact RGDS_DESKTOP_INPUT replay route (historical route files)",
        f"desktop_offscreen={args.desktop_offscreen}",
        f"elf_sha256={snapshot['elf_sha256']}",
        f"recipe_sha256={snapshot['recipe_sha256']}",
        f"rom_sha256={snapshot['rom_sha256']}",
        f"payload_sha256={snapshot['payload_sha256']}",
        "note=This is a new Phase 3 benchmark harness, not the lost p21 binary and not an identical A/B against historical p21 markers.",
        "note=Host logic/swap/draw rates come from runtime counters. They do not certify physical panel flips or panel FPS unless measured separately.",
        "",
    ]
    (outdir / "protocol.txt").write_text("\n".join(lines))


def zip_outputs(outdir, zip_path):
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for path in sorted(outdir.rglob("*")):
            if path.is_file():
                zf.write(path, path.relative_to(outdir).as_posix())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--maps", default="", help="comma-separated subset (default all 3)")
    parser.add_argument("--presets", default="", help="comma-separated subset (default all 6)")
    parser.add_argument("--warmup", type=int, default=200)
    parser.add_argument("--measure", type=int, default=400)
    parser.add_argument("--timeout", type=float, default=240.0)
    parser.add_argument("--cooldown", type=float, default=1.0)
    parser.add_argument("--desktop-offscreen", action="store_true",
                        help="development validation only: --desktop SDL offscreen, no physical panels")
    parser.add_argument("--output-dir", type=Path, default=None)
    parser.add_argument("--tag", default="phase3")
    args = parser.parse_args()
    if args.warmup < 1 or args.measure < 1 or args.measure % 100 != 0:
        parser.error("--measure must be a positive multiple of 100; --warmup must be positive")

    maps = MAPS
    if args.maps:
        wanted = set(args.maps.split(","))
        maps = [m for m in MAPS if m[0] in wanted or m[1] in wanted]
        if not maps:
            parser.error("unknown --maps subset")
    presets = PRESETS
    if args.presets:
        wanted = set(args.presets.split(","))
        presets = [p for p in PRESETS if p[0] in wanted]
        if not presets:
            parser.error("unknown --presets subset")

    for required in (ELF, RECIPE, ROM, PAYLOAD):
        if not required.is_file():
            sys.exit(f"missing benchmark input: {required}")
    for _, _, _, _, route_name in maps:
        if not (ROUTE_DIR / route_name).is_file():
            sys.exit(f"missing route: {ROUTE_DIR / route_name}")

    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    outdir = args.output_dir or (RESULTS_ROOT / f"run-{stamp}")
    if outdir.exists():
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True)
    RESULTS_ROOT.mkdir(parents=True, exist_ok=True)
    os.makedirs(DATA / "config", exist_ok=True)
    os.makedirs(DATA / "saves", exist_ok=True)
    os.makedirs(DATA / "logs", exist_ok=True)
    original_options = (DATA / "config" / "options.txt").read_bytes() if (DATA / "config" / "options.txt").is_file() else None
    snapshot = device_snapshot()
    snapshot["started_utc"] = datetime.now(timezone.utc).isoformat()
    snapshot["mode"] = "desktop-offscreen-validation" if args.desktop_offscreen else "physical-handheld"
    snapshot["warmup"] = args.warmup
    snapshot["measure"] = args.measure
    write_protocol(outdir, snapshot, args)

    gpu_original = None
    restored_governor = False
    try:
        if not args.desktop_offscreen and GPU_DEV.exists():
            gov = GPU_DEV / "governor"
            if gov.is_file():
                try:
                    current = read_text(gov)
                    avail = read_text(GPU_DEV / "available_governors").split()
                    if current != "simple_ondemand" and "simple_ondemand" in avail:
                        gpu_original = current
                        gov.write_text("simple_ondemand\n")
                except OSError as exc:
                    print(f"[bench-suite] GPU governor change skipped: {exc}", flush=True)

        passes = []
        total_passes = len(presets) * len(maps)
        index = 0
        for preset in presets:
            pname, res_idx, fps_idx, width, height, target = preset
            for map_entry in maps:
                folder, map_key, scene_label, scene_hex, route_name = map_entry
                index += 1
                pass_dir = outdir / pname / folder
                pass_dir.mkdir(parents=True, exist_ok=True)
                write_options(res_idx, fps_idx)
                route_path = ROUTE_DIR / route_name
                shutil.copyfile(route_path, pass_dir / "route.txt")
                shutil.copyfile(DATA / "config" / "options.txt", pass_dir / "options.txt")
                log_path = pass_dir / "launch.log"
                env = make_env(map_key, route_path, args.warmup, args.measure, args.desktop_offscreen)
                command = [str(ELF)]
                if args.desktop_offscreen:
                    command.append("--desktop")
                command += ["--rom", str(ROM), "--data-dir", str(DATA)]
                temp_before = read_temperatures()
                started = time.monotonic()
                timed_out = False
                rc = -1
                with open(log_path, "wb") as logf:
                    proc = subprocess.Popen(command, cwd=str(DATA), env=env,
                                            stdout=logf, stderr=subprocess.STDOUT,
                                            start_new_session=True)
                    try:
                        rc = proc.wait(timeout=args.timeout)
                    except subprocess.TimeoutExpired:
                        timed_out = True
                        try:
                            os.killpg(proc.pid, signal.SIGTERM)
                        except ProcessLookupError:
                            pass
                        try:
                            rc = proc.wait(timeout=10)
                        except subprocess.TimeoutExpired:
                            try:
                                os.killpg(proc.pid, signal.SIGKILL)
                            except ProcessLookupError:
                                pass
                            rc = proc.wait()
                elapsed = time.monotonic() - started
                result = parse_pass_log(log_path, preset, map_entry,
                                        args.warmup, args.measure, rc, timed_out)
                temp_after = read_temperatures()
                result["wall_seconds"] = round(elapsed, 3)
                result["temp_before_c"] = temp_before
                result["temp_after_c"] = temp_after
                passes.append(result)
                logic = result["logic_hz"]
                swaps = result["host_swap_hz"]
                msg = (f"[bench-suite] {index}/{total_passes} {pname} {folder} "
                       f"rc={rc} status={result['status']} wall={elapsed:.1f}s "
                       f"logic={logic:.2f}Hz swaps={swaps if swaps is None else round(swaps, 2)}")
                if result["notes"]:
                    msg += " notes=" + ",".join(result["notes"])
                print(msg, flush=True)
                (outdir / "progress.log").write_text("", encoding="utf-8")
                with open(outdir / "progress.log", "a", encoding="utf-8") as pf:
                    for p in passes:
                        pf.write(f"{p['preset']}\t{p['map']}\t{p['status']}\t"
                                 f"{p['logic_hz'] if p['logic_hz'] is None else round(p['logic_hz'], 3)}\t"
                                 f"{p['host_swap_hz'] if p['host_swap_hz'] is None else round(p['host_swap_hz'], 3)}\n")
                if args.cooldown > 0:
                    time.sleep(args.cooldown)

        ended = datetime.now(timezone.utc).isoformat()
        summary = {
            "format": "oot-rgds-phase3-bench-v1",
            "started_utc": snapshot["started_utc"],
            "ended_utc": ended,
            "mode": snapshot["mode"],
            "profile": "optimized",
            "matrix": {
                "maps": [m[0] for m in maps],
                "presets": [p[0] for p in presets],
                "passes": len(passes),
            },
            "warmup_updates": args.warmup,
            "measure_updates": args.measure,
            "device": snapshot,
            "gpu_governor_original": gpu_original,
            "passes": passes,
            "passed": sum(1 for p in passes if p["status"] == "PASS"),
            "failed": sum(1 for p in passes if p["status"] != "PASS"),
            "limitations": [
                "Host-side logic/swap/draw rates are not measured physical panel flips or panel FPS.",
                "New Phase 3 benchmark harness; not the lost p21 binary and not a strict route-matched A/B against p21 logs.",
                "No public release/fidelity claim; private ROM/save/log artifacts remain private.",
            ],
        }
        (outdir / "summary.json").write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n")
        tsv = outdir / "summary.tsv"
        with open(tsv, "w", newline="", encoding="utf-8") as f:
            writer = csv.writer(f, delimiter="\t")
            writer.writerow([
                "preset", "map", "status", "resolution", "target_hz", "measure_seconds",
                "logic_hz", "window_logic_hz", "host_swap_hz", "host_draw_hz",
                "dropped_delta", "missed_slots_delta", "rejected_delta", "late_delta",
                "phase_avg_p95_ms", "phase_avg_p99_ms", "windows", "wall_seconds", "notes",
            ])
            for p in passes:
                writer.writerow([
                    p["preset"], p["map"], p["status"], p["resolution"], p["target_hz"],
                    p["measure_seconds"], p["logic_hz"], p["window_logic_hz"],
                    p["host_swap_hz"], p["host_draw_hz"], p["dropped_delta"],
                    p["missed_slots_delta"], p["rejected_delta"], p["late_delta"],
                    p["phase_avg_p95_ms"], p["phase_avg_p99_ms"], p["measured_windows"],
                    p["wall_seconds"], ",".join(p["notes"]),
                ])
        zip_path = RESULTS_ROOT / f"oot-rgds-bench-{args.tag}-{stamp}.zip"
        zip_outputs(outdir, zip_path)
        latest = RESULTS_ROOT / "latest.txt"
        latest.write_text(f"{zip_path}\nsummary={outdir / 'summary.json'}\n"
                          f"passed={summary['passed']} failed={summary['failed']}\n")
        print(f"[bench-suite] DONE passed={summary['passed']} failed={summary['failed']} zip={zip_path}", flush=True)
    finally:
        if original_options is not None:
            try:
                (DATA / "config" / "options.txt").write_bytes(original_options)
            except OSError:
                pass
        elif (DATA / "config" / "options.txt").exists():
            try:
                (DATA / "config" / "options.txt").unlink()
            except OSError:
                pass
        if gpu_original and GPU_DEV.joinpath("governor").is_file():
            try:
                GPU_DEV.joinpath("governor").write_text(gpu_original + "\n")
                restored_governor = True
            except OSError:
                pass
        if restored_governor:
            print(f"[bench-suite] GPU governor restored to {gpu_original}", flush=True)


if __name__ == "__main__":
    main()
