#!/usr/bin/env python3
"""Exploratory comparison of one ordinary native log window per run.

Input is the normal runtime log, not a P2.1 archive and not a formal benchmark.
The sidecar selects a 1-based [launcher] launch start session and declares the
same scene/route and unlogged conditions for both captures:

  {"session_index":1,"start_tick":200,"scene":"kokiri","route":"fixed route A",
   "conditions":{"filter":"off","dithering":"on"}}

Usage:
  python3 tools/compare_frame_windows.py a.log a.json b.log b.json

Host swaps are swap requests/completions reported by the runtime, not panel
scanout measurements. Matching declarations do not prove identical gameplay.
"""
import argparse
import json
from pathlib import Path
import re
import sys


class EvidenceError(ValueError):
    pass


def require(ok, message):
    if not ok:
        raise EvidenceError(message)


def fields(line):
    out = {}
    for item in line.split()[1:]:
        if "=" in item:
            key, value = item.split("=", 1)
            require(key not in out, "duplicate field: " + key)
            out[key] = value
    return out


def uint(row, key):
    value = row.get(key, "")
    require(re.fullmatch(r"[0-9]+", value) is not None, "missing/invalid integer: " + key)
    return int(value)


def metadata(path):
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    require(isinstance(data, dict), "metadata must be an object")
    for key in ("session_index", "start_tick", "scene", "route", "conditions"):
        require(key in data, "metadata missing " + key)
    require(type(data["session_index"]) is int and data["session_index"] > 0,
            "session_index must be a positive 1-based integer")
    require(type(data["start_tick"]) is int and data["start_tick"] >= 0,
            "start_tick must be a nonnegative integer")
    require(all(isinstance(data[k], str) and data[k].strip() for k in ("scene", "route")),
            "scene and route must be nonempty strings")
    require(isinstance(data["conditions"], dict) and data["conditions"],
            "conditions must be a nonempty object")
    return data


def sessions(text):
    result, current = [], None
    for line in text.splitlines():
        if line.startswith("[launcher] launch start mode="):
            if current is not None:
                result.append(current)
            current = []
        elif current is not None:
            current.append(line)
            if line.startswith("[launcher] exit="):
                result.append(current)
                current = None
    if current is not None:
        result.append(current)
    return result


def extract(log_path, meta_path):
    meta = metadata(meta_path)
    all_sessions = sessions(Path(log_path).read_text(encoding="utf-8"))
    index = meta["session_index"] - 1
    require(index < len(all_sessions), "selected launcher session not found")
    lines = all_sessions[index]
    require(any(line.startswith("[launcher] exit=") for line in lines),
            "selected launcher session is incomplete")
    modes, rate_changes, frames, windows, menu_lines, phases = [], [], {}, [], [], []
    pending_window = None
    for line_no, line in enumerate(lines):
        if line.startswith("[p2r-mode] "):
            modes.append((line_no, fields(line)))
        elif line.startswith("[settings-menu]"):
            menu_lines.append(line_no)
        elif line.startswith("[native-frame] presentation_target="):
            rate_changes.append(line_no)
        elif line.startswith("[native-phase] "):
            phases.append((line_no, fields(line)))
        elif line.startswith("[p2-window] "):
            require(pending_window is None, "window record without following frame")
            pending_window = (fields(line), line_no)
        elif line.startswith("[native-frame] logic="):
            frame = fields(line)
            tick = uint(frame, "logic")
            require(tick not in frames, "duplicate frame snapshot tick")
            frames[tick] = (frame, line_no)
            if pending_window is not None:
                windows.append((pending_window, frame, line_no))
                pending_window = None
    require(pending_window is None, "trailing p2-window without frame snapshot")
    start_requested = meta["start_tick"]
    selected = [(window, window_line, end_frame, frame_line)
                for (window, window_line), end_frame, frame_line in windows
                if uint(window, "start_tick") == start_requested]
    require(len(selected) == 1, "requested start_tick must identify exactly one window")
    window, window_line, end_frame, frame_line = selected[0]
    start, end = uint(window, "start_tick"), uint(window, "end_tick")
    elapsed = uint(window, "elapsed_ns")
    require(elapsed > 0 and end == start+100, "requested window must have positive duration and end=start+100")
    require(uint(window, "schema") == 1, "unsupported p2-window schema")
    require(uint(end_frame, "logic") == end, "window/frame end tick mismatch")
    require(start in frames and end in frames, "requested window lacks boundary snapshots")
    start_frame, start_line = frames[start]
    end_frame, end_snapshot_line = frames[end]
    relevant_mode_ticks = [uint(row, "tick") for pos, row in modes if pos <= end_snapshot_line]
    require(all(b >= a for a, b in zip(relevant_mode_ticks, relevant_mode_ticks[1:])),
            "p2r-mode tick regressed through selected window")
    require(start_line < window_line < end_snapshot_line, "window is not bracketed by snapshots")
    phase_rows = [row for pos, row in phases if start_line < pos < end_snapshot_line]
    require(len(phase_rows) == 1 and uint(phase_rows[0], "window_logic") == 100,
            "native-phase window_logic mismatch")
    require(uint(start_frame, "target") == 60 and uint(end_frame, "target") == 60,
            "boundary snapshot target is not 60")
    require(uint(window, "swaps") == uint(end_frame, "swaps")-uint(start_frame, "swaps"),
            "window swaps disagree with frame counter delta")
    require(uint(window, "completed_draws") ==
            (uint(end_frame, "canonical")-uint(start_frame, "canonical")+
             uint(end_frame, "interpolated")-uint(start_frame, "interpolated")),
            "window draws disagree with frame counter deltas")
    counter_keys = ("canonical", "interpolated", "swaps", "dropped", "suppressed",
                    "missed_slots", "rejected", "late", "hidden_canonical")
    require(all(uint(end_frame, k) >= uint(start_frame, k) for k in counter_keys),
            "regressing frame counter")
    modes_before = [(pos, m) for pos, m in modes
                    if pos < window_line and uint(m, "tick") <= start]
    require(modes_before, "no preceding p2r-mode record for requested window")
    mode_pos, mode = modes_before[-1]
    require(mode.get("resolution") == "640x480" and uint(mode, "target") == 60,
            "requested window is not in 640x480/60 mode")
    crossing_mode = any(start < uint(m, "tick") <= end or
                        start_line < pos < end_snapshot_line
                        for pos, m in modes if pos != mode_pos)
    require(not crossing_mode, "requested window crosses a p2r-mode change")
    require(not any(start_line < pos < end_snapshot_line for pos in rate_changes),
            "requested window crosses a presentation-target change")
    require(not any(start_line < pos < end_snapshot_line for pos in menu_lines),
            "requested window crosses settings menu ownership")
    return meta, window, start_frame, end_frame, mode, elapsed


