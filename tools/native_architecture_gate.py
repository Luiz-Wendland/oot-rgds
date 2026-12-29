#!/usr/bin/env python3
"""Static include boundaries for the native monolith.

This checks literal source/header dependencies, including inactive
preprocessor branches. It is not a C parser, linker call graph, proof
of ownership at runtime, or audit of the external donor's headers.
"""
import argparse
from collections import deque
import json
from pathlib import Path
import posixpath
import re

ROOT = Path(__file__).resolve().parents[1]
TOKEN = re.compile(r'/\*[\s\S]*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^>"\n]+)[>"]', re.M)

class ArchitectureError(ValueError):
    pass

def require(condition, message):
    if not condition:
        raise ArchitectureError(message)

def read_sources(root=ROOT):
    # Track all platform C/header files and checked-in ABI
    # contracts. Generated/third-party donor code is outside this graph.
    return {p.relative_to(root).as_posix(): p.read_text()
            for directory in ("port", "contracts")
            for p in sorted((root/directory).rglob("*"))
            if p.is_file() and p.suffix in (".c",".h")}

def includes(source):
    source = source.replace("\\\n","")
    def replace(m):
        token=m.group(0)
        if token.startswith(("//","/*")):
            return " " + "\n"*token.count("\n")
        return token
    return [name for _,name in INCLUDE.findall(TOKEN.sub(replace,source))]

def build_graph(sources):
    graph, external = {}, {}
    for path, source in sorted(sources.items()):
        edges, ext = set(), set()
        for name in includes(source):
            candidates = [posixpath.normpath(posixpath.join(posixpath.dirname(path),name)),
                          posixpath.normpath("port/"+name),
                          posixpath.normpath("contracts/"+name)]
            hit = next((candidate for candidate in candidates if candidate in sources),None)
            (edges if hit else ext).add(hit or name)
        graph[path] = sorted(edges)
        external[path] = sorted(ext)
    return graph,external

def reachable(graph, root):
    paths = {root:[root]}
    queue=deque([root])
    while queue:
        parent=queue.popleft()
        for child in graph[parent]:
            if child not in paths:
                paths[child]=paths[parent]+[child]
                queue.append(child)
    return paths

def no_cycle(graph, root):
    visiting,done=set(),set()
    def visit(node, chain):
        require(node not in visiting,"include cycle: "+" -> ".join(chain+[node]))
        if node in done:
            return
        visiting.add(node)
        for child in graph[node]:
            visit(child,chain+[node])
        visiting.remove(node);done.add(node)
    visit(root,[])

def ports(names):
    return {"port/"+name for name in names.split()}

ABI = ports("gfx_rgds_gles.h p2r_stall.h") | {
    "contracts/gfx_cc.h", "contracts/gfx_rendering_api.h"}
GL = ABI | ports("gl_dispatch.h")
SHADER = ABI | ports("rgds_shader_source.h rgds_cc9_analysis.h")
PROGRAM = GL | SHADER | ports("rgds_shader_program.h")
REGISTER = PROGRAM | ports("rgds_register_state.h")
TARGET_TYPE = GL | ports("rgds_target_types.h")
DRAW = REGISTER | TARGET_TYPE | ports("rgds_draw_state.h")
TEXTURE = GL | ports("rgds_texture_resources.h")
RECORD = REGISTER | TEXTURE | ports(
    "rgds_replay_record.h rgds_replay_vertices.h rgds_batch_census.h rgds_alpha_proof.h")
CLOCK = ports("frame_clock.h p2r_stall.h")
COMPOSE = GL | CLOCK | ports("rgds_compositor.h panel_frame.h panel_frame.h perf_overlay.h")
STD = set("assert.h stddef.h stdint.h stdbool.h limits.h stdlib.h string.h stdarg.h stdio.h math.h".split())

