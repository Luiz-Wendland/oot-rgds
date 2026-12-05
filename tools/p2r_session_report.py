#!/usr/bin/env python3
"""Descriptive analysis of ordinary P2 launch logs, not a matched replay."""
import argparse
import hashlib
import json
import math
import re
from pathlib import Path

STALL_PHASES=("record","draw","swap","audio","audio-gap","shader")
STALL_TAGS=tuple("[p2r-stall-"+phase+"]" for phase in STALL_PHASES)
SLOT,UPDATE,LONG=16666667,50000000,100000000

class EvidenceError(ValueError):
    pass

def require(ok, message):
    if not ok:
        raise EvidenceError(message)

def fields(line):
    result={}
    for item in line.split()[1:]:
        if "=" not in item:
            continue
        key,value=item.split("=",1)
        require(key not in result, "duplicate field: "+key)
        result[key]=value
    return result

def uint(record,key):
    value=record.get(key,"")
    require(re.fullmatch(r"[0-9]+",value), "missing/invalid integer: "+key)
    return int(value)

def finite(record,key):
    try:
        value=float(record[key])
    except (KeyError,ValueError):
        raise EvidenceError("missing/invalid decimal: "+key) from None
    require(math.isfinite(value) and value>=0,"invalid decimal: "+key)
    return value

def stall_span(row,phase,start,end):
    keys=("calls","invalid","total_ns","peak_ns","peak_tick","peak_pose","peak_hidden","ge_slot","ge_update","ge_long")
    r={key:uint(row,key) for key in keys}
    require(uint(row,"end_tick")==end,"stall window mismatch")
    calls,invalid,total,peak,tick,pose,hidden,slot,update,long=(r[k] for k in keys)
    require(invalid<=calls and long<=update<=slot<=calls-invalid,"stall count partition")
    valid=calls-invalid
    require(peak<=total<=peak*valid and
            total>=slot*SLOT+update*(UPDATE-SLOT)+long*(LONG-UPDATE),"stall duration partition")
    require((peak>=SLOT)==bool(slot) and (peak>=UPDATE)==bool(update) and (peak>=LONG)==bool(long),
            "stall peak inconsistent with thresholds")
    if not valid:
        require(tick==pose==hidden==peak==0,"stall peak without sample")
    elif phase=="shader":
        require(tick==pose==hidden==0,"shader peak has no tick/pose")
    elif phase in ("draw","swap"):
        require(start<tick<=end and pose in (1,2,3) and hidden in (0,1) and
                (not hidden or phase=="draw" and pose==3),"invalid pose stall peak")
    else:
        require((start<tick if phase=="record" else start<=tick) and tick<=end and pose==hidden==0,
                "invalid non-pose stall peak")
    return r

