#!/usr/bin/env python3
"""Synthetic ordinary-log windows, mode transitions and session selection."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("compare_frame_windows",
                                               ROOT / "tools/compare_frame_windows.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


def frame(tick, target, canonical, interpolated, swaps):
    row = dict(logic=tick, target=target, canonical=canonical, interpolated=interpolated,
               swaps=swaps, dropped=0, suppressed=0, missed_slots=0, rejected=0,
               late=0, hidden_canonical=0)
    return "[native-frame] " + " ".join(f"{k}={v}" for k, v in row.items())


def normal_session(seconds=5.0, menu_at=None, target_at_300=60, mode_ticks=None, selected_start=200):
    mode_ticks = mode_ticks or (1, 150, 150)
    out = [
        "[launcher] launch start mode=play",
        f"[p2r-mode] tick={mode_ticks[0]} monotonic_ns=1 resolution=320x240 preset=0 target=60 audio_first=1 budget_admission=1",
        "[p2-window] schema=1 start_tick=0 end_tick=100 elapsed_ns=5000000000 completed_draws=200 swaps=200 record_ns=0 draw_ns=0 wait_ns=0 swap_ns=0",
        "[native-phase] window_logic=100",
        frame(100, 60, 100, 100, 200),
        f"[p2r-mode] tick={mode_ticks[1]} monotonic_ns=2 resolution=640x480 preset=2 target=60 audio_first=1 budget_admission=1",
        "[p2-window] schema=1 start_tick=100 end_tick=200 elapsed_ns=5000000000 completed_draws=200 swaps=200 record_ns=0 draw_ns=0 wait_ns=0 swap_ns=0",
        "[native-phase] window_logic=100",
        frame(200, 60, 200, 200, 400),
        f"[p2r-mode] tick={mode_ticks[2]} monotonic_ns=3 resolution=640x480 preset=2 target=60 audio_first=1 budget_admission=1",
        f"[p2-window] schema=1 start_tick=200 end_tick=300 elapsed_ns={int((seconds if selected_start == 200 else 5.0)*1e9)} completed_draws=200 swaps=300 record_ns=0 draw_ns=0 wait_ns=0 swap_ns=0",
        "[native-phase] window_logic=100",
        frame(300, target_at_300, 300, 300, 700),
        f"[p2-window] schema=1 start_tick=300 end_tick=400 elapsed_ns={int((seconds if selected_start == 300 else 5.0)*1e9)} completed_draws=200 swaps=300 record_ns=0 draw_ns=0 wait_ns=0 swap_ns=0",
        "[native-phase] window_logic=100",
    ]
    if menu_at == 350:
        out.append("[settings-menu] opened")
    out.extend([frame(400, 60, 400, 400, 1000), "[launcher] exit=0"])
    return "\n".join(out) + "\n"


def full_log(second_session):
    return ("[launcher] launch start mode=discarded\n[launcher] exit=1\n" + second_session)


def sidecar(start_tick):
    return {"session_index": 2, "start_tick": start_tick, "scene": "kokiri",
            "route": "fixed route A", "conditions": {"filter": "off", "dithering": "on"}}


class Fixture(unittest.TestCase):
    def run_pair(self, a_start=200, b_start=300, a_seconds=5.0, b_seconds=100/18.2,
                 menu_candidate=False):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            values = []
            for name, start, duration, menu in (
                ("a", a_start, a_seconds, False), ("b", b_start, b_seconds, menu_candidate)):
                log = root/f"{name}.log"
                meta = root/f"{name}.json"
                log.write_text(full_log(normal_session(duration, 350 if menu else None,
                                                       selected_start=start)), encoding="utf-8")
                meta.write_text(json.dumps(sidecar(start)), encoding="utf-8")
                values.append(tool.extract(log, meta))
            return tool.compare(*values)

    def test_ignores_early_windows_and_allows_distinct_ticks_and_18_2_hz(self):
        report = self.run_pair()
        self.assertEqual(report["tick_intervals"], {"baseline": [200, 300], "candidate": [300, 400]})
        self.assertAlmostEqual(report["logic_hz"]["baseline"], 20)
        self.assertAlmostEqual(report["logic_hz"]["candidate"], 18.2, places=1)
        self.assertTrue(report["logic_hz"]["candidate_below_20_hz"])

    def test_below_20_hz_flag_boundary(self):
        below = self.run_pair(b_seconds=100/19.7)
        self.assertAlmostEqual(below["logic_hz"]["candidate"], 19.7, places=1)
        self.assertTrue(below["logic_hz"]["candidate_below_20_hz"])

        at_limit = self.run_pair(b_seconds=5.0)
        self.assertAlmostEqual(at_limit["logic_hz"]["candidate"], 20.0, places=1)
        self.assertFalse(at_limit["logic_hz"]["candidate_below_20_hz"])

    def test_rejects_selected_window_crossing_menu(self):
        with self.assertRaises(tool.EvidenceError):
            self.run_pair(b_start=300, menu_candidate=True)

    def test_requires_same_declared_scene_and_route(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            paths = []
            for name, route in (("a", "fixed route A"), ("b", "different route")):
                log, meta = root/f"{name}.log", root/f"{name}.json"
                log.write_text(full_log(normal_session()), encoding="utf-8")
                data = sidecar(200)
                data["route"] = route
                meta.write_text(json.dumps(data), encoding="utf-8")
                paths.append(tool.extract(log, meta))
            with self.assertRaises(tool.EvidenceError):
                tool.compare(*paths)

    def test_rejects_incompatible_snapshot_target(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, meta = root/"run.log", root/"run.json"
            log.write_text(full_log(normal_session(target_at_300=30)), encoding="utf-8")
            meta.write_text(json.dumps(sidecar(200)), encoding="utf-8")
            with self.assertRaises(tool.EvidenceError):
                tool.extract(log, meta)

    def test_rejects_mode_tick_regression_but_allows_equal_tick(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, meta = root/"run.log", root/"run.json"
            meta.write_text(json.dumps(sidecar(200)), encoding="utf-8")
            log.write_text(full_log(normal_session(mode_ticks=(1, 150, 150))), encoding="utf-8")
            tool.extract(log, meta)
            log.write_text(full_log(normal_session(mode_ticks=(1, 150, 120))), encoding="utf-8")
            with self.assertRaises(tool.EvidenceError):
                tool.extract(log, meta)

    def test_rejects_incomplete_session_and_bad_index(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, meta = root/"run.log", root/"run.json"
            log.write_text("[launcher] launch start mode=old\n[launcher] exit=0\n"
                           "[launcher] launch start mode=play\n", encoding="utf-8")
            meta.write_text(json.dumps(sidecar(200)), encoding="utf-8")
            with self.assertRaises(tool.EvidenceError):
                tool.extract(log, meta)
            log.write_text(full_log(normal_session()), encoding="utf-8")
            meta.write_text(json.dumps(dict(sidecar(200), session_index=3)), encoding="utf-8")
            with self.assertRaises(tool.EvidenceError):
                tool.extract(log, meta)


if __name__ == "__main__":
    unittest.main()
