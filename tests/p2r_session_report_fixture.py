#!/usr/bin/env python3
"""Synthetic negatives plus exact, commit-pinned physical issue #5."""
import argparse
import hashlib
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from p2r_session_report import analyze,EvidenceError

def reject(text):
    try:
        analyze(text.encode())
    except EvidenceError:
        return
    raise AssertionError("invalid session accepted")

def synthetic():
    return ("[native-build] native="+"a"*40+" donor="+"b"*40+"\n"
            "[p2r-mode] tick=1 monotonic_ns=1 resolution=640x480 preset=2 target=60 audio_first=1 budget_admission=1\n"
            "[p2-window] schema=1 start_tick=0 end_tick=100 elapsed_ns=5000000000 completed_draws=300 swaps=299 record_ns=10 draw_ns=20 wait_ns=30 swap_ns=40\n"
            "[p2-audio-schedule] end_tick=100 pumps=300 expired_opportunities=2 deadline_exits=3\n"
            "[native-audio-phase] window_pumps=300 pump_gap_max_ms=181.730 pump_max_ms=4.607 submitted_frames_total=160000 rejected_frames_total=0 empty_queue_observations_total=4\n"
            "[native-frame] logic=100 canonical=100 interpolated=200 swaps=299 target=60 hidden_canonical=0\n"
            "[audio] empty_queue_observations=6 drops=0\n")

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--physical",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    text=synthetic()
    r=analyze(text.encode())
    assert r["windows"][0]["resolution"]=="640x480"
    assert r["windows"][0]["logic_hz"]==20
    assert r["windows"][0]["host_swap_hz"]==59.8
    assert r["empty_unwindowed_tail"]==2
    mixed=text.replace("[p2-window]","[settings-menu] opened\n[settings-menu] applied fast_text=0\n[p2-window]",1)
    m=analyze(mixed.encode())["windows"][0]
    assert m["owner_or_settings_event"] and not m["stable_rate"] and m["resolution"] is None
    for bad in (text.replace("end_tick=100 pumps","end_tick=101 pumps"),
                text.replace("swaps=299 record","swaps=298 record"),
                text.replace("window_pumps=300","window_pumps=299"),
                text.replace("elapsed_ns=5000000000","elapsed_ns=0"),
                text.replace("pump_gap_max_ms=181.730","pump_gap_max_ms=nan"),
                text.replace("empty_queue_observations=6","empty_queue_observations=3"),
                text.replace("resolution=640x480","resolution=123x456"),
                text.replace("tick=1 monotonic","tick=101 monotonic"),
                text+text):
        reject(bad)
    # Exact six-phase fixture, including a 105 ms swap and an
    # invalid shader clock. Old sessions must keep host_stalls null.
    def row(phase,calls,invalid,total,peak,tick,pose,hidden,slot,update,long):
        return (f"[p2r-stall-{phase}] end_tick=100 calls={calls} invalid={invalid} total_ns={total} "
                f"peak_ns={peak} peak_tick={tick} peak_pose={pose} peak_hidden={hidden} "
                f"ge_slot={slot} ge_update={update} ge_long={long}\n")
    spans=(row("record",100,0,10,10,1,0,0,0,0,0)+
           row("draw",300,0,20,20,10,3,0,0,0,0)+
           row("swap",299,0,105000000,105000000,50,2,0,1,1,1)+
           row("audio",300,0,4000000,4000000,50,0,0,0,0,0)+
           row("audio-gap",299,0,181730000,181730000,50,0,0,1,1,1)+
           row("shader",2,1,40000000,40000000,0,0,0,1,0,0))
    measured=text.replace("swap_ns=40","swap_ns=105000000").replace("hidden_canonical=0","hidden_canonical=0 rejected=0")
    measured=measured.replace("[p2-audio-schedule]",spans+"[p2-shader-host] end_tick=100 create_ns=40000000 create_timed=1 clock_invalid=1\n[p2-audio-schedule]",1)
    result=analyze(measured.encode())["windows"][0]["host_stalls"]
    assert result["swap"]["peak_tick"]==50 and result["swap"]["ge_long"]==1
    assert result["shader"]["invalid"]==1 and result["shader"]["peak_tick"]==0
    assert analyze(text.encode())["windows"][0]["host_stalls"] is None
    for bad in (measured.replace("ge_long=1","ge_long=2",1),
                measured.replace("peak_tick=50 peak_pose=2","peak_tick=101 peak_pose=2"),
                measured.replace("calls=299 invalid=0 total_ns=105000000","calls=298 invalid=0 total_ns=105000000"),
                measured.replace("create_timed=1","create_timed=2"),
                measured.replace("swap_ns=105000000","swap_ns=104000000"),
                measured.replace(row("shader",2,1,40000000,40000000,0,0,0,1,0,0),""),
                measured.replace("peak_pose=2 peak_hidden=0","peak_pose=2 peak_hidden=1")):
        reject(bad)
    # Modern ordinary log: one rendered optional expired before swap.
    # Queue observations are sampled only while active, not xruns.
    modern=text.replace("hidden_canonical=0","hidden_canonical=0 dropped=0 suppressed=0 missed_slots=0 rejected=0 policy_skips=0 expired_drawn=1 owner_interrupted_drawn=0")
    rt=("[p2r-runtime] end_tick=100 boundary_pumps=100 wait_pumps=200 policy_skips=0 "
        "visible_canonical_fallbacks=0 expired_drawn_before_wait=1 expired_drawn_after_wait=0 "
        "owner_skips=0 owner_interrupted_intermediates=0 owner_interrupted_canonical=0 owner_boundary_ns=0\n")
    aq=("[p2r-audio-queue] end_tick=100 active_samples=295 low_samples=6 empty_samples=1 "
        "min_frames=0 max_frames=2048 prime_frames=1024 prime_completions_total=2\n")
    modern=modern.replace("[native-frame] logic=",rt+aq+"[native-frame] logic=",1)
    window=analyze(modern.encode())["windows"][0]
    assert window["runtime_partition"]["expired_drawn"]==1
    assert window["runtime_partition"]["host_presented_pose_hz"]==59.8
    assert analyze(text.encode())["windows"][0]["runtime_partition"] is None
    for bad in (modern.replace("expired_drawn=1","expired_drawn=0"),
                modern.replace("expired_drawn_before_wait=1","expired_drawn_before_wait=2"),
                modern.replace("wait_pumps=200","wait_pumps=201"),
                modern.replace("owner_skips=0","owner_skips=1"),
                modern.replace("dropped=0","dropped=1"),
                modern.replace("active_samples=295","active_samples=301"),
                modern.replace("min_frames=0","min_frames=512"),
                modern.replace("prime_frames=1024","prime_frames=999"),
                modern.replace("prime_completions_total=2","prime_completions_total=-1"),
                modern.replace(rt,"")):
        reject(bad)
    raw=a.physical.read_bytes()
    blob=hashlib.sha1(f"blob {len(raw)}\0".encode()+raw).hexdigest()
    assert blob=="9f908e0ee7be231ee1bf4d59909adf4634d7955c",blob
    r=analyze(raw)
    assert r["build"]["native"]=="7db4f8cb006d0eb7915e0d18dbb7ed8a2f6389b1"
    assert r["complete_windows"]==34 and r["last_complete_tick"]==3400
    assert r["empty_in_complete_windows"]==245 and r["empty_session_total"]==251 and r["empty_unwindowed_tail"]==6
    by={w["end_tick"]:w for w in r["windows"]}
    assert by[800]["empty_queue_observations"]==76
    assert by[800]["pump_gap_max_ms"]==181.730 and not by[800]["owner_or_settings_event"]
    assert by[900]["pump_gap_max_ms"]==240.504 and by[900]["owner_or_settings_event"]
    assert all(w["resolution"] is None for w in r["windows"])
    assert sum(by[t]["empty_queue_observations"] for t in (2700,2800,2900))==1
    import json
    a.output.write_text(json.dumps(r,indent=2,sort_keys=True)+"\n")
    print("PASS: exact issue #5 blob, 34 windows, 245+6 empty observations, menu confounds, unknown resolution, strict synthetic negatives")

if __name__=="__main__":
    main()