def analyze(raw):
    text=raw.decode("utf-8")
    build=None
    windows=[]
    group={}
    events=[]
    last_mode=None
    last_mode_tick=0
    menu_or_suspend=False
    previous={k:0 for k in ("logic","canonical","interpolated","swaps","hidden_canonical","empty","submitted","rejected")}
    previous_target=None
    previous_draw_rejected=0
    runtime_previous={k:0 for k in ("dropped","suppressed","missed_slots","rejected","policy_skips","expired_drawn","owner_interrupted_drawn")}
    runtime_windows=0
    queue_windows=0
    last_prime_count=0
    stall_windows=0
    total_empty=None
    total_drops=None
    for line_no,line in enumerate(text.splitlines(),1):
        tag=line.split(" ",1)[0]
        if tag=="[native-build]":
            require(build is None,"multiple builds/sessions")
            build=fields(line)
            require(re.fullmatch(r"[0-9a-f]{40}",build.get("native","")),"invalid native commit")
            require(re.fullmatch(r"[0-9a-f]{40}",build.get("donor","")),"invalid donor commit")
        elif tag=="[p2r-mode]":
            mode=fields(line)
            tick=uint(mode,"tick")
            require(tick>previous["logic"] and tick>=last_mode_tick,"mode tick outside report window")
            require(uint(mode,"target") in (20,30,60),"invalid mode target")
            require(mode.get("resolution") in ("320x240","480x360","640x480","1024x768"),"invalid resolution")
            require(uint(mode,"monotonic_ns")>0,"invalid mode timestamp")
            if last_mode:
                require(uint(mode,"monotonic_ns")>=uint(last_mode,"monotonic_ns"),"mode timestamp reversed")
            last_mode=mode
            last_mode_tick=tick
            events.append({"line":line_no,"kind":"mode","tick":tick,"resolution":mode["resolution"],"target":uint(mode,"target")})
        elif tag=="[settings-menu]" or (tag=="[platform]" and re.match(r"\[platform\] (lid closed|lid opened|system resume|suspended|resumed)",line)):
            # An apply may change resolution without changing FPS. Only a
            # later explicit mode record can certify the next resolution.
            menu_or_suspend=True
            events.append({"line":line_no,"kind":"owner_or_settings","message":line})
            if line.startswith("[settings-menu] applied"):
                last_mode=None
        elif line.startswith("[native-frame] presentation_target="):
            value=fields(line)
            require(uint(value,"presentation_target") in (20,30,60) and uint(value,"logic_target")==20,"invalid rate transition")
            events.append({"line":line_no,"kind":"rate","target":uint(value,"presentation_target")})
        elif tag in ("[p2-window]","[native-audio-phase]","[p2-audio-schedule]","[p2-shader-host]",
                     "[p2r-runtime]","[p2r-audio-queue]","[p2r-alpha-pass]","[p2r-registers]")+STALL_TAGS:
            require(tag not in group,"duplicate report "+tag)
            group[tag]=fields(line)
        elif line.startswith("[native-frame] logic="):
            require(build is not None,"frame before build identity")
            require(all(k in group for k in ("[p2-window]","[native-audio-phase]","[p2-audio-schedule]")),"incomplete measured window")
            f=fields(line)
            w=group["[p2-window]"]
            a=group["[native-audio-phase]"]
            s=group["[p2-audio-schedule]"]
            end=uint(f,"logic")
            start=uint(w,"start_tick")
            elapsed=uint(w,"elapsed_ns")
            require(uint(w,"schema")==1 and start==previous["logic"] and end==uint(w,"end_tick")==uint(s,"end_tick") and end>start and elapsed>0,"noncontiguous/invalid window")
            current={k:uint(f,k) for k in ("logic","canonical","interpolated","swaps","hidden_canonical")}
            current.update(empty=uint(a,"empty_queue_observations_total"),submitted=uint(a,"submitted_frames_total"),rejected=uint(a,"rejected_frames_total"))
            require(all(current[k]>=previous[k] for k in previous),"counter reset")
            delta={k:current[k]-previous[k] for k in previous}
            require(delta["canonical"]==end-start,"canonical/logic count mismatch")
            require(delta["canonical"]+delta["interpolated"]==uint(w,"completed_draws") and delta["swaps"]==uint(w,"swaps"),"render window mismatch")
            pumps=uint(s,"pumps")
            require(pumps==uint(a,"window_pumps") and uint(s,"deadline_exits")<=pumps,"audio pump partition")
            target=uint(f,"target")
            require(target in (20,30,60),"invalid target")
            if last_mode and last_mode_tick<=end:
                require(uint(last_mode,"target")==target,"mode/frame target mismatch")
            # Historical records give the end-of-window target only.
            # Explicit transition events and owner interruptions are
            # excluded from steady-window comparisons. Do not assume
            # that an unmarked scene is a controlled benchmark route.
            modes=[e for e in events if e["kind"]=="mode"]
            require(all(e["tick"]<=end for e in modes),"mode after window end")
            rate_events=[e for e in events if e["kind"]=="rate"]
            stable_rate=(not menu_or_suspend and not rate_events and
                         (previous_target==target or previous_target is None) and
                         (not modes or len(modes)==1 and modes[0]["tick"]==start+1))
            mode_known=stable_rate and last_mode is not None and uint(last_mode,"target")==target
            seconds=elapsed/1e9
            record={k:uint(w,k) for k in ("record_ns","draw_ns","wait_ns","swap_ns")}
            optional={k.strip("[]"):v for k,v in group.items() if k.startswith("[p2r-")}
            for name,row in optional.items():
                require(uint(row,"end_tick")==end,"auxiliary window tick mismatch: "+name)
                optional[name]={k:uint(row,k) for k in row}
            # Cross-check modern ordinary-session counters just as
            # matched-route evidence does, without treating a mixed
            # menu/rate window as if its end target applied throughout.
            runtime=None
            if "owner_interrupted_drawn" in f or "owner_skips" in group.get("[p2r-runtime]",{}):
                require("[p2r-runtime]" in group,"missing modern runtime window")
                rt=group["[p2r-runtime]"]
                counters={k:uint(f,k) for k in runtime_previous}
                require(all(counters[k]>=runtime_previous[k] for k in counters),"runtime counter reset")
                change={k:counters[k]-runtime_previous[k] for k in counters}
                require(change["dropped"]==sum(change[k] for k in ("suppressed","missed_slots","rejected","policy_skips")),"runtime drop partition")
                require(uint(rt,"policy_skips")==change["policy_skips"],"runtime policy delta")
                expired=sum(uint(rt,k) for k in ("expired_drawn_before_wait","expired_drawn_after_wait"))
                optional_interrupted=uint(rt,"owner_interrupted_intermediates")
                canonical_interrupted=uint(rt,"owner_interrupted_canonical")
                require(expired==change["expired_drawn"] and optional_interrupted+canonical_interrupted==change["owner_interrupted_drawn"],"runtime unswapped delta")
                require(uint(rt,"owner_skips")<=change["suppressed"],"owner skip partition")
                require(delta["hidden_canonical"]+canonical_interrupted<=delta["canonical"] and
                        expired+optional_interrupted<=delta["interpolated"],"unswapped exceeds drawn")
                require(delta["swaps"]+delta["hidden_canonical"]+expired+optional_interrupted+canonical_interrupted==uint(w,"completed_draws"),"runtime draw/swap partition")
                fallback=uint(rt,"visible_canonical_fallbacks")
                require(fallback<=delta["canonical"]-delta["hidden_canonical"] and
                        fallback<=change["dropped"]+expired+optional_interrupted and
                        (not stable_rate or target==30 or fallback==0),"runtime fallback partition")
                require(uint(rt,"boundary_pumps")+uint(rt,"wait_pumps")==pumps,"runtime pump reason partition")
                runtime={"expired_drawn":expired,"owner_interrupted_drawn":change["owner_interrupted_drawn"],
                         "policy_skips":change["policy_skips"],"host_presented_pose_hz":delta["swaps"]/seconds}
                runtime_previous=counters
                runtime_windows+=1
            if "[p2r-audio-queue]" in group:
                aq=group["[p2r-audio-queue]"]
                count,low,empty=(uint(aq,k) for k in ("active_samples","low_samples","empty_samples"))
                minimum,maximum=(uint(aq,k) for k in ("min_frames","max_frames"))
                require(empty<=low<=count<=pumps and minimum<=maximum<=6400,"queue sample partition")
                require(count or minimum==maximum==0,"queue extrema without samples")
                if count:
                    require((minimum==0)==bool(empty) and (minimum<512)==bool(low),"queue extrema inconsistent")
                prime=uint(aq,"prime_frames")
                primes=uint(aq,"prime_completions_total")
                require(prime in (1024,1536,2048) and primes>=last_prime_count,"queue prime counter/profile")
                last_prime_count=primes
                queue_windows+=1
            stalls=None
            if any(tag in group for tag in STALL_TAGS):
                require(all(tag in group for tag in STALL_TAGS) and "[p2-shader-host]" in group,
                        "incomplete stall schema")
                stalls={phase:stall_span(group[tag],phase,start,end) for phase,tag in zip(STALL_PHASES,STALL_TAGS)}
                rejected=uint(f,"rejected")
                require(rejected>=previous_draw_rejected,"draw rejection counter reset")
                require(stalls["record"]["calls"]==end-start and
                        stalls["draw"]["calls"]==uint(w,"completed_draws")+rejected-previous_draw_rejected and
                        stalls["swap"]["calls"]==delta["swaps"],"stall frame count mismatch")
                for phase in ("record","draw","swap"):
                    require(stalls[phase]["total_ns"]==uint(w,phase+"_ns"),"stall frame duration mismatch")
                require(stalls["audio"]["calls"]==pumps and stalls["audio-gap"]["calls"]<=pumps,
                        "stall audio count mismatch")
                shader=group["[p2-shader-host]"]
                require(uint(shader,"end_tick")==end and stalls["shader"]["invalid"]==uint(shader,"clock_invalid") and
                        stalls["shader"]["calls"]==uint(shader,"create_timed")+uint(shader,"clock_invalid") and
                        stalls["shader"]["total_ns"]==uint(shader,"create_ns"),"stall shader mismatch")
                previous_draw_rejected=rejected
                stall_windows+=1
            if "p2r-alpha-pass" in optional:
                census=optional["p2r-alpha-pass"]
                require(uint(group["[p2r-alpha-pass]"],"candidate_batches")<=uint(group["[p2r-alpha-pass]"],"examined_batches") and
                        uint(group["[p2r-alpha-pass]"],"candidate_triangles")>=census["candidate_batches"],
                        "invalid alpha census")
            windows.append(dict(start_tick=start,end_tick=end,elapsed_ns=elapsed,
                target_at_end=target,stable_rate=stable_rate,
                resolution=last_mode["resolution"] if mode_known else None,
                owner_or_settings_event=menu_or_suspend,events=events,
                logic_hz=(end-start)/seconds,host_swap_hz=delta["swaps"]/seconds,
                completed_draws=uint(w,"completed_draws"),host_swap_requests=delta["swaps"],
                empty_queue_observations=delta["empty"],submitted_frames=delta["submitted"],
                rejected_frames=delta["rejected"],pumps=pumps,expired_pump_opportunities=uint(s,"expired_opportunities"),
                pump_gap_max_ms=finite(a,"pump_gap_max_ms"),pump_max_ms=finite(a,"pump_max_ms"),
                **record,auxiliary=optional,host_stalls=stalls,runtime_partition=runtime))
            previous=current
            previous_target=target
            group={}
            events=[]
            menu_or_suspend=False
        elif line.startswith("[audio] empty_queue_observations="):
            require(total_empty is None,"duplicate final audio counters")
            final=fields(line)
            total_empty=uint(final,"empty_queue_observations")
            total_drops=uint(final,"drops")
    require(build and windows,"missing build or windows")
    require(not group,"truncated report window")
    require(stall_windows in (0,len(windows)),"mixed stall schemas")
    require(runtime_windows in (0,len(windows)) and queue_windows in (0,len(windows)),"mixed runtime/queue schemas")
    require(total_empty is None or total_empty>=previous["empty"],"final empty counter reversed")
    return dict(schema=1,classification="descriptive_session_not_matched_replay",
        input_sha256=hashlib.sha256(raw).hexdigest(),build=build,
        windows=windows,complete_windows=len(windows),last_complete_tick=previous["logic"],
        empty_in_complete_windows=previous["empty"],empty_session_total=total_empty,
        empty_unwindowed_tail=None if total_empty is None else total_empty-previous["empty"],
        rejected_submissions_session=total_drops,
        unwindowed_events=events,
        note="Host swap requests are not panel scanout. Unknown resolution stays null. Owner/menu windows are not steady gameplay. Queue observations are not ALSA xruns. No per-pass GPU timing inferred.")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("log",type=Path)
    p.add_argument("--output",type=Path)
    a=p.parse_args()
    result=analyze(a.log.read_bytes())
    rendered=json.dumps(result,indent=2,sort_keys=True)+"\n"
    if a.output:
        a.output.write_text(rendered)
    else:
        print(rendered,end="")

if __name__=="__main__":
    main()