# Small, deliberate contracts for extracted owners, not a frozen list
# of every file's direct includes. Each allows its existing interface
# family, but rejects a newly reachable unrelated owner or dependency.
# For CPU-only leaves, also reject OS/graphics/external donor headers.
INPUT_OS = STD | set("dirent.h errno.h fcntl.h linux/input.h sys/ioctl.h time.h unistd.h".split())
PAD = ports("banana_hotkeys.h banana_physical_input.h")
POLICIES = [
    ("platform-abi","native_platform_abi.h native_audio_commands.h",set(),{"ultra64/abi.h","ultra64/R4300.h","ultra64/convert.h","port_interp.h"}),
    ("s2dex","abi/ultra64/gs2dex.h",set(),set()),
    ("title-sky","native_title.h native_sky.h",set(),{"console_logo_state.h","gfx.h","sram.h"}),
    ("game-includes","abi/segment_symbols.h abi/segmented_address.h abi/port_minimap.h abi/freestanding/stdint.h",
     set(),STD|{"ultra64/ultratypes.h","versions.h","3ds_segment_consts.h","ultra64.h","stdint-gcc.h","interface.h"}),
    ("frame-record","native_frame_record.h",set(),{"gfx_pc.h"}),
    ("donor-paths","native_donor_paths.h",set(),{"color.h","segmented_address.h"}),
    ("matrix","native_matrix.c",set(),{"ultra64.h"}),
    ("scheduler","native_scheduler.c",set(),{"ultra64.h","sched.h"}),
    ("disk-probe","native_retail_dd.c",set(),{"ultra64.h","n64dd.h"}),
    ("audio-heap","native_audio_heap.c abi/buffers.h",set(),{"ultra64/ultratypes.h","alignment.h","buffers.h","gfx.h","ultra64.h"}),
    ("room-jpeg","native_room_jpeg.c",ports("native_texture_order.h"),STD),
    ("combiner-abi","abi/gfx_cc.h",set(),STD),
    ("cpu-depth","native_depth.c",set(),STD),
    ("system-memory","native_syscfb.c native_system_arena.c",ports("native_lowmem.h"),STD|{"sys_cfb.h","libc64/malloc.h"}),
    ("audio-tables","abi/audio.h native_samplebank_table.c native_sequence_table.c native_soundfont_table.c",set(),
     set("audio.h attributes.h versions.h rgds_audio_constants.h tables/sequence_table.h assets/audio/samplebank_table.h assets/audio/soundfont_table.h".split())),
    ("audio-load","native_audio.c native_audio.h native_audio_thread.h",ports("font64_cache.h font64.h"),
     STD|{"alignment.h","array_count.h","ultra64.h","audio.h"}),
    ("material","rgds_material.h",ABI,STD|{"PR/gbi.h"}),
    ("texture-key","rgds_texture_key.h",set(),STD|{"PR/gbi.h"}),
    ("cc-key","rgds_cc_key.h",{"contracts/gfx_cc.h"},STD|{"PR/gbi.h"}),
    ("scene","native_scene.c native_scene_bind.h native_scene_commands.h",ports("native_scene_bounds.h native_cutscene.h"),
     set("cutscene.h object.h play_state.h scene.h avoid_ub.h array_count.h versions.h segmented_address.h save.h".split())),
    ("room","native_room.c native_room_bind.h",ports("native_scene_bounds.h"),{"save.h","segmented_address.h","regs.h","ultra64/gs2dex.h","room.h","object.h","play_state.h"}),
    ("camera","native_camera.c native_camera.h native_camera_bind.h native_camera_normal1.c native_camera_unique1.c native_camera_drift.c native_camera_surface_bind.c camera-table-types.h",
     ports("rgds_surface_blend.h"),
     STD|{"camera.h","olib.h","play_state.h","save.h","player.h","attributes.h","ultra64.h","z_lib.h","regs.h","libc64/qrand.h"}),
    ("slot-io","native_slot_io.h native_slot_io.c",ports("native_save_session.h native_sram.h"),STD|set("save.h sram.h ss_sram.h file_select_state.h".split())),
    ("save-session","native_save_session.c native_save_session.h",ports("native_sram.h"),
     set("array_count.h play_state.h player.h save.h sram.h".split())),
    ("native-os","native_os.c",set(),STD|set("ultra64.h padmgr.h audiomgr.h audio.h regs.h".split())),
    ("native-graph","native_graph.c",ports("native_save_session.h"),
     set("game.h gfx.h play_state.h z_game_dlftbls.h fault.h libc64/malloc.h libu64/runtime.h".split())),
    ("panel-state","native_panel_state.c",{"contracts/port_minimap.h"},
     STD|set("save.h inventory.h interface.h dma.h segment_symbols.h".split())),
    ("map-upper","native_map_upper_bind.c native_map_upper_bind.h",
     ports("rgds_fix_rules.h")|{"contracts/port_minimap.h"},
     STD|set("gfx.h gfx_setupdl.h controller.h map.h printf.h regs.h sfx.h play_state.h player.h save.h".split())),
    ("font","native_font.c",ports("native_messages.h"),
     set("dma.h font.h kanread.h message.h message_data_static.h segment_symbols.h".split())),
    ("gerudo","native_gerudo.h",ports("rgds_settings.h"),STD|set("play_state.h animation.h gfx.h assets/objects/object_geldb/object_geldb.h".split())),
    ("gameplay","native_gameplay.c native_silver_bind.h native_dampe.h native_actor_flags.h native_motion.h native_animation_dma.h",ports("rgds_settings.h rgds_fix_rules.h"),
     STD|set("ultra64.h audio.h overlays/actors/ovl_En_G_Switch/z_en_g_switch.h z_en_item00.h ocarina.h play_state.h z_math.h dma.h segment_symbols.h actor.h animation.h sfx.h z_lib.h overlays/actors/ovl_En_Kz/z_en_kz.h save.h inventory.h".split())),
    ("dialogue","native_dialogue.c native_dialogue.h",ports("native_messages.h rgds_settings.h"),
     STD|{"message.h","message_data_static.h"}),
    ("message-load","native_message_load.c native_message_bind.h",ports("native_dialogue.h native_messages.h"),
     {"message.h","message_data_static.h","play_state.h"}),
    ("kaleido-policy","rgds_kaleido_policy.h",set(),STD),
    ("kaleido","native_kaleido.c native_kaleido.h native_kaleido_preview_adapter.c native_kaleido_preview_bind.h",
     ports("rgds_kaleido_policy.h rgds_settings.h native_sram.h"),
     STD|set("gfx.h prerender.h play_state.h save.h sfx.h sram.h regs.h".split())),
    ("water-spawn","native_water_spawn.c native_water_spawn.h",ports("rgds_fix_rules.h rgds_settings.h"),
     STD|{"play_state.h","player.h","overlays/actors/ovl_En_Encount1/z_en_encount1.h","printf.h","rand.h","terminal.h","translation.h","z_lib.h","save.h"}),
    ("play-hud","native_play_hud.c native_play_hud.h",set(),
     set("sfx.h audio.h play_state.h player.h save.h inventory.h".split())),
    ("play-load","native_play_load.c native_play_bind.h",ports("native_scene_bounds.h"),
     {"dma.h","play_state.h","object.h"}),
    ("clip","rgds_clip.h",set(),STD),
    ("pose","rgds_pose.h",ports("rgds_clip.h"),STD),
    ("mote-trace","rgds_mote_trace.h",set(),STD),
    ("soundfont","native_soundfont.c native_soundfont.h",ports("font64.h font64_cache.h"),STD|{"audio.h","array_count.h"}),
    ("cutscene","native_cutscene.c native_cutscene.h",set(),
     set("cutscene.h play_state.h controller.h memory_utils.h quake.h sequence.h audio.h cutscene_flags.h save.h message.h camera.h player.h one_point_cutscene.h".split())),
    ("dma","native_dma.c",ports("native_cartridge.h native_sram.h"),{"ultra64.h","dma.h"}),
    ("tmem","rgds_tmem.h",ports("native_texture_order.h"),STD),
    ("display","platform_display.c platform_display.h platform_display_types.h",
     GL|ports("panel_frame.h panel_frame.h rgds_gpu_timer.h p3_kms.h p3_present.h perf_overlay.h frame_clock.h"),STD|{"SDL.h","time.h"}),
    ("gpu-timer","rgds_gpu_timer.h",set(),STD),
    ("lifecycle","platform_lifecycle.c platform_lifecycle.h",set(),INPUT_OS|{"signal.h"}),
    ("controller","platform_controller.c platform_controller.h",
     PAD|ports("banana_input_remap.h rgds_settings.h"),STD|{"SDL.h"}),
    ("evdev","platform_evdev.c platform_evdev.h",PAD|ports("platform_controller.h"),INPUT_OS|{"SDL.h"}),
    ("runtime-audio","runtime_audio.c runtime_audio.h",
     ports("audio_pump_clock.h banana_platform.h native_diag.h p2r_stall.h platform_display_types.h")
     |{"contracts/gfx_window_manager_api.h"},STD),
    ("cartridge","native_cartridge.c native_cartridge.h",set(),STD),
    ("sram","native_sram.c native_sram.h",ports("rgds_autosave.h"),STD),
    ("arena","native_arena.c native_arena.h",set(),STD),
    ("vrom-lookup","native_vrom_lookup.c native_vrom_lookup.h",set(),STD),
    ("asset-auth","native_external_auth.c native_external_auth.h",set(),STD),
    ("asset-restore","native_external_load.c native_external_load.h",set(),STD),
    ("asset-file","native_external_file.c native_external_file.h",
     ports("native_external_auth.h native_external_load.h"),STD|{"errno.h","fcntl.h","sys/stat.h","unistd.h"}),
    ("platform-identity","platform_identity.c platform_identity.h",ports("banana_physical_input.h"),STD),
    ("scheduler-clock","frame_clock.c frame_clock.h",CLOCK,STD),
    ("shader-source","rgds_shader_source.c rgds_shader_source.h rgds_cc9_analysis.h",SHADER,STD),
    ("alpha-proof","rgds_alpha_proof.h",SHADER,STD),
    ("shader-index","rgds_shader_index.h",set(),STD),
    ("shader-pool","rgds_shader_pool.h",PROGRAM|ports("rgds_shader_index.h"),STD),
    ("register-state","rgds_register_state.h",PROGRAM,STD),
    ("target-types","rgds_target_types.h",ports("gl_dispatch.h"),STD),
    ("draw-state","rgds_draw_state.h",DRAW,STD),
    ("texture-resources","rgds_texture_resources.c rgds_texture_resources.h",TEXTURE,STD),
    ("replay-record","rgds_replay_record.c rgds_replay_record.h",RECORD,STD),
    ("replay-state","rgds_replay_state.c rgds_replay_state.h",RECORD|DRAW|ports("rgds_shader_index.h"),STD),
    ("render-targets","rgds_render_targets.c rgds_render_targets.h",TARGET_TYPE,STD),
    ("compositor","rgds_compositor.c rgds_compositor.h",COMPOSE,STD),
]