def compare(a, b):
    ma, wa, ba, ea, moda, da = a
    mb, wb, bb, eb, modb, db = b
    require((ma["scene"], ma["route"], ma["conditions"]) ==
            (mb["scene"], mb["route"], mb["conditions"]), "scene/route/conditions differ")
    require(uint(wa, "end_tick") == uint(wa, "start_tick")+100 and
            uint(wb, "end_tick") == uint(wb, "start_tick")+100,
            "each selected interval must span 100 ticks")
    require({k: moda.get(k) for k in ("resolution", "target", "preset", "audio_first", "budget_admission")} ==
            {k: modb.get(k) for k in ("resolution", "target", "preset", "audio_first", "budget_admission")},
            "effective p2r-mode settings differ")

    def delta(before, after, key):
        x, y = uint(before, key), uint(after, key)
        require(y >= x, "regressing counter: " + key)
        return y-x

    seconds = (da/1e9, db/1e9)
    counts = {}
    for key in ("logic", "canonical", "interpolated", "swaps", "dropped", "suppressed",
                "missed_slots", "rejected", "late", "hidden_canonical"):
        x, y = delta(ba, ea, key), delta(bb, eb, key)
        counts[key] = {"baseline": x, "candidate": y,
                       "baseline_per_second": x/seconds[0], "candidate_per_second": y/seconds[1],
                       "delta_count": y-x}
    return {
        "classification": "exploratory ordinary-log comparison; not a formal benchmark",
        "preset": "640x480@60",
        "scene_route_declaration": {"scene": ma["scene"], "route": ma["route"],
                                    "conditions": ma["conditions"]},
        "tick_intervals": {
            "baseline": [uint(wa, "start_tick"), uint(wa, "end_tick")],
            "candidate": [uint(wb, "start_tick"), uint(wb, "end_tick")],
        },
        "elapsed_seconds": {"baseline": seconds[0], "candidate": seconds[1]},
        "logic_hz": {"baseline": 100/seconds[0], "candidate": 100/seconds[1],
                     "candidate_below_20_hz": 100/seconds[1] < 19.5},
        "counts_and_rates": counts,
        "host_swaps_note": "swaps are runtime host swap counts, not panel scanout FPS",
        "caveat": "Scene/route are operator declarations; matching logs do not prove identical rendered work.",
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline_log")
    parser.add_argument("baseline_metadata")
    parser.add_argument("candidate_log")
    parser.add_argument("candidate_metadata")
    args = parser.parse_args(argv)
    try:
        print(json.dumps(compare(extract(args.baseline_log, args.baseline_metadata),
                                 extract(args.candidate_log, args.candidate_metadata)),
                         indent=2, sort_keys=True, allow_nan=False))
        return 0
    except (EvidenceError, OSError, ValueError, TypeError, KeyError) as exc:
        print("ordinary-log comparison rejected: " + str(exc), file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
