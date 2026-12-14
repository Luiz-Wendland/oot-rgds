#!/usr/bin/env python3
"""Real source graph plus mutations; no donor checkout or toolchain needed."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_architecture_gate import ArchitectureError, includes, read_sources, verify

def mutate(sources, path, addition, expected):
    changed=dict(sources)
    changed[path]+=addition
    try:
        verify(changed)
    except ArchitectureError as exc:
        assert expected in str(exc),(expected,str(exc))
    else:
        raise AssertionError("accepted forbidden architecture mutation: "+path)

def main():
    sources=read_sources()
    report=verify(sources)
    assert report["policy_roots"]>=30
    assert includes('/* #include "bad.h" */\n// #include "bad.h"\n#include "ok.h"\n')==["ok.h"]
    assert includes('# include \\\n "ok.h"\n')==["ok.h"]
    mutate(sources,"port/rgds_render_targets.h",'\n#include "rgds_replay_record.h"\n',"render-targets forbidden dependency")
    mutate(sources,"port/rgds_target_types.h",'\n#include "rgds_replay_record.h"\n',"target-types forbidden dependency")
    mutate(sources,"port/native_arena.c",'\n#include <unistd.h>\n',"arena forbidden external header")
    mutate(sources,"port/rgds_shader_source.h",'\n#include <SDL.h>\n',"shader-source forbidden external header")
    mutate(sources,"port/gfx_rgds_gles.c",'\n#if 0\n#include "rgds_material_key_lab.h"\n#endif\n',"lab dependency in production")
    mutate(sources,"port/rgds_replay_record.c",'\n#include "rgds_texture_resources.c"\n',"implementation included")
    # Self-edge in a leaf that is already permitted by its own policy.
    mutate(sources,"port/native_arena.h",'\n#include "native_arena.h"\n',"include cycle")
    missing=dict(sources);del missing["port/native_vrom_lookup.c"]
    try:
        verify(missing)
    except ArchitectureError as exc:
        assert "missing architecture root" in str(exc)
    else:
        raise AssertionError("accepted missing owner")
    print("PASS: real architecture graph and eight rejected boundary/cycle/missing-owner mutations")

if __name__=="__main__":
    main()