def verify(sources):
    graph,external=build_graph(sources)
    labs={p for p in graph if p.startswith("port/") and p.endswith("_lab.h")}
    for lab in ports("rgds_alpha_pass_lab.h rgds_material_key_lab.h"):
        require(lab in labs,"missing quarantined lab: "+lab)
    for root in graph:
        if not root.startswith("port/") or root in labs:
            continue
        for node,chain in reachable(graph,root).items():
            require(node not in labs,"lab dependency in production: "+" -> ".join(chain))
            require(not (node!=root and node.endswith(".c")),"implementation included: "+" -> ".join(chain))
    results=[]
    for name,roots,allowed,ext_allowed in POLICIES:
        roots=ports(roots)
        for root in sorted(roots):
            require(root in graph,"missing architecture root: "+root)
            paths=reachable(graph,root)
            for node,chain in paths.items():
                require(node in allowed|roots,
                        name+" forbidden dependency: "+" -> ".join(chain))
                for header in external[node]:
                    require(header in ext_allowed,
                            name+" forbidden external header: "+" -> ".join(chain+[header]))
            no_cycle(graph,root)
            results.append({"policy":name,"root":root,"reachable":sorted(paths)})
    return {"schema":1,"scope":"top-level port and tracked contracts; literal includes, all branches",
            "files":len(graph),"local_edges":sum(map(len,graph.values())),
            "policy_roots":len(results),"quarantined_labs":sorted(labs),
            "policies":results,"dependencies":graph,"unresolved_or_system_headers":external,
            "limits":["Does not resolve donor/generated includes or macro-generated includes.",
                      "Does not prove symbol-level coupling, runtime ownership or physical performance."]}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",type=Path)
    args=p.parse_args()
    new_patches=sorted(p.relative_to(ROOT).as_posix() for folder in ("port","patches","tools")
                       for p in (ROOT/folder).rglob("*.patch"))
    require(not new_patches,"unexpected patch delivery inputs; review native ownership: "+str(new_patches))
    report=verify(read_sources())
    if args.output:
        args.output.parent.mkdir(parents=True,exist_ok=True)
        args.output.write_text(json.dumps(report,indent=2,sort_keys=True)+"\n")
    print("PASS: architecture boundaries: %d files, %d local edges, %d checked roots, %d isolated labs"%
          (report["files"],report["local_edges"],report["policy_roots"],len(report["quarantined_labs"])))

if __name__=="__main__":
    main()
