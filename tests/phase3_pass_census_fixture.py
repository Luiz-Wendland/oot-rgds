#!/usr/bin/env python3
"""Phase III GLES render-pass census fixture.

Runs two host checks without ROM, donor checkout, hardware timers or GPU
attribution:
1. Mock-GL C fixture: deterministic counters/order/reset/off-noop, D4 model
   bytes, JSON/JSONL export and the compositor's ActiveTexture dedup.
2. Real surfaceless Mesa GLES context (when available): records and replays
   three poses (upper lazy pose 3 + canonical materialization + hidden
   canonical), composes, and checks the exported census is populated while the
   existing pixel assertions are not used for performance claims.

Also validates the offline pass_census_report.py summaries.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = os.environ.get("CC", "cc")


def run(cmd, **kwargs):
    result = subprocess.run(cmd, text=True, capture_output=True, **kwargs)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise SystemExit(f"FAIL command rc={result.returncode}: {' '.join(map(str, cmd))}")
    return result


def build_mock(tmp: Path):
    exe = tmp / "p3_pass_census_mock"
    run([CC, "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
         "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-I" + str(ROOT / "port"), "-I" + str(ROOT / "contracts"),
         str(ROOT / "port/p3_pass_census.c"),
         str(ROOT / "port/rgds_compositor.c"),
         str(ROOT / "port/dobra_frame.c"),
         str(ROOT / "tests/p3_pass_census_fixture.c"),
         "-lm", "-o", str(exe)])
    data_dir = tmp / "mock-data"
    data_dir.mkdir()
    result = run([str(exe), str(data_dir)])
    assert "PASS: p3 pass census" in result.stdout, result.stdout
    summary_path = data_dir / "pass_census_summary.json"
    jsonl_path = data_dir / "pass_census_passes.jsonl"
    shutdown_path = data_dir / "pass_census_shutdown.json"
    mock_path = data_dir / "pass_census_mock.json"
    for p in (summary_path, jsonl_path, shutdown_path, mock_path):
        assert p.is_file() and p.stat().st_size > 0, p
    summary = json.loads(summary_path.read_text(encoding="utf-8"))
    assert summary["schema"] == 1
    assert summary["enabled"] == 1
    assert summary["passes"]["total"] == 10
    assert summary["passes"]["completed"] == 10
    assert summary["fbo"]["binds"] == 13
    assert summary["fbo"]["redundant_binds"] == 4
    assert summary["fbo"]["transitions"] == 9
    assert summary["decal"]["entries"] == 1
    assert summary["decal"]["exits"] == 1
    assert summary["lazy_canonical"] == {"deferred": 1, "materialized": 1, "unneeded": 1}
    assert summary["compose"]["layers"] == 6
    assert summary["compose"]["plain_layers"] == 5
    assert summary["compose"]["effect_layers"] == 1
    assert summary["clears"]["compose_clears"] == 1
    assert summary["clears"]["compose_full_overwrites"] == 3
    assert summary["clears"]["depth_discards"] == 1
    assert summary["draws"]["total"] == 7 and summary["draws"]["triangles"] == 17
    assert summary["model_bytes_d4"]["pass_color_attachment"] == 10358784
    assert summary["model_bytes_d4"]["pass_depth_attachment"] == 10358784
    assert "NOT measured" in summary["model_bytes_d4"]["evidence"]
    assert summary["evidence"]["hardware_timers"] == 0
    assert summary["evidence"]["added_sync_queries_readbacks"] == 0
    assert len(summary["last_passes"]) == 10
    assert [p["kind_name"] for p in summary["last_passes"][:3]] == [
        "pose_1", "pose_2", "pose_3_upper_lazy"]
    assert summary["last_passes"][-1]["kind_name"] == "compose_scanout_lower"
    rows = [json.loads(line) for line in jsonl_path.read_text(encoding="utf-8").splitlines()
            if line.strip()]
    assert len(rows) == 10 and rows[0]["type"] == "pass"
    assert [r["seq"] for r in rows] == list(range(1, 11))
    shutdown = json.loads(shutdown_path.read_text(encoding="utf-8"))
    assert shutdown["schema"] == 1 and shutdown["enabled"] == 1
    mock = json.loads(mock_path.read_text(encoding="utf-8"))
    assert mock["compose"]["passes"] == 2
    assert mock["compose"]["layers"] == 6
    assert mock["uploads"]["bottom_uploads"] == 2
    assert mock["uploads"]["bottom_unchanged"] == 1
    return summary_path, mock_path, jsonl_path


GL_FIXTURE_C = r'''
#define _POSIX_C_SOURCE 200809L
#include "gfx_rgds_gles.h"
#include "gl_dispatch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct GfxRenderingAPI *api=&gfx_rgds_gles_api;
static uint64_t source(unsigned cycle,unsigned ch,unsigned slot,unsigned src){
    return (uint64_t)src<<(32*cycle+16*ch+4*slot);
}
static uint64_t direct(unsigned rgb,unsigned alpha){
    return source(0,0,3,rgb)|source(0,1,3,alpha)|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);
}
static void use(uint64_t key,uint32_t flags){
    assert(api->create_and_load_new_shader(key,flags));
}
static void vertices(float out[39],float size,float dx,float z,float u,float v,
                     float r,float g,float b,float a){
    float xy[3][2]={{-size,-size},{size,-size},{0,size}};
    for(int i=0;i<3;i++){
        float row[13]={xy[i][0]+dx,xy[i][1],z,1,u,v,u,v,r,g,b,a,0};
        memcpy(out+13*i,row,sizeof row);
    }
}
int run_fixture(RgdsGetProc get){
    assert(rgds_gles_open(get));
    assert(rgds_gles_prepare_resolution(3,1024,768));
    rgds_gles_select_resolution(3);
    float v[39],alt[24];
    struct GfxCombineConsts cc={.prim={255,0,0,255}};
    assert(rgds_gles_record_begin());
    api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    api->set_combine_consts(&cc);
    use(direct(CCS_PRIM,CCS_1),0);
    vertices(v,.4f,0,0,0,0,1,1,1,1);
    for(int k=0;k<3;k++){
        memcpy(alt+k*8,v+k*13,4*sizeof(float));
        memcpy(alt+k*8+4,v+k*13,4*sizeof(float));
    }
    assert(rgds_gles_record_batch(v,alt,3));
    assert(rgds_gles_record_seal());
    static uint8_t cap[RGDS_W*RGDS_H*4];
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose));
        assert(rgds_gles_finish_top());
        if(pose==3)assert(rgds_gles_debug_capture_top(cap,sizeof cap));
        assert(rgds_gles_compose(1024,1536));
    }
    assert(rgds_gles_draw_hidden_canonical());
    assert(rgds_gles_finish_top());
    rgds_gles_close();
    puts("PASS: real GLES pass census fixture");
    return 0;
}
/* run_gles.py also probes this optional helper symbol; census test needs no
 * extra composition-size sweep. */
int run_p2_composition_fixture(RgdsGetProc get,int w,int h){
    (void)get;(void)w;(void)h;return 0;
}
'''


def build_and_run_real_gles(tmp: Path):
    source = tmp / "p3_pass_census_gl_fixture.c"
    source.write_text(GL_FIXTURE_C, encoding="utf-8")
    so = tmp / "p3_pass_census_gl.so"
    sources = [
        "port/perf_overlay.c", "port/dobra_frame.c", "port/gfx_rgds_gles.c",
        "port/rgds_shader_source.c", "port/rgds_texture_resources.c",
        "port/rgds_replay_record.c", "port/rgds_replay_state.c",
        "port/rgds_compositor.c", "port/rgds_render_targets.c",
        "port/p3_pass_census.c",
    ]
    cmd = [CC, "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
           "-I" + str(ROOT / "contracts"), "-I" + str(ROOT / "port"),
           "-fPIC", "-shared", *[str(ROOT / s) for s in sources],
           str(source), "-o", str(so)]
    run(cmd)
    out = tmp / "pass_census_gl.json"
    env = dict(os.environ)
    for k in ("RGDS_P6_ALPHA_PASS_GATE", "RGDS_P2_GPU_PROBE_GATE",
              "RGDS_P2R_TRANSITION_GATE"):
        env.pop(k, None)
    env["RGDS_P3_PASS_CENSUS"] = "1"
    env["RGDS_P3_PASS_CENSUS_OUT"] = str(out)
    result = run([sys.executable, str(ROOT / "tests/run_gles.py"), str(so)], env=env)
    assert "PASS:" in result.stdout + result.stderr, result.stdout + result.stderr
    assert out.is_file(), "census JSON not written on close"
    d = json.loads(out.read_text(encoding="utf-8"))
    assert d["schema"] == 1 and d["enabled"] == 1
    assert d["passes"]["total"] >= 8
    assert d["passes"]["upper_lazy"] == 1
    assert d["passes"]["upper"] >= 3
    assert d["passes"]["canonical"] >= 2
    assert d["passes"]["hidden_canonical"] == 1
    assert d["passes"]["lazy_canonical"] == 1
    assert d["passes"]["compose"] == 3
    assert d["pose_calls"]["pose_1"] == 1
    assert d["pose_calls"]["pose_2"] == 1
    assert d["pose_calls"]["pose_3"] == 1
    assert d["pose_calls"]["hidden_canonical"] == 1
    assert d["lazy_canonical"]["deferred"] >= 1
    assert d["lazy_canonical"]["materialized"] >= 1
    assert d["draws"]["total"] >= 4
    assert d["compose"]["layers"] == 6
    assert d["clears"]["depth_discards"] >= 3
    assert d["clears"]["geometry_clears"] >= 5
    assert d["fbo"]["binds"] > 0 and d["fbo"]["transitions"] > 0
    assert d["records"]["seals"] >= 1
    assert d["reads"]["calls"] >= 1 and d["reads"]["bytes"] == 320 * 240 * 4
    assert d["model_bytes_d4"]["pass_color_attachment"] > 0
    assert d["model_bytes_d4"]["compose_layer_write"] > 0
    assert d["evidence"]["hardware_timers"] == 0
    assert d["evidence"]["added_sync_queries_readbacks"] == 0
    assert "NOT measured" in d["model_bytes_d4"]["evidence"]
    return out


def check_tool(summary_path: Path, mock_path: Path, jsonl_path: Path, gl_path: Path):
    tool = ROOT / "tools/phase3/pass_census_report.py"
    for path in (summary_path, mock_path, gl_path):
        out = run([sys.executable, str(tool), str(path)])
        report = json.loads(out.stdout)
        assert report["schema"] == 1
        assert report["claims"] == {"hardware_timers": False,
                                    "model_bytes_are_measured": False}
    out = run([sys.executable, str(tool), str(jsonl_path)])
    report = json.loads(out.stdout)
    assert report["source_kind"] == "jsonl" and report["rows"] == 10
    md = run([sys.executable, str(tool), "--markdown", str(gl_path)]).stdout
    assert "D4" in md and "NOT measured" in md
    # Negative control: a report with hardware timers claimed must be rejected.
    bad = json.loads(gl_path.read_text(encoding="utf-8"))
    bad["evidence"]["hardware_timers"] = 1
    bad_path = gl_path.parent / "bad_census.json"
    bad_path.write_text(json.dumps(bad), encoding="utf-8")
    result = subprocess.run([sys.executable, str(tool), str(bad_path)],
                            text=True, capture_output=True)
    assert result.returncode == 2, result.stdout + result.stderr


def main():
    tmp = Path(tempfile.mkdtemp(prefix="p3-pass-census-", dir="/tmp/opencode"))
    try:
        summary_path, mock_path, jsonl_path = build_mock(tmp)
        gl_path = build_and_run_real_gles(tmp)
        check_tool(summary_path, mock_path, jsonl_path, gl_path)
        print("PASS: phase3 pass census mock exact counters/order/reset/off, "
              "compositor ActiveTexture hygiene, real GLES census and report tool")
    finally:
        if os.environ.get("RGDS_P3_PASS_KEEP_TMP") != "1":
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
