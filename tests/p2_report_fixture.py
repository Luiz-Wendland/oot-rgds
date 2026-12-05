#!/usr/bin/env python3
"""Independent synthetic negatives and immutable physical archive gates."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import p2_report as p

BASE_SHA="5226d386e09e742a9b87556f46f921dda20780bb13c505b6f4a3cad257c3c1be"
PILOT_SHA="040699e192ed9d3a79f04b3e64f9aff230240734f46ab31319f7736266b500fd"

def gpu_line(t,f,tiler,second=None,client="7"):
    cs={client:dict(zip(p.ENGINE,(f,tiler)))}
    if second is not None:
        cs["8"]=dict(zip(p.ENGINE,second))
    return json.dumps({"seconds_from_first_sample":t,"clients":cs})

def frame(tick,canonical,interpolated,swaps,hidden=0):
    c=dict.fromkeys(p.COUNTERS,0)
    c.update(logic=tick,canonical=canonical,interpolated=interpolated,swaps=swaps,hidden_canonical=hidden)
    c["target"]=60
    return "[native-frame] "+" ".join(f"{k}={v}" for k,v in c.items())

def phase(n,record=7,draw=4,swap=1,gles=20):
    c=dict.fromkeys(p.PHASE_COUNTS,0)
    c.update(window_logic=n,record_ms=record,draw_ms=draw,swap_ms=swap,wait_ms_per_update=2,
             host_swap_completion_p95_ms=17,p99_ms=19,overrun_ms=0,gles_draws=gles)
    return "[native-phase] "+" ".join(f"{k}={v}" for k,v in c.items())

def launch(new=False):
    lines=["[p21] GOVERNOR simple_ondemand","[native-build] native=abc donor=def",
           "[platform] stacked drawable 320x480 renderer=Mali-G52 r1 (Panfrost)",
           "[p21] CONFIG resolution=640x480 target=60 overlay=1 filter=0 dithering=1",
           phase(100,record=999),frame(100,100,200,300),
           "[p21] CHECK tick=100 scene=58 room=0 pos=1,2,3 yaw=0",
           "[p21] MEASURE_START tick=100",
           "[p21] SENSOR tick=150 profiling=1 cpu_game_pct=152.000 cpu_system_pct=40 cpu_mhz=1992 gpu_mhz=800 cpu_c=55 gpu_c=56 fragment_pct=-1 tiler_pct=-1"]
    for start,end,draw,swap,seconds in ((100,200,300,300,5),(200,300,200,200,10)):
        if new:
            lines.append(f"[p2-window] schema=1 start_tick={start} end_tick={end} elapsed_ns={seconds*p.NS} completed_draws={draw} swaps={swap} record_ns=700000000 draw_ns={draw*4000000} wait_ns=200000000 swap_ns={swap*1000000}")
            w=dict(end_tick=end,geometry_draws=20,triangles=40,canonical_draws=5,upper_draws=15,preview_draws=0,
                   canonical_triangles=10,upper_triangles=30,preview_triangles=0,
                   donor_tex_images=2,donor_tex_subimages=3,donor_tex_uploads=5,donor_tex_renames=1)
            m=dict(end_tick=end,opaque_draws=4,cutout_draws=4,blend_draws=4,decal_draws=4,keep_draws=4,
                   opaque_triangles=8,cutout_triangles=8,blend_triangles=8,decal_triangles=8,keep_triangles=8,
                   dual_sampler_draws=3,fog_draws=5,discard_draws=8)
            lines.append("[p2-work] "+" ".join(f"{k}={v}" for k,v in w.items()))
            lines.append("[p2-material] "+" ".join(f"{k}={v}" for k,v in m.items()))
        lines.extend([phase(100,draw=4 if new or end==200 else 8),
                      frame(end,end,400 if end==200 else 500,600 if end==200 else 800),
                      f"[p21] CHECK tick={end} scene=58 room=0 pos=1,2,3 yaw=0"])
    lines.append("[p21] MEASURE_END tick=300 seconds=15.0")
    return "\n".join(lines)+"\n"

class TestReport(unittest.TestCase):
    def test_weighting_and_warmup(self):
        r=p.read_launch(launch())
        self.assertEqual(r["counters"]["logic"],200)
        self.assertEqual(r["counters"]["swaps"],500)
        self.assertAlmostEqual(r["host_logic_hz"],200/15)
        self.assertAlmostEqual(r["host_timing"]["record_ms_per_update"],7)
        self.assertAlmostEqual(r["host_timing"]["draw_ms_per_completed_pose"],5.6)
        self.assertEqual(r["sensors"]["cpu_game_pct"]["median"],152)
        self.assertIsNone(r["sensors"]["fragment_pct"]["median"])
        self.assertEqual(r["phase_totals"]["gles_draws"],40)
        self.assertEqual(r["rolling_swap_p95_ms"],17)
    def test_legacy_target_control(self):
        raw=launch().replace("[p21] MEASURE_START tick=100",
            "[native-frame] presentation_target=60 logic_target=20\n[p21] MEASURE_START tick=100")
        self.assertEqual(p.read_launch(raw)["counters"]["logic"],200)
        for bad in ("presentation_target=30 logic_target=20",
                    "presentation_target=60 logic_target=30",
                    "presentation_target=60", "presentation_target=60 logic_target=20 extra=1"):
            with self.subTest(bad=bad),self.assertRaises(p.EvidenceError):
                p.read_launch(raw.replace("presentation_target=60 logic_target=20",bad))
    def test_auxiliary_and_separate_sensors(self):
        s=launch()
        for i,frame_tick in enumerate((100,200,300)):
            prefix=(
                f"[perf-overlay] enabled=1 samples={100+i*10} sample_cpu_ms_total={100+i*5} sample_wall_ms_total={200+i*10} sample_wall_peak_ms=2 uploads={100+i} draws={300+i*200}\n"
                f"[native-panel-phase] updates=100 hud_redraws={i} uploads={i} cpu_ms=0.050 upload_ms_per_update=0.010\n"
                f"[native-audio-phase] window_pumps={10+i*10} pump_avg_ms={i+1} pump_max_ms={i+3} pump_gap_max_ms={i+15} sdl_queue_frames=320 sdl_queue_ms=10 device_buffer_frames=512 started=1 submitted_frames_total={10000+i*1000} rejected_frames_total=0 rejected_submissions_total=0 empty_queue_observations_total={4+i} resyncs_total=0\n")
            s=s.replace(f"[native-frame] logic={frame_tick}",prefix+f"[native-frame] logic={frame_tick}")
        s=s.replace("[p21] SENSOR tick=150", "[p2-sensor] schema=1 tick=140 sample_ns=10 profiling=1 cpu_game_pct=80 rss_mib=256\n[p21] SENSOR tick=150")
        r=p.read_launch(s);a=r["auxiliary"]
        self.assertEqual(a["panel"]["uploads"],3)
        self.assertEqual(a["panel"]["cpu_ms_per_panel_update"],0.05)
        self.assertEqual(a["audio"]["cumulative_counter_deltas"]["empty_queue_observations_total"],2)
        self.assertAlmostEqual(a["audio"]["pump_mean_ms"],2.6)
        self.assertEqual(a["overlay_overhead"]["samples"],20)
        self.assertEqual(a["overlay_overhead"]["sample_cpu_ms"],10)
        self.assertEqual(r["sensors"]["cpu_game_pct"]["median"],152)
        self.assertIsNone(r["sensors"]["rss_mib"]["median"])
        self.assertEqual(r["sensor_series"]["p2-sensor"]["metrics"]["rss_mib"]["median"],256)
        self.assertEqual(r["work_per_logic_update"]["gles_draws"],0.2)
        self.assertIsNone(p.read_launch(launch())["auxiliary"]["audio"])
        with self.assertRaises(p.EvidenceError):
            p.read_launch(s.replace("submitted_frames_total=12000","submitted_frames_total=1"))
        with self.assertRaises(p.EvidenceError):
            p.read_launch(s.replace("[native-panel-phase] updates=100 hud_redraws=2","[bad-panel] updates=100 hud_redraws=2"))
    def test_overdraw_window_traits(self):
        raw=launch(True)
        for tick in (200,300):
            record=(f"[p2-overdraw] end_tick={tick} dual_sampler_blend_draws=2 coverage_draws=1 depth_write_draws=8 early_depth_candidate_draws=10 "
                    "empty_scissor_draws_elided=3 empty_scissor_triangles_elided=7 const_alpha_draws_elided=1 const_alpha_triangles_elided=1\n")
            raw=raw.replace(f"[native-frame] logic={tick}",record+f"[native-frame] logic={tick}")
        r=p.read_launch(raw)
        self.assertEqual(r["extra_window_totals"]["p2-overdraw"]["empty_scissor_draws_elided"],6)
        self.assertEqual(r["work_per_logic_update"]["p2-overdraw.const_alpha_triangles_elided"],0.01)
        for bad in (raw.replace("early_depth_candidate_draws=10","early_depth_candidate_draws=21"),
                    raw.replace("empty_scissor_triangles_elided=7","empty_scissor_triangles_elided=2"),
                    raw.replace("[p2-overdraw] end_tick=300","[p2-overdraw] end_tick=301"),
                    raw.replace("[p2-overdraw] end_tick=300","[bad-overdraw] end_tick=300")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_texture_window_traits(self):
        raw=launch(True).replace("donor_tex_uploads=5 donor_tex_renames=1",
                                 "donor_tex_uploads=5 donor_tex_renames=3 donor_tex_bytes=128")
        for tick in (200,300):
            record=(f"[p2-texture] end_tick={tick} small_uploads=4 small_bytes=64 npot_uploads=1 npot_bytes=12 "
                    "same_size_renames=2 pool_retained=2 pool_reuses=1 pool_reuse_bytes=4\n")
            raw=raw.replace(f"[native-frame] logic={tick}",record+f"[native-frame] logic={tick}")
        r=p.read_launch(raw)
        self.assertEqual(r["extra_window_totals"]["p2-texture"]["pool_reuses"],2)
        self.assertEqual(r["work_per_logic_update"]["p2-texture.pool_reuse_bytes"],0.04)
        for bad in (raw.replace("pool_reuses=1","pool_reuses=0"),
                    raw.replace("same_size_renames=2","same_size_renames=4"),
                    raw.replace("small_bytes=64","small_bytes=129"),
                    raw.replace("npot_uploads=1","npot_uploads=6"),
                    raw.replace("pool_reuse_bytes=4","pool_reuse_bytes=129"),
                    raw.replace("[p2-texture] end_tick=300","[p2-texture] end_tick=301"),
                    raw.replace("[p2-texture] end_tick=300","[bad-texture] end_tick=300")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_donor_cache_census(self):
        raw=launch(True)
        for tick in (200,300):
            record=(f"[p2-tex-cache] end_tick={tick} hits=7 misses=3 shadow_hits=2 shadow_misses=1 source_bytes=512 shadow_bytes_avoided=64 "
                    "fmt_rgba=3 fmt_yuv=0 fmt_ci=2 fmt_ia=1 fmt_i=4 fmt_other=0 siz4=2 siz8=4 siz16=1 siz32=3 siz_other=0 "
                    "unit0=6 unit1=4 unit_other=0 wrap_repeat_axes=6 wrap_mirror_axes=4 wrap_clamp_axes=10\n")
            raw=raw.replace(f"[native-frame] logic={tick}",record+f"[native-frame] logic={tick}")
        r=p.read_launch(raw)
        self.assertEqual(r["extra_window_totals"]["p2-tex-cache"]["shadow_bytes_avoided"],128)
        for bad in (raw.replace("shadow_hits=2","shadow_hits=8"),
                    raw.replace("shadow_bytes_avoided=64","shadow_bytes_avoided=513"),
                    raw.replace("fmt_ci=2","fmt_ci=3"),raw.replace("wrap_clamp_axes=10","wrap_clamp_axes=9"),
                    raw.replace("[p2-tex-cache] end_tick=300","[p2-tex-cache] end_tick=301"),
                    raw.replace("[p2-tex-cache] end_tick=300","[bad-cache] end_tick=300")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_sampling_and_shader_host(self):
        raw=launch(True).replace("input_batches=0","input_batches=12")
        for tick in (200,300):
            record=(f"[p2-sampling] end_tick={tick} dual_batches=8 generation_batches=5 sampler_batches=3 uv_batches=2 "
                    "dual_triangles=20 generation_triangles=12 sampler_triangles=8 uv_triangles=3\n"
                    f"[p2-shader-host] end_tick={tick} variant_requests=6 variant_hits=4 create_ns=2000 create_timed=2 clock_invalid=0\n")
            raw=raw.replace(f"[native-frame] logic={tick}",record+f"[native-frame] logic={tick}")
        r=p.read_launch(raw)
        self.assertEqual(r["extra_window_totals"]["p2-sampling"]["uv_batches"],4)
        self.assertEqual(r["extra_window_totals"]["p2-shader-host"]["create_ns"],4000)
        for bad in (raw.replace("uv_batches=2","uv_batches=4"),
                    raw.replace("dual_batches=8","dual_batches=13"),
                    raw.replace("uv_triangles=3","uv_triangles=1"),
                    raw.replace("variant_hits=4","variant_hits=7"),
                    raw.replace("create_timed=2","create_timed=0"),
                    raw.replace("[p2-sampling] end_tick=300","[p2-sampling] end_tick=301")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_pose_host_and_audio_schedule(self):
        raw=launch(True)
        for tick,count in ((200,300),(300,200)):
            record=(f"[p2-pose-host] end_tick={tick} composed={count} hidden=0 geometry_ns=100000000 finish_ns=20000000 compose_ns=30000000 timed={count-1} clock_invalid=1\n"
                    f"[p2-audio-schedule] end_tick={tick} pumps=90 expired_opportunities=7 deadline_exits=4\n")
            raw=raw.replace(f"[native-frame] logic={tick}",record+f"[native-frame] logic={tick}")
        result=p.read_launch(raw)
        self.assertEqual(result["extra_window_totals"]["p2-pose-host"]["composed"],500)
        self.assertEqual(result["extra_window_totals"]["p2-audio-schedule"]["expired_opportunities"],14)
        for bad in (raw.replace("composed=300","composed=299"),
                    raw.replace("clock_invalid=1","clock_invalid=2"),
                    raw.replace("geometry_ns=100000000","geometry_ns=2000000000"),
                    raw.replace("deadline_exits=4","deadline_exits=91"),
                    raw.replace("[p2-pose-host] end_tick=300","[p2-pose-host] end_tick=301")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_resilience_windows(self):
        raw=launch(True)
        raw=raw.replace("target=60\n","target=60 policy_skips=0\n")
        for tick in (200,300):
            record=(f"[p2r-runtime] end_tick={tick} boundary_pumps=12 wait_pumps=80 audio_late_peak_ns=10 boundary_ns=20 policy_skips=0 visible_canonical_fallbacks=0 draw_cost_ns=100 swap_cost_ns=200 hidden_cost_ns=0\n"
                    f"[p2r-audio-queue] end_tick={tick} active_samples=80 low_samples=5 empty_samples=1 min_frames=0 max_frames=1600 prime_frames=1536 prime_completions_total=2\n")
            raw=raw.replace(f"[native-frame] logic={tick}",record+f"[native-frame] logic={tick}")
        windows=p.read_launch(raw)["resilience_windows"]
        self.assertEqual(len(windows),2)
        self.assertEqual(windows[0]["p2r-audio-queue"]["prime_frames"],1536)
        self.assertEqual(windows[1]["p2r-runtime"]["swap_cost_ns"],200)
        for bad in (raw.replace("low_samples=5","low_samples=81"),
                    raw.replace("min_frames=0","min_frames=1"),
                    raw.replace("prime_frames=1536","prime_frames=9999"),
                    raw.replace("policy_skips=0 visible","policy_skips=1 visible"),
                    raw.replace("visible_canonical_fallbacks=0","visible_canonical_fallbacks=1"),
                    raw.replace("[p2r-runtime] end_tick=300","[p2r-runtime] end_tick=301")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_expired_drawn_accounting(self):
        # One completed optional draw in the first measured window was
        # not swapped. Work counts and phase timing denominators remain
        # unchanged, and the cumulative counter persists next window.
        raw=launch(True).replace("swaps=600","swaps=599").replace("swaps=800","swaps=799")
        raw=raw.replace("completed_draws=300 swaps=300","completed_draws=300 swaps=299")
        for tick,total,expired in ((100,0,0),(200,1,1),(300,1,0)):
            prefix=(f"[p2r-runtime] end_tick={tick} boundary_pumps=0 wait_pumps=0 audio_late_peak_ns=0 boundary_ns=0 policy_skips=0 visible_canonical_fallbacks=0 expired_drawn_before_wait=0 expired_drawn_after_wait={expired} draw_cost_ns=100 swap_cost_ns=200 hidden_cost_ns=0\n")
            lines=raw.splitlines()
            for i,line in enumerate(lines):
                if line.startswith(f"[native-frame] logic={tick} "):
                    lines[i]=prefix+line+f" policy_skips=0 expired_drawn={total}"
                    break
            raw="\n".join(lines)+"\n"
        report=p.read_launch(raw)
        self.assertEqual(report["host_expired_drawn"],1)
        self.assertEqual(report["counters"]["swaps"],499)
        self.assertAlmostEqual(report["host_visible_draw_hz"],500/15)
        self.assertAlmostEqual(report["host_presented_pose_hz"],499/15)
        self.assertIsNone(p.read_launch(launch(True))["host_expired_drawn"])
        for bad in (raw.replace("expired_drawn_after_wait=1","expired_drawn_after_wait=2"),
                    raw.replace("expired_drawn=1","expired_drawn=0",1),
                    raw.replace("expired_drawn_before_wait=0 ","",1).replace("expired_drawn_before_wait=0 ","",1),
                    raw.replace("swaps=599","swaps=600").replace("completed_draws=300 swaps=299","completed_draws=300 swaps=300")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_presentation_owner_accounting(self):
        # Completed canonical and intermediate not swapped because a
        # menu/suspend owner arrived; one other intermediate suppressed
        # before draw. Old schemas remain independently readable.
        raw=launch(True).replace("swaps=600","swaps=598").replace("swaps=800","swaps=798")
        raw=raw.replace("completed_draws=300 swaps=300","completed_draws=300 swaps=298")
        for tick,total,interrupted in ((100,0,0),(200,2,1),(300,2,0)):
            prefix=(f"[p2r-runtime] end_tick={tick} boundary_pumps=0 wait_pumps=0 audio_late_peak_ns=0 boundary_ns=0 policy_skips=0 visible_canonical_fallbacks=0 expired_drawn_before_wait=0 expired_drawn_after_wait=0 owner_skips={interrupted} owner_interrupted_intermediates={interrupted} owner_interrupted_canonical={interrupted} owner_boundary_ns=100 draw_cost_ns=100 swap_cost_ns=200 hidden_cost_ns=0\n")
            lines=raw.splitlines()
            for i,line in enumerate(lines):
                if line.startswith(f"[native-frame] logic={tick} "):
                    if tick>100:line=line.replace("dropped=0","dropped=1").replace("suppressed=0","suppressed=1")
                    lines[i]=prefix+line+f" policy_skips=0 expired_drawn=0 owner_interrupted_drawn={total}"
                    break
            raw="\n".join(lines)+"\n"
        report=p.read_launch(raw)
        self.assertEqual(report["host_owner_interrupted_drawn"],2)
        self.assertEqual(report["host_expired_drawn"],0)
        self.assertEqual(report["counters"]["swaps"],498)
        self.assertAlmostEqual(report["host_presented_pose_hz"],498/15)
        self.assertIsNone(p.read_launch(launch(True))["host_owner_interrupted_drawn"])
        for bad in (raw.replace("owner_skips=1","owner_skips=2"),
                    raw.replace("owner_interrupted_drawn=2","owner_interrupted_drawn=1",1),
                    raw.replace("owner_interrupted_canonical=1","owner_interrupted_canonical=2"),
                    raw.replace("owner_boundary_ns=100 ","",2),
                    raw.replace("swaps=598","swaps=599").replace("completed_draws=300 swaps=298","completed_draws=300 swaps=299")):
            with self.assertRaises(p.EvidenceError):
                p.read_launch(bad)
    def test_exact(self):
        r=p.read_launch(launch(True))
        self.assertEqual(r["host_timing"]["window_elapsed_s"],15)
        self.assertEqual(r["host_timing"]["draw_ms_per_completed_pose"],4)
        self.assertEqual(r["extra_window_totals"]["p2-work"]["geometry_draws"],40)
    def test_malformed_windows(self):
        for old,new in (("seconds=15.0","seconds=0"),("window_logic=100","window_logic=0"),
                        ("end_tick=300","end_tick=301"),("upper_triangles=30","upper_triangles=31"),
                        ("donor_tex_uploads=5","donor_tex_uploads=6"),("draw_ms=4","draw_ms=nan"),
                        ("swaps=800","swaps=10"),("schema=1","schema=99"),
                        ("[native-phase]","[bad-phase]")):
            with self.subTest(old=old),self.assertRaises(p.EvidenceError):
                # Change the last occurrence (measured), not just warmup.
                s=launch(True);i=s.rfind(old)
                p.read_launch(s[:i]+s[i:].replace(old,new,1))
    def test_gpu_weighted_and_idle(self):
        raw="\n".join((gpu_line(0,0,0,(0,0)),gpu_line(1,800000000,100000000,(0,0)),
                       gpu_line(3,1800000000,300000000,(0,0)),gpu_line(4,1800000000,300000000,(0,0))))
        g=p.gpu_report(raw,4,20)
        self.assertEqual(g["status"],"usable_estimate")
        self.assertAlmostEqual(g["fragment_pct"],45)
        self.assertAlmostEqual(g["fragment_ms_per_update_estimate"],22.5)
        self.assertAlmostEqual(g["tiler_pct"],7.5)
        self.assertIsNone(g["global_gpu_pct"])
    def test_gpu_bad_samples(self):
        cases=[
            [gpu_line(0,0,0,(0,0)),gpu_line(1,500000000,0,(200000000,0))],
            [gpu_line(0,500000000,0),gpu_line(1,10,0)],
            [gpu_line(0,0,0),gpu_line(1,5000000000,0)],
            [gpu_line(0,0,0),"{broken",gpu_line(2,1000000000,0)],
            [gpu_line(0,0,0),gpu_line(1,500000000,0,client="9")],
            [gpu_line(0,0,0),gpu_line(6,500000000,0)],
            ['{"seconds_from_first_sample":0,"clients":{"7":{},"7":{}}}',gpu_line(1,1,1)],
            [gpu_line(0,0,0,(0,0)),gpu_line(1,500000000,0,(0,0)),gpu_line(2,500000000,0,(100000000,0))],
        ]
        for case in cases:
            with self.subTest(case=case):
                r=p.gpu_report("\n".join(case),2,20)
                self.assertIsNone(r["fragment_ms_per_update_estimate"])
                self.assertIsNone(r["global_gpu_pct"])
        partial=p.gpu_report("\n".join([gpu_line(0,0,0),gpu_line(1,500000000,0)]),10,20)
        self.assertEqual(partial["fragment_pct"],50)
        self.assertIsNone(partial["fragment_ms_per_update_estimate"])
    def test_archive_compare(self):
        with tempfile.TemporaryDirectory() as td:
            def make(name,elf,route=b"201 1 0 0 0\n",bad=None):
                log=launch()
                data=p.read_launch(log)
                expected={"seconds":data["seconds"],"logic_hz":data["host_logic_hz"],
                          "host_swaps_hz":data["host_swaps_hz"],"counters":data["counters"],
                          "checkpoints":data["checkpoints"],"host_swap_interval_p95_ms":17,
                          "host_swap_interval_p99_ms":19,"sensor_samples":1,
                          "sensor_medians":{"cpu_game_pct":152,"fragment_pct":None},
                          "panfrost_fdinfo_samples":0}
                summary={"elf":elf,"routes":{"zoras-domain":hashlib.sha256(route).hexdigest()},
                         "gpu_governor":"simple_ondemand","panfrost_profiling":1,
                         "passes":{"640x480-60/zoras-domain":expected}}
                prefix="640x480-60/zoras-domain/"
                files={"summary.json":json.dumps(summary),prefix+"launch.log":log,
                       prefix+"route.txt":route,prefix+"options.txt":"resolution=2\nfps=2\n"}
                if bad=="route":files[prefix+"route.txt"]=b"changed"
                if bad=="traversal":files["../bad"]=b"x"
                if bad=="extra":files["other/launch.log"]=log
                path=Path(td)/name
                with zipfile.ZipFile(path,"w",zipfile.ZIP_DEFLATED) as z:
                    for key,v in files.items():z.writestr(key,v)
                return path
            a=p.load_archive(make("a.zip","a"*64))
            b=p.load_archive(make("b.zip","b"*64))
            c=p.compare(a,b)["rows"][0]
            self.assertEqual(c["status"],"matched_logged_conditions")
            self.assertIsNone(c["differences"]["fragment_ms_per_update_estimate"])
            self.assertEqual(p.compare(a,a)["rows"][0]["status"],"not_comparable")
            different=copy.deepcopy(b);different["passes"][0]["options"]["fps"]="1"
            self.assertEqual(p.compare(a,different)["rows"][0]["status"],"not_comparable")
            duplicate=copy.deepcopy(b);duplicate["passes"]+=duplicate["passes"]
            self.assertEqual(p.compare(a,duplicate)["rows"][0]["status"],"unmatched_or_multiple_runs")
            for bad in ("route","traversal","extra"):
                with self.subTest(bad=bad),self.assertRaises(p.EvidenceError):
                    p.load_archive(make(bad+".zip","b"*64,bad=bad))
            with self.assertRaises(p.EvidenceError):p.load_archive(make("sha.zip","b"*64),"0"*64)

def real_archives(baseline,pilot):
    b=p.load_archive(baseline,BASE_SHA);q=p.load_archive(pilot,PILOT_SHA)
    assert b["pass_count"]==18 and q["pass_count"]==12
    z=next(x for x in b["passes"] if x["preset"]=="640x480-60" and x["scene"]=="zoras-domain")
    assert abs(z["host_swaps_hz"]-39.816)<0.01 and abs(z["host_logic_hz"]-13.294)<0.01
    assert abs(z["gpu"]["fragment_pct"]-94.65)<0.1
    assert abs(z["gpu"]["tiler_pct"]-3.386)<0.1
    assert abs(z["gpu"]["fragment_ms_per_update_estimate"]-71.2)<0.3
    assert z["phase_totals"]["depth_reads"]==z["phase_totals"]["pause_reads"]==z["phase_totals"]["preview_reads"]==0
    assert all(x["counters"]["logic"]==400 and x["gpu"]["global_gpu_pct"] is None for x in b["passes"]+q["passes"])
    assert all(x["auxiliary"]["panel"] is not None and x["auxiliary"]["audio"] is not None and
               x["auxiliary"]["overlay_overhead"] is not None for x in b["passes"]+q["passes"])
    assert all(x["pass_timer_attribution"]=="unvalidated; excluded" for x in q["passes"])
    corrected=[x for x in q["passes"] if x["elf_sha256"]=="d0ebfc122dd6429045c90c086586f8d7bc36fda1d9c27bac48d9071b03e75dbd" and x["scene"]=="zoras-domain"]
    assert len(corrected)==1 and abs(corrected[0]["gpu"]["fragment_pct"]-94.64)<0.1
    assert all(row["status"]!="matched_logged_conditions" for row in p.compare(b,q)["rows"])
    print("PASS: original SHA-256-pinned 18 baseline + 12 pilot passes, checkpoints, counters, raw GPU weighted activity and timer rejection")
    print(f"Zoras 640x480/60: {z['host_swaps_hz']:.3f} host swaps/s, {z['gpu']['fragment_pct']:.3f}% fragment, {z['gpu']['fragment_ms_per_update_estimate']:.3f} ms/update estimate")

if __name__=="__main__":
    a=argparse.ArgumentParser();a.add_argument("--baseline");a.add_argument("--pilot")
    args=a.parse_args()
    result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(TestReport))
    if not result.wasSuccessful():raise SystemExit(1)
    if args.baseline or args.pilot:
        assert args.baseline and args.pilot
        real_archives(args.baseline,args.pilot)
