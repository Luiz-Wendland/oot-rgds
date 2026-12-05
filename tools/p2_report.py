#!/usr/bin/env python3
"""P2 benchmark evidence reader. Stdlib only; never extracts ZIP members.

The collector's p21 MEASURE_START/END delimit logical ticks. Do not mix
warmup, rolling percentiles, requested swaps, GPU engines or CPU scopes.
Raw per-client fdinfo samples are already keyed by DRM client, not FD.
Only a unique, stable active client may contribute a utilization estimate.
"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path, PurePosixPath
import re
import statistics
import sys
import zipfile

NS = 1_000_000_000
MAX_ARCHIVE = 64 * 1024 * 1024
MAX_ENTRIES = 4096
COUNTERS = ("logic", "canonical", "interpolated", "swaps", "dropped",
            "suppressed", "missed_slots", "rejected", "late", "hidden_canonical")
PHASE_COUNTS = ("draw_deadline_misses", "overrun_updates", "gles_draws",
                "batch_state_calls", "texture_restores", "input_batches",
                "merged_batches", "top_clears", "record_deferred_calls",
                "replay_upload_bytes", "depth_reads", "pause_reads", "preview_reads")
SENSORS = ("cpu_game_pct", "cpu_system_pct", "cpu_mhz", "gpu_mhz", "cpu_c",
           "gpu_c", "fragment_pct", "tiler_pct", "rss_mib", "ram_used_mib",
           "gpu_resident_mib")
ENGINE = ("drm-engine-fragment", "drm-engine-vertex-tiler")
TARGETS = ("canonical", "upper", "preview")
MATERIALS = ("opaque", "cutout", "blend", "decal", "keep")
GROUPS = ("perf-overlay", "native-phase", "native-swap-phase", "native-panel-phase",
          "native-audio-phase", "p2-window", "p2-work", "p2-material",
          "p2-canonical", "p2-present", "p2-replay-state", "p2-overdraw", "p2-texture", "p2-tex-cache", "p2-sampling", "p2-shader-host", "p2-pose-host", "p2-audio-schedule", "p2r-runtime", "p2r-audio-queue")
PRESET = re.compile(r"(320x240|480x360|640x480|1024x768)-(20|30|60)")
HEX64 = re.compile(r"[0-9a-f]{64}")
KV = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)=([^\s]+)")


class EvidenceError(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise EvidenceError(message)


def unique_object(items):
    result = {}
    for key, value in items:
        require(key not in result, "duplicate JSON key: " + key)
        result[key] = value
    return result


def json_load(text):
    return json.loads(text, object_pairs_hook=unique_object,
                      parse_constant=lambda x: (_ for _ in ()).throw(
                          EvidenceError("nonfinite JSON constant: " + x)))


def fields(line):
    result = {}
    for key, value in KV.findall(line):
        require(key not in result, "duplicate log key: " + key)
        result[key] = value
    return result


def uint(mapping, key):
    value = mapping.get(key)
    if type(value) is int:
        n = value
    elif isinstance(value, str) and re.fullmatch(r"[0-9]+", value):
        n = int(value)
    else:
        raise EvidenceError("missing/invalid unsigned field: " + key)
    require(0 <= n < 2**64, "unsigned overflow: " + key)
    return n


def number(value, label):
    require(not isinstance(value, bool), "boolean number: " + label)
    try:
        n = float(value)
    except (ValueError, TypeError, OverflowError) as exc:
        raise EvidenceError("missing/invalid number: " + label) from exc
    require(math.isfinite(n), "nonfinite number: " + label)
    return n


def nonnegative(mapping, key):
    n = number(mapping.get(key), key)
    require(n >= 0, "negative metric: " + key)
    return n


def near(actual, expected, label, atol=0.002):
    require(abs(actual - number(expected, label)) <= atol,
            "summary/raw disagreement: " + label)


def delta(before, after, keys):
    result = {}
    for key in keys:
        n = uint(after, key) - uint(before, key)
        require(n >= 0, "counter reset: " + key)
        result[key] = n
    return result


def parse_options(text):
    result = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        key, sep, value = line.partition("=")
        require(sep and key and key not in result, "invalid/duplicate option")
        result[key] = value
    return result


def summarize_auxiliary(frames, start, end, seconds):
    """Use measured window deltas and exact denominators. For cumulative
    counters, require the warmup boundary and validate each increment.
    Missing whole families stay null; missing individual windows fail."""
    ticks = [k for k in frames if start < k <= end]
    n = end-start
    def family(tag, boundary=False):
        wanted = ([start] if boundary else []) + ticks
        present = [tag in frames[k][1] for k in wanted]
        if not any(present):
            return None
        require(all(present), "incomplete measured family: "+tag)
        return [frames[k][1][tag] for k in wanted]
    panel = family("native-panel-phase")
    audio = family("native-audio-phase", True)
    overlay = family("perf-overlay", True)
    result = {"panel":None,"audio":None,"overlay_overhead":None}
    if panel is not None:
        updates = sum(uint(x,"updates") for x in panel)
        result["panel"] = {
            "updates":updates,
            "hud_redraws":sum(uint(x,"hud_redraws") for x in panel),
            "uploads":sum(uint(x,"uploads") for x in panel),
            "cpu_ms_per_panel_update":sum(uint(x,"updates")*nonnegative(x,"cpu_ms") for x in panel)/updates if updates else None,
            "upload_ms_per_panel_update":sum(uint(x,"updates")*nonnegative(x,"upload_ms_per_update") for x in panel)/updates if updates else None,
            "uploads_per_logic_update":sum(uint(x,"uploads") for x in panel)/n}
    if audio is not None:
        keys=("submitted_frames_total","rejected_frames_total",
              "rejected_submissions_total","empty_queue_observations_total","resyncs_total")
        counts=Counter()
        for a,b in zip(audio,audio[1:]):
            counts.update(delta(a,b,keys))
        windows=audio[1:]
        pumps=sum(uint(x,"window_pumps") for x in windows)
        queue=[nonnegative(x,"sdl_queue_ms") for x in windows]
        result["audio"]={
            "cumulative_counter_deltas":dict(counts),
            "pumps":pumps,
            "pump_mean_ms":sum(uint(x,"window_pumps")*nonnegative(x,"pump_avg_ms") for x in windows)/pumps if pumps else None,
            "pump_max_ms":max(nonnegative(x,"pump_max_ms") for x in windows),
            "pump_gap_max_ms":max(nonnegative(x,"pump_gap_max_ms") for x in windows),
            "queue_at_window_end_min_ms":min(queue),
            "queue_at_window_end_max_ms":max(queue),
            "empty_queue_observations_per_second":counts["empty_queue_observations_total"]/seconds}
    if overlay is not None:
        counts=Counter()
        times=Counter()
        for a,b in zip(overlay,overlay[1:]):
            counts.update(delta(a,b,("samples","uploads","draws")))
            for k in ("sample_cpu_ms_total","sample_wall_ms_total"):
                difference=nonnegative(b,k)-nonnegative(a,k)
                require(difference>=0,"overlay timing reset: "+k)
                times[k]+=difference
        result["overlay_overhead"]={
            **dict(counts),
            "sample_cpu_ms":times["sample_cpu_ms_total"],
            "sample_wall_ms":times["sample_wall_ms_total"],
            "sample_cpu_ms_per_logic_update":times["sample_cpu_ms_total"]/n,
            "sample_wall_ms_per_logic_update":times["sample_wall_ms_total"]/n,
            "scope":"existing sampler only; excludes additional log formatting/I/O"}
    return result


def summarize_sensors(samples, source, start, end):
    selected=[s for s in samples if start < uint(s,"tick") <= end]
    if source=="p2-sensor":
        for a,b in zip(samples,samples[1:]):
            require(uint(b,"sample_ns")>uint(a,"sample_ns") and uint(b,"tick")>=uint(a,"tick"),
                    "duplicate/nonmonotonic in-process sensor sample")
    metrics={}
    for key in SENSORS:
        values=[]
        for sample in selected:
            value=sample.get(key)
            if value in (None,"ND","N/D"):
                continue
            f=number(value,key)
            if f==-1 and source=="p21":
                continue
            if key.endswith("_pct"):
                require(f>=0 and (key=="cpu_game_pct" or f<=102),"invalid sensor percent")
            elif not key.endswith("_c"):
                require(f>=0,"negative sensor value")
            values.append(f)
        metrics[key]={"median":statistics.median(values) if values else None,"n":len(values)}
    return {"samples":len(selected),"metrics":metrics}


def read_launch(log):
    starts, ends, checkpoints, legacy_sensors, new_sensors = [], [], [], [], []
    frames, pending = {}, {}
    config, build, governor, renderer = None, None, None, None
    target_configs = []
    for line in log.splitlines():
        if line.startswith("[p21] MEASURE_START "):
            starts.append(uint(fields(line), "tick"))
        elif line.startswith("[p21] MEASURE_END "):
            f = fields(line)
            ends.append((uint(f, "tick"), nonnegative(f, "seconds")))
        elif line.startswith("[p21] CHECK "):
            f = fields(line)
            for k in ("tick", "scene", "room", "pos", "yaw"):
                require(k in f, "incomplete checkpoint")
            checkpoints.append([f[k] for k in ("tick", "scene", "room", "pos", "yaw")])
        elif line.startswith("[p21] SENSOR "):
            legacy_sensors.append(fields(line))
        elif line.startswith("[p2-sensor] "):
            f = fields(line)
            require(uint(f, "schema") == 1, "unknown sensor schema")
            new_sensors.append(f)
        elif line.startswith("[p21] CONFIG "):
            require(config is None, "multiple runtime configs")
            config = fields(line)
        elif line.startswith("[p21] GOVERNOR "):
            require(governor is None, "multiple governor markers")
            governor = line.split(" ", 2)[2]
        elif line.startswith("[native-build] "):
            require(build is None, "multiple native build markers")
            build = fields(line)
        elif line.startswith("[platform] stacked drawable "):
            require(renderer is None, "multiple drawable markers")
            renderer = line.removeprefix("[platform] stacked drawable ")
        elif line.startswith("[native-frame] presentation_target="):
            # Historical 20/30 Hz setup shares this prefix, but is not
            # a cumulative frame report. Recognize only the exact
            # control-record schema; malformed metrics still fail.
            f = fields(line)
            require(set(f) == {"presentation_target", "logic_target"}
                    and uint(f, "presentation_target") in (20,30,60)
                    and uint(f, "logic_target") == 20,
                    "invalid native-frame target control record")
            target_configs.append(uint(f, "presentation_target"))
        elif line.startswith("[native-frame] "):
            f = fields(line)
            tick = uint(f, "logic")
            require(tick not in frames and (not frames or tick > next(reversed(frames))),
                    "duplicate/nonmonotonic native-frame")
            frames[tick] = (f, pending)
            pending = {}
        else:
            for tag in GROUPS:
                if line.startswith("[" + tag + "] "):
                    require(tag not in pending, "duplicate window tag: " + tag)
                    pending[tag] = fields(line)
                    break
    require(len(starts) == len(ends) == 1, "need one measured interval")
    start, (end, seconds) = starts[0], ends[0]
    require(0 <= start < end and seconds > 0, "invalid measured interval")
    require(start in frames and end in frames, "missing boundary native-frame")
    require(config is not None and build is not None, "missing config/build identity")
    require(all(x == uint(config,"target") for x in target_configs),
            "target control record disagrees with preset")
    selected = {k: v for k, v in frames.items() if start < k <= end}
    require(bool(selected), "no measured windows")
    before = frames[start][0]
    totals = delta(before, frames[end][0], COUNTERS)
    last, sums, weighted = start, Counter(), Counter()
    advanced = {}
    exact_window_count = 0
    all_counts = Counter()
    resilience_windows=[]
    expired_drawn_total=0
    expiry_windows=0
    owner_interrupted_total=0
    owner_windows=0
    p95, p99 = None, None
    for tick, (frame, group) in selected.items():
        require("native-phase" in group, "missing native-phase at tick " + str(tick))
        f = group["native-phase"]
        n = uint(f, "window_logic")
        require(n == tick - last and n > 0, "noncontiguous measured window")
        df = delta(before, frame, COUNTERS)
        require(df["logic"] == n, "logic delta mismatch")
        require(uint(frame, "target") == uint(config, "target"), "target changed during pass")
        draws = df["canonical"] + df["interpolated"]
        swaps = df["swaps"]
        for key in PHASE_COUNTS:
            sums[key] += uint(f, key)
        sums["overrun_ms"] += nonnegative(f, "overrun_ms")
        # Host timing averages in the historical format are rounded.
        # Reconstruct the weighted numerator with its original denominator.
        weighted["record_ms"] += nonnegative(f, "record_ms") * n
        weighted["wait_ms_per_update"] += nonnegative(f, "wait_ms_per_update") * n
        weighted["draw_ms"] += nonnegative(f, "draw_ms") * draws
        weighted["swap_ms"] += nonnegative(f, "swap_ms") * swaps
        p95 = nonnegative(f, "host_swap_completion_p95_ms")
        p99 = nonnegative(f, "p99_ms")
        require(p99 >= p95, "invalid rolling swap percentiles")
        if "native-swap-phase" in group:
            sf = group["native-swap-phase"]
            sums["completion_deadline_misses"] += uint(sf, "completion_deadline_misses")
            sums["completion_late_ms"] += nonnegative(sf, "completion_late_ms")
        if "p2-window" in group:
            exact_window_count += 1
            w = group["p2-window"]
            require(uint(w, "schema") == 1 and uint(w, "start_tick") == last
                    and uint(w, "end_tick") == tick and uint(w, "elapsed_ns") > 0,
                    "bad p2-window framing/schema")
            require(uint(w, "completed_draws") == draws and uint(w, "swaps") == swaps,
                    "p2-window counter disagreement")
            for key in ("elapsed_ns", "record_ns", "draw_ns", "wait_ns", "swap_ns"):
                all_counts[key] += uint(w, key)
            require("p2-work" in group and "p2-material" in group,
                    "incomplete schema-1 work partition")
            work, material = group["p2-work"], group["p2-material"]
            require(uint(work, "end_tick") == tick == uint(material, "end_tick"),
                    "work/material tick mismatch")
            for suffix, total in (("draws", "geometry_draws"), ("triangles", "triangles")):
                require(sum(uint(work, k+"_"+suffix) for k in TARGETS) == uint(work, total),
                        "target partition mismatch: " + suffix)
                require(sum(uint(material, k+"_"+suffix) for k in MATERIALS) == uint(work, total),
                        "material partition mismatch: " + suffix)
            require(uint(work, "geometry_draws") == uint(f, "gles_draws"),
                    "work/native draw disagreement")
            require(uint(work, "donor_tex_images") + uint(work, "donor_tex_subimages")
                    == uint(work, "donor_tex_uploads"), "texture partition mismatch")
            tex = group.get("p2-texture")
            reused = uint(tex, "pool_reuses") if tex is not None else 0
            renames = uint(work, "donor_tex_renames")
            require(reused <= renames and reused <= uint(work, "donor_tex_subimages")
                    and renames - reused <= uint(work, "donor_tex_images"),
                    "texture rename mismatch")
            if tex is not None:
                require(uint(tex,"end_tick")==tick,"texture tick mismatch")
                require(uint(tex,"same_size_renames")<=renames,"same-size rename mismatch")
                for key in ("small","npot"):
                    require(uint(tex,key+"_uploads")<=uint(work,"donor_tex_uploads")
                            and uint(tex,key+"_bytes")<=uint(work,"donor_tex_bytes"),
                            "texture trait exceeds uploads")
                require(uint(tex,"pool_reuse_bytes")<=uint(work,"donor_tex_bytes"),
                        "texture pool bytes exceed uploads")
                uint(tex,"pool_retained")
            for key in ("dual_sampler_draws", "fog_draws", "discard_draws"):
                require(uint(material, key) <= uint(work, "geometry_draws"),
                        "invalid material trait count")
        else:
            require("p2-work" not in group and "p2-material" not in group,
                    "orphan p2-work/material")
            require(all(k not in group for k in ("p2-texture","p2-tex-cache","p2-sampling","p2-shader-host","p2-pose-host","p2-audio-schedule","p2r-runtime","p2r-audio-queue")), "orphan renderer counters")
        if "p2-tex-cache" in group:
            tc=group["p2-tex-cache"]
            hits,misses=uint(tc,"hits"),uint(tc,"misses")
            require(uint(tc,"end_tick")==tick,"texture cache tick mismatch")
            require(uint(tc,"shadow_hits")<=hits and uint(tc,"shadow_misses")<=misses,
                    "shadow cache count exceeds lookups")
            require(uint(tc,"shadow_bytes_avoided")<=uint(tc,"source_bytes")
                    and (uint(tc,"shadow_hits")>0 or uint(tc,"shadow_bytes_avoided")==0),
                    "invalid avoided shadow bytes")
            for keys,mult in ((("fmt_rgba","fmt_yuv","fmt_ci","fmt_ia","fmt_i","fmt_other"),1),
                              (("siz4","siz8","siz16","siz32","siz_other"),1),
                              (("unit0","unit1","unit_other"),1),
                              (("wrap_repeat_axes","wrap_mirror_axes","wrap_clamp_axes"),2)):
                require(sum(uint(tc,k) for k in keys)==mult*(hits+misses),
                        "texture lookup partition mismatch")
        if "p2-sampling" in group:
            sm=group["p2-sampling"]
            require(uint(sm,"end_tick")==tick,"sampling tick mismatch")
            for suffix in ("batches","triangles"):
                vals=[uint(sm,k+"_"+suffix) for k in ("dual","generation","sampler","uv")]
                require(vals==sorted(vals,reverse=True),"sampling subset mismatch")
            for k in ("dual","generation","sampler","uv"):
                require(uint(sm,k+"_batches")<=uint(sm,k+"_triangles"),"sampling triangles below batches")
            require(uint(sm,"dual_batches")<=uint(f,"input_batches"),"sampling exceeds record input batches")
        if "p2-shader-host" in group:
            sc=group["p2-shader-host"]
            require(uint(sc,"end_tick")==tick,"shader host tick mismatch")
            require(uint(sc,"variant_hits")<=uint(sc,"variant_requests"),"variant hits exceed requests")
            require(uint(sc,"create_timed")>0 or uint(sc,"create_ns")==0,"untimed shader creation")
            if "p2-replay-state" in group:
                require(uint(sc,"create_timed")+uint(sc,"clock_invalid")==uint(group["p2-replay-state"],"shader_creates"),
                        "shader timing count mismatch")
        if "p2-pose-host" in group:
            ph=group["p2-pose-host"]
            require(uint(ph,"end_tick")==tick,"pose host tick mismatch")
            completed=uint(ph,"composed")+uint(ph,"hidden")
            require(completed==draws,"pose host completion mismatch")
            require(uint(ph,"timed")+uint(ph,"clock_invalid")==completed,"pose clock partition mismatch")
            require(sum(uint(ph,k) for k in ("geometry_ns","finish_ns","compose_ns"))<=uint(group["p2-window"],"draw_ns"),
                    "pose host spans exceed outer draw span")
            require(uint(ph,"composed")>0 or uint(ph,"compose_ns")==0,"hidden compose time")
        if "p2-audio-schedule" in group:
            ac=group["p2-audio-schedule"]
            require(uint(ac,"end_tick")==tick,"audio schedule tick mismatch")
            require(uint(ac,"deadline_exits")<=uint(ac,"pumps"),"audio deadline exits exceed pumps")
            uint(ac,"expired_opportunities")
            if "native-audio-phase" in group:
                require(uint(ac,"pumps")==uint(group["native-audio-phase"],"window_pumps"),"audio pump count mismatch")
        if "p2r-runtime" in group:
            rt=group["p2r-runtime"]
            require(uint(rt,"end_tick")==tick,"runtime tick mismatch")
            require("policy_skips" in frame and "policy_skips" in before,
                    "missing cumulative policy skip counter")
            policy=uint(frame,"policy_skips")-uint(before,"policy_skips")
            require(policy>=0 and uint(rt,"policy_skips")==policy,"policy skip delta mismatch")
            require(df["dropped"]==df["suppressed"]+df["missed_slots"]+df["rejected"]+policy,
                    "runtime drop partition mismatch")
            expired=0
            interrupted=interrupted_optional=0
            owner_keys=("owner_skips","owner_interrupted_intermediates","owner_interrupted_canonical","owner_boundary_ns")
            if any(k in rt for k in owner_keys) or "owner_interrupted_drawn" in frame or "owner_interrupted_drawn" in before:
                require(all(k in rt for k in owner_keys) and "owner_interrupted_drawn" in frame and "owner_interrupted_drawn" in before,
                        "incomplete presentation owner schema")
                require(uint(rt,"owner_skips")<=df["suppressed"],"owner skips exceed suppressed")
                interrupted_optional=uint(rt,"owner_interrupted_intermediates")
                interrupted_canonical=uint(rt,"owner_interrupted_canonical")
                interrupted=interrupted_optional+interrupted_canonical
                require(interrupted==uint(frame,"owner_interrupted_drawn")-uint(before,"owner_interrupted_drawn"),
                        "owner interrupted draw delta mismatch")
                require(interrupted_canonical<=df["canonical"]-df["hidden_canonical"],
                        "owner-interrupted canonicals exceed composed canonicals")
                uint(rt,"owner_boundary_ns")
                owner_windows+=1
                owner_interrupted_total+=interrupted
            expiry_keys=("expired_drawn_before_wait","expired_drawn_after_wait")
            if any(k in rt for k in expiry_keys) or "expired_drawn" in frame or "expired_drawn" in before:
                require(all(k in rt for k in expiry_keys) and "expired_drawn" in frame and "expired_drawn" in before,
                        "incomplete expired pose schema")
                expired=sum(uint(rt,k) for k in expiry_keys)
                require(expired==uint(frame,"expired_drawn")-uint(before,"expired_drawn"),
                        "expired pose delta mismatch")
                require(expired+interrupted_optional<=df["interpolated"],"unswapped optional poses exceed rendered intermediates")
                require(swaps+df["hidden_canonical"]+expired+interrupted==draws,
                        "completed draw/swap/hidden/expired/owner partition mismatch")
                expiry_windows+=1
                expired_drawn_total+=expired
            require(uint(rt,"visible_canonical_fallbacks")<=df["canonical"]-df["hidden_canonical"]
                    and uint(rt,"visible_canonical_fallbacks")<=df["dropped"]+expired+interrupted_optional,
                    "invalid visible canonical fallback count")
            require(uint(frame,"target")==30 or uint(rt,"visible_canonical_fallbacks")==0,
                    "visible fallback outside 30 Hz")
            if "p2-audio-schedule" in group:
                require(uint(rt,"boundary_pumps")+uint(rt,"wait_pumps")==uint(group["p2-audio-schedule"],"pumps"),
                        "pump reason partition mismatch")
        if "p2r-audio-queue" in group:
            aq=group["p2r-audio-queue"]
            require(uint(aq,"end_tick")==tick,"queue tick mismatch")
            count=uint(aq,"active_samples")
            low=uint(aq,"low_samples");empty=uint(aq,"empty_samples")
            minimum=uint(aq,"min_frames");maximum=uint(aq,"max_frames")
            require(0<=empty<=low<=count and minimum<=maximum<=6400,
                    "invalid active queue sample partition")
            require(count>0 or minimum==maximum==0,"queue extrema without samples")
            if count:
                require((minimum==0)==(empty>0) and (minimum<512)==(low>0),
                        "queue extrema inconsistent with observations")
            require(uint(aq,"prime_frames") in (1024,1536,2048),"invalid prime profile")
            uint(aq,"prime_completions_total")
            if "p2-audio-schedule" in group:
                require(count<=uint(group["p2-audio-schedule"],"pumps"),"queue observations exceed pumps")
        if "p2-overdraw" in group:
            overdraw=group["p2-overdraw"]
            require(uint(overdraw,"end_tick")==tick,"overdraw tick mismatch")
            for key in ("dual_sampler_blend_draws","coverage_draws","depth_write_draws","early_depth_candidate_draws"):
                require(uint(overdraw,key)<=uint(f,"gles_draws"),"overdraw trait exceeds draws")
            for reason in ("empty_scissor","const_alpha"):
                require(uint(overdraw,reason+"_draws_elided")<=uint(overdraw,reason+"_triangles_elided"),
                        "elided triangle count below draws")
        if "p2r-runtime" in group or "p2r-audio-queue" in group:
            resilience_windows.append({"end_tick":tick,**{
                tag:{key:uint(group[tag],key) for key in group[tag] if key!="end_tick"}
                for tag in ("p2r-runtime","p2r-audio-queue") if tag in group}})
        for tag in ("p2-work", "p2-material", "p2-canonical", "p2-present", "p2-replay-state", "p2-overdraw", "p2-texture", "p2-tex-cache", "p2-sampling", "p2-shader-host", "p2-pose-host", "p2-audio-schedule"):
            if tag in group:
                counters = {k: uint(group[tag], k) for k in group[tag] if k != "end_tick"}
                if tag not in advanced:
                    advanced[tag] = {"windows": 0, "totals": Counter(), "keys": set(counters)}
                require(set(counters) == advanced[tag]["keys"], "changed counter schema: " + tag)
                advanced[tag]["windows"] += 1
                advanced[tag]["totals"].update(counters)
        last, before = tick, frame
    require(last == end and totals["logic"] == end-start, "measurement count mismatch")
    require(exact_window_count in (0, len(selected)), "mixed old/new window schemas")
    require(expiry_windows in (0,len(selected)),"mixed expired pose schemas")
    require(owner_windows in (0,len(selected)) and owner_windows<=expiry_windows,"mixed presentation owner schemas")
    def divide(n, d):
        return n/d if d else None
    n, draws, swaps = totals["logic"], totals["canonical"] + totals["interpolated"], totals["swaps"]
    if exact_window_count:
        timing = dict(window_elapsed_s=all_counts["elapsed_ns"]/NS,
                      record_ms_per_update=divide(all_counts["record_ns"]/1e6, n),
                      draw_ms_per_completed_pose=divide(all_counts["draw_ns"]/1e6, draws),
                      wait_ms_per_update=divide(all_counts["wait_ns"]/1e6, n),
                      swap_ms_per_request=divide(all_counts["swap_ns"]/1e6, swaps),
                      numerator_source="exact integer p2-window")
    else:
        timing = dict(window_elapsed_s=None,
                      record_ms_per_update=divide(weighted["record_ms"], n),
                      draw_ms_per_completed_pose=divide(weighted["draw_ms"], draws),
                      wait_ms_per_update=divide(weighted["wait_ms_per_update"], n),
                      swap_ms_per_request=divide(weighted["swap_ms"], swaps),
                      numerator_source="weighted rounded legacy window averages")
    # Preserve both sensor series separately. A legacy collector does
    # not report resident memory; never fill it from a mixed sample set.
    series={}
    if legacy_sensors:
        series["p21"]=summarize_sensors(legacy_sensors,"p21",start,end)
    if new_sensors:
        series["p2-sensor"]=summarize_sensors(new_sensors,"p2-sensor",start,end)
    sensor_source="p21" if legacy_sensors else "p2-sensor"
    primary=series.get(sensor_source,{"samples":0,"metrics":{k:{"median":None,"n":0} for k in SENSORS}})
    # Counter families missing from old logs remain null; never fill zero.
    extra = {}
    for tag, values in advanced.items():
        require(values["windows"] == len(selected), "incomplete counter family: " + tag)
        extra[tag] = dict(values["totals"])
    normalized={key: value/n for key,value in sums.items()}
    for tag,values in extra.items():
        normalized.update({tag+"."+key:value/n for key,value in values.items()})
    auxiliary=summarize_auxiliary(frames,start,end,seconds)
    return dict(start_tick=start, end_tick=end, seconds=seconds, counters=totals,
                checkpoints=[x for x in checkpoints if start <= int(x[0]) <= end],
                config=config, build=build, governor=governor, drawable=renderer,
                host_logic_hz=n/seconds, host_swaps_hz=swaps/seconds,
                # Keep the historical draw-rate field: it measures
                # completed nonhidden render work, not physical flips.
                host_visible_draw_hz=(draws-totals["hidden_canonical"])/seconds,
                host_expired_drawn=expired_drawn_total if expiry_windows else None,
                host_owner_interrupted_drawn=owner_interrupted_total if owner_windows else None,
                host_presented_pose_hz=(draws-totals["hidden_canonical"]-expired_drawn_total-owner_interrupted_total)/seconds if expiry_windows else None,
                resilience_windows=resilience_windows,
                rolling_swap_p95_ms=p95, rolling_swap_p99_ms=p99,
                window_count=len(selected), host_timing=timing, phase_totals=dict(sums),
                extra_window_totals=extra, work_per_logic_update=normalized,
                auxiliary=auxiliary,sensor_source=sensor_source,
                sensor_samples=primary["samples"],sensors=primary["metrics"],sensor_series=series)


def gpu_report(text, duration_s, logic_hz):
    """Use elapsed-time-weighted deltas; never sum simultaneous clients.
    A broken sample breaks adjacency, not a bridge across a reset/gap.
    Output valid-interval coverage; below 85% or ambiguous ownership,
    do not extrapolate fragment ms/update. External samples are not
    synchronized to the exact tick boundary: ms/update is an estimate.
    """
    samples, reasons = [], Counter()
    for line in text.splitlines():
        if not line.strip():
            continue
        try:
            obj = json_load(line)
            t = nonnegative(obj, "seconds_from_first_sample")
            clients = obj.get("clients")
            require(isinstance(clients, dict) and clients, "missing clients")
            row = {}
            for client, counters in clients.items():
                require(re.fullmatch(r"[0-9]+", client), "invalid DRM client ID")
                require(isinstance(counters, dict), "invalid DRM counters")
                row[client] = tuple(uint(counters, e) for e in ENGINE)
            samples.append((t, row))
        except (EvidenceError, ValueError, TypeError, AttributeError, OverflowError):
            reasons["invalid_sample"] += 1
            samples.append(None)
    intervals, observed, ambiguous = [], set(), False
    for a, b in zip(samples, samples[1:]):
        if a is None or b is None:
            reasons["invalid_endpoint"] += 1
            continue
        t, old = a
        u, new = b
        dt = u-t
        if not (0 < dt <= 5.0):
            reasons["invalid_interval_or_gap"] += 1
            continue
        if old.keys() != new.keys():
            reasons["client_set_changed"] += 1
            continue
        change = {cid: tuple(y-x for x, y in zip(old[cid], new[cid])) for cid in old}
        if any(x < 0 or x > dt*NS*1.02 for ds in change.values() for x in ds):
            reasons["counter_reset_or_impossible_delta"] += 1
            continue
        active = {cid for cid, ds in change.items() if any(ds)}
        if len(active) > 1:
            reasons["multiple_active_clients"] += 1
            ambiguous = True
            continue
        observed.update(active)
        intervals.append((dt, change))
    if not observed and intervals:
        # An actually single-client idle sample can be zero; multiple
        # all-idle clients cannot identify the intended owner.
        possible = set.intersection(*(set(c) for _, c in intervals))
        if len(possible) == 1 and all(len(c) == 1 for _, c in intervals):
            observed = possible
    owner = next(iter(observed)) if len(observed) == 1 and not ambiguous else None
    good = [(dt, c[owner]) for dt, c in intervals if owner is not None and owner in c]
    if owner is not None and len(good) != len(intervals):
        reasons["owner_absent"] += len(intervals)-len(good)
    seconds = sum(dt for dt, _ in good)
    coverage = seconds/duration_s if duration_s > 0 else 0
    totals = [sum(ds[i] for _, ds in good) for i in range(2)]
    activity = [100*x/(seconds*NS) if seconds else None for x in totals]
    if any(x is not None and x > 100 for x in activity):
        reasons["weighted_activity_over_100"] += 1
        activity = [None, None]
    qualified = owner is not None and 0.85 <= coverage <= 1.05 and all(x is not None for x in activity)
    status = ("usable_estimate" if qualified else
              "ambiguous_clients" if ambiguous or len(observed) > 1 else
              "insufficient_coverage_or_counters")
    return dict(status=status, samples=len(samples), valid_intervals=len(good),
                rejected_intervals=max(0,len(samples)-1-len(good)),
                invalid_reasons=dict(reasons), unique_client=owner,
                sample_seconds=seconds, coverage_fraction=coverage,
                fragment_pct=activity[0], tiler_pct=activity[1],
                fragment_ms_per_update_estimate=activity[0]*10/logic_hz if qualified and logic_hz > 0 else None,
                tiler_ms_per_update_estimate=activity[1]*10/logic_hz if qualified and logic_hz > 0 else None,
                global_gpu_pct=None)


def sha_bytes(data):
    return hashlib.sha256(data).hexdigest()


def load_archive(path, expected_sha=None):
    path = Path(path)
    require(path.stat().st_size <= MAX_ARCHIVE, "compressed archive too large")
    archive_sha = sha_bytes(path.read_bytes())
    if expected_sha is not None:
        require(HEX64.fullmatch(expected_sha) and archive_sha == expected_sha, "archive SHA-256 mismatch")
    passes = []
    with zipfile.ZipFile(path) as z:
        members = z.infolist()
        require(len(members) <= MAX_ENTRIES and sum(i.file_size for i in members) <= MAX_ARCHIVE,
                "archive entry/expanded size limit")
        names = set()
        for i in members:
            name = i.filename
            parts = PurePosixPath(name).parts
            require(name and not name.startswith("/") and "\\" not in name and
                    not any(x in (".", "..") for x in name.split("/")) and
                    not any(x in ("..", "/") for x in parts) and name not in names and
                    (i.external_attr >> 16) & 0o170000 != 0o120000,
                    "unsafe or duplicate archive entry: " + name)
            names.add(name)
        def read(name):
            require(name in names, "missing archive member: " + name)
            return z.read(name)
        summary_names = sorted(n for n in names if PurePosixPath(n).name == "summary.json")
        require(summary_names, "missing summary.json")
        used = set()
        for name in summary_names:
            summary = json_load(read(name).decode("utf-8"))
            require(isinstance(summary, dict) and isinstance(summary.get("passes"), dict) and summary["passes"],
                    "invalid summary")
            elf = summary.get("elf", "")
            require(isinstance(elf, str) and HEX64.fullmatch(elf), "invalid ELF SHA-256")
            parent = name[:-len("summary.json")]
            for key, expected in sorted(summary["passes"].items()):
                p = PurePosixPath(key)
                require(len(p.parts) >= 2 and PRESET.fullmatch(p.parts[-2])
                        and not key.startswith("/") and "\\" not in key and
                        all(x not in ("", ".", "..") for x in key.split("/")),
                        "invalid pass path: " + key)
                preset, scene = p.parts[-2:]
                prefix = parent + key + "/"
                require(prefix not in used, "duplicate pass: " + prefix)
                used.add(prefix)
                log = read(prefix+"launch.log").decode("utf-8")
                route_sha = sha_bytes(read(prefix+"route.txt"))
                require(summary.get("routes", {}).get(scene) == route_sha, "route SHA-256 mismatch: " + prefix)
                options = parse_options(read(prefix+"options.txt").decode("utf-8"))
                try:
                    result = read_launch(log)
                except EvidenceError as exc:
                    raise EvidenceError(prefix+"launch.log: "+str(exc)) from exc
                match = PRESET.fullmatch(preset)
                require(result["config"].get("resolution") == match[1]
                        and uint(result["config"], "target") == int(match[2]), "preset/runtime mismatch")
                resolution_index=("320x240","480x360","640x480","1024x768").index(match[1])
                fps_index=("20","30","60").index(match[2])
                require(uint(options,"resolution")==resolution_index and uint(options,"fps")==fps_index,
                        "saved options disagree with runtime preset")
                for opt,field in (("overlay","overlay"),("filter_mode","filter"),("dithering","dithering")):
                    if opt in options:
                        require(uint(options,opt)==uint(result["config"],field),"saved/runtime option mismatch: "+opt)
                require(result["governor"] == summary.get("gpu_governor"), "governor mismatch")
                near(result["seconds"], expected.get("seconds"), "seconds", 0.000002)
                for field in COUNTERS:
                    require(result["counters"][field] == uint(expected["counters"],field),
                            "summary counter disagreement: "+field)
                near(result["host_logic_hz"],expected.get("logic_hz"),"logic_hz")
                near(result["host_swaps_hz"],expected.get("host_swaps_hz"),"host_swaps_hz")
                require(result["checkpoints"] == expected.get("checkpoints"), "checkpoint summary mismatch")
                require(len(result["checkpoints"]) >= 2 and
                        int(result["checkpoints"][0][0]) == result["start_tick"] and
                        int(result["checkpoints"][-1][0]) == result["end_tick"] and
                        all(int(a[0]) < int(b[0]) for a,b in zip(result["checkpoints"],result["checkpoints"][1:])),
                        "missing/nonmonotonic checkpoint endpoints")
                near(result["rolling_swap_p95_ms"],expected.get("host_swap_interval_p95_ms"),"last rolling p95")
                near(result["rolling_swap_p99_ms"],expected.get("host_swap_interval_p99_ms"),"last rolling p99")
                if result["sensor_source"] == "p21":
                    require(result["sensor_samples"] == uint(expected,"sensor_samples"), "sensor sample count mismatch")
                    for k,v in expected.get("sensor_medians",{}).items():
                        if k in result["sensors"]:
                            raw = result["sensors"][k]["median"]
                            if v is None:
                                require(raw is None, "summary sensor null mismatch: "+k)
                            else:
                                require(raw is not None,"missing sensor: "+k)
                                near(raw,v,"sensor "+k)
                gpu = gpu_report(read(prefix+"panfrost.jsonl").decode("utf-8")
                                 if prefix+"panfrost.jsonl" in names else "",
                                 result["seconds"],result["host_logic_hz"])
                if "panfrost_fdinfo_samples" in expected:
                    require(gpu["samples"] == uint(expected,"panfrost_fdinfo_samples"),
                            "fdinfo sample count mismatch")
                result.update(pass_id=prefix.rstrip("/"),group=parent.rstrip("/"),preset=preset,
                              scene=scene,elf_sha256=elf,route_sha256=route_sha,options=options,
                              panfrost_profiling=summary.get("panfrost_profiling"),
                              profile_mode=expected.get("pass_profile_mode",summary.get("pass_profile_mode","not_logged")),
                              gpu=gpu,pass_timer_attribution="unvalidated; excluded")
                passes.append(result)
        require({n[:-len("launch.log")] for n in names if n.endswith("/launch.log")} == used,
                "unlisted/incomplete launch logs")
    return {"schema":1,"archive_sha256":archive_sha,"pass_count":len(passes),"passes":passes,
            "scope_notes":["Host swaps are not panel scanout FPS.",
                           "GPU estimates are per-client, per-engine; global busy unavailable.",
                           "GPU ms/update uses external sample coverage and measured logic rate.",
                           "Legacy draw_ms is per completed canonical/interpolated pose including hidden.",
                           "Rolling last-window percentiles are not whole-run percentiles.",
                           "Payload bytes and submissions are not actual memory bus traffic."]}


def compare(base, candidate, base_group=None, candidate_group=None):
    def group(report, group_name):
        result = {}
        for p in report["passes"]:
            if group_name is not None and p["group"] != group_name:
                continue
            result.setdefault((p["preset"],p["scene"]),[]).append(p)
        return result
    b,c=group(base,base_group),group(candidate,candidate_group)
    rows=[]
    for key in sorted(set(b)|set(c)):
        old,new=b.get(key,[]),c.get(key,[])
        row={"preset":key[0],"scene":key[1],"baseline_passes":[p["pass_id"] for p in old],
             "candidate_passes":[p["pass_id"] for p in new]}
        if len(old)!=1 or len(new)!=1:
            row.update(status="unmatched_or_multiple_runs",differences=None)
            rows.append(row);continue
        a,z=old[0],new[0]
        reasons=[]
        for field in ("route_sha256","options","checkpoints","start_tick","end_tick",
                      "config","governor","drawable","panfrost_profiling","profile_mode"):
            if a[field]!=z[field]:
                reasons.append(field)
        if a["build"].get("donor")!=z["build"].get("donor"):
            reasons.append("donor")
        if a["elf_sha256"]==z["elf_sha256"]:
            reasons.append("same ELF; not independent candidate")
        if reasons:
            row.update(status="not_comparable",reasons=reasons,differences=None)
        else:
            def difference(old,new):
                return None if old is None or new is None else {
                    "baseline":old,"candidate":new,"delta":new-old,
                    "change_pct":100*(new/old-1) if old else None}
            diffs={k:difference(a[k],z[k]) for k in ("host_logic_hz","host_swaps_hz",
                                                      "host_visible_draw_hz","rolling_swap_p95_ms","rolling_swap_p99_ms")}
            for k in ("fragment_ms_per_update_estimate","tiler_ms_per_update_estimate"):
                diffs[k]=difference(a["gpu"][k],z["gpu"][k])
            for k in ("dropped","suppressed","missed_slots","rejected","hidden_canonical"):
                diffs[k]=difference(a["counters"][k],z["counters"][k])
            for k in sorted(a["host_timing"].keys() & z["host_timing"].keys() - {"numerator_source"}):
                diffs["host_"+k]=difference(a["host_timing"][k],z["host_timing"][k])
            # Only compare identically scoped metrics. A new-only
            # counter remains absent from the baseline; not a zero.
            work={k:difference(a["work_per_logic_update"].get(k),z["work_per_logic_update"].get(k))
                  for k in sorted(a["work_per_logic_update"].keys()|z["work_per_logic_update"].keys())}
            auxiliary={}
            for group in ("panel","audio","overlay_overhead"):
                old_values,new_values=a["auxiliary"][group],z["auxiliary"][group]
                if old_values is None or new_values is None:
                    auxiliary[group]=None
                    continue
                auxiliary[group]={k:difference(old_values.get(k),new_values.get(k))
                                  for k in sorted(old_values.keys()&new_values.keys())
                                  if type(old_values[k]) in (int,float) and type(new_values[k]) in (int,float)}
                if group=="audio":
                    ac,zc=old_values["cumulative_counter_deltas"],new_values["cumulative_counter_deltas"]
                    auxiliary[group]["cumulative_counter_deltas"]={k:difference(ac.get(k),zc.get(k))
                        for k in sorted(ac.keys()|zc.keys())}
            row.update(status="matched_logged_conditions",differences=diffs,
                       work_per_logic_update=work,auxiliary_differences=auxiliary,
                       caveat="Verify OS, temperature, power and physical fidelity separately; not hardware certification.")
        rows.append(row)
    return {"schema":1,"baseline_sha256":base["archive_sha256"],
            "candidate_sha256":candidate["archive_sha256"],"rows":rows}


def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="command",required=True)
    a=sub.add_parser("analyze",help="validate ZIP and print per-pass JSON")
    a.add_argument("archive");a.add_argument("--sha256")
    b=sub.add_parser("compare",help="compare matched pass identities, no silent pooling")
    b.add_argument("baseline");b.add_argument("candidate")
    b.add_argument("--baseline-sha256");b.add_argument("--candidate-sha256")
    b.add_argument("--baseline-group");b.add_argument("--candidate-group")
    args=p.parse_args(argv)
    try:
        if args.command=="analyze":
            result=load_archive(args.archive,args.sha256)
        else:
            result=compare(load_archive(args.baseline,args.baseline_sha256),
                           load_archive(args.candidate,args.candidate_sha256),
                           args.baseline_group,args.candidate_group)
        print(json.dumps(result,indent=2,sort_keys=True,allow_nan=False))
        return 0
    except (EvidenceError,OSError,ValueError,TypeError,KeyError,AttributeError,zipfile.BadZipFile) as exc:
        print("P2 evidence rejected: "+str(exc),file=sys.stderr)
        return 2


if __name__=="__main__":
    raise SystemExit(main())
