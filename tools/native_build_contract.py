#!/usr/bin/env python3
"""P7b: verify actual Make source/object censuses and the linked native boundary.

No build or payload generation here. The noncompiled mode invokes only
Make manifest targets. Compiled mode consumes private build metadata and
emits structural counts, not ELF bytes, addresses, assets or local paths.
"""
import argparse
import json
import shlex
import subprocess
import tempfile
from pathlib import Path
from elfmini import Elf

ROOT=Path(__file__).resolve().parents[1]
DONOR_PATHS=set("""
src/code/z_map_exp.c
src/code/z_map_mark.c
src/code/z_player_lib.c
src/code/z_vr_box_draw.c
src/code/main.c
src/code/graph.c
port/src/ultra_shims2.c
src/audio/game/general.c
src/audio/internal/os.c
src/audio/internal/playback.c
src/audio/internal/seqplayer.c
src/code/game.c
src/code/sys_matrix.c
src/code/z_effect_soft_sprite.c
src/code/z_kaleido_setup.c
src/code/z_skin_matrix.c
src/code/z_view.c
src/libultra/gu/cosf.c
src/libultra/gu/sinf.c
""".split())
AUDIO_TABLES={"native_samplebank_table","native_sequence_table","native_soundfont_table"}
GAME_LOCAL={"native_slot_io","native_os","native_graph","native_panel_state","native_font","native_gameplay"}|AUDIO_TABLES|set("native_matrix native_retail_dd native_audio_heap native_scheduler".split())|{"native_system_arena","native_syscfb","native_dma","native_cutscene","native_soundfont","native_play_hud","native_play_load","native_dialogue","native_message_load","native_kaleido","native_kaleido_preview_adapter","native_save_session","native_camera","native_camera_normal1","native_camera_unique1","native_camera_drift","native_camera_surface_bind","native_room","native_scene","native_audio","native_water_spawn","native_map_upper_bind"}
PLAN_ONLY=set("native_vrom native_vrom_lookup native_texture_order native_messages".split())
NATIVE_ONLY=set(("native_room_jpeg native_depth banana_game_loop runtime_capture runtime_audio runtime_telemetry banana_main "
    "native_cartridge native_sram native_lowmem native_arena font64 font64_cache native_printf native_diag native_external_boot "
    "native_external_auth native_external_file native_external_load").split())
DONOR_HOST=set("port/src/gfx/gfx_pc.c port/src/overlay_statics.c".split())
FUNCTIONS=set(("""
PortRgds_LowInit PortRgds_LowShutdown PortRgds_LowAlloc PortRgds_LowRealloc PortRgds_LowFree PortRgds_LowStats
PortRgds_TextureSwizzle PortRgds_ForgetTextureRange PortRgds_TrackTextureCopy
PortRgds_MappedFileBase PortRgds_CopyMappedVrom
PortRgds_MessageSpan PortRgds_CopyMessage PortRgds_MessageFault
PortRgds_ExternalBootRequired PortRgds_ExternalBoot
PortRgds_RunUpdate PortRgds_ShouldQuit PortRgds_ExitStatus PortRgds_MonotonicNs
PortRgds_RequestPreview PortRgds_RequestFrame5551 PortRgds_ResetGameUI
PortRgds_AutosavePlatformBlocked PortRgds_AutosaveSchedule PortRgds_AutosaveComplete
PortRgds_BadTransition PortRgds_AudioRangeOk PortRgds_BadAudioTask PortRgds_SceneFault
PortRgds_SramLoad PortRgds_SramCommit PortRgds_HudSessionBegin PortRgds_HudSessionEnd
PortInput_GetPad Port3ds_AudioInit Port3ds_AudioReady Port3ds_AudioSubmit Port3ds_AudioSubmitAi
Port3ds_AudioQueuedFrames Port3ds_AudioTaskRun Port3ds_AudioTaskWait
Port3ds_RequestDepth Port3ds_GetDepth
""").split())
TABLES={"gfx_rgds_gles_api":160,"gfx_rgds_window_api":64}
REQUIRED_HEADERS={
    "native_matrix":("include/ultra64.h",),
    "native_scheduler":("include/sched.h",),
    "native_audio_heap":(ROOT/"port/abi/buffers.h",),
    "native_os":("include/ultra64.h","include/padmgr.h","include/audiomgr.h"),
    "native_graph":("include/game.h","include/z_game_dlftbls.h"),
    "native_panel_state":(ROOT/"port/abi/port_minimap.h","include/save.h","include/interface.h"),
    "native_font":("include/font.h","include/kanread.h"),
    "native_gameplay":("include/actor.h","include/animation.h"),
    "native_retail_dd":("include/n64dd.h",),
    "native_system_arena":("include/libc64/malloc.h",),
    "native_syscfb":("include/sys_cfb.h",),
    **{m:("include/audio.h",) for m in AUDIO_TABLES},
    "native_cutscene":("include/cutscene.h","include/play_state.h"),
    "native_soundfont":("include/audio.h",),
    "native_play_hud":("include/play_state.h","include/player.h","include/inventory.h"),
    "native_play_load":("include/dma.h","include/play_state.h",ROOT/"port/native_scene_bounds.h"),
    "native_dialogue":("include/message.h","include/message_data_static.h"),
    "native_message_load":("include/message.h","include/message_data_static.h","include/play_state.h",ROOT/"port/native_dialogue.h"),
    "native_kaleido":("include/play_state.h","include/save.h","include/sfx.h","include/sram.h","include/regs.h"),
    "native_kaleido_preview_adapter":("include/gfx.h","include/prerender.h"),
    "native_slot_io":("include/save.h","include/sram.h","include/ss_sram.h"),
    "native_save_session":("include/play_state.h","include/sram.h","include/save.h"),
    "native_camera":("include/play_state.h","include/camera.h","include/olib.h"),
    "native_camera_normal1":("include/play_state.h","include/camera.h","include/olib.h","include/save.h","include/player.h"),
    "native_camera_unique1":("include/play_state.h","include/camera.h","include/olib.h","include/player.h"),
    "native_camera_drift":("include/camera.h","include/olib.h"),
    "native_camera_surface_bind":("include/camera.h","include/play_state.h"),
    "native_scene":("include/play_state.h","include/scene.h","include/object.h"),
    "native_room":("include/play_state.h","include/room.h","include/object.h"),
    "native_audio":("include/audio.h",),
    "native_map_upper_bind":(ROOT/"port/abi/port_minimap.h","include/play_state.h","include/map.h","include/save.h"),
    "native_dma":("include/dma.h","include/ultra64.h"),
    "native_water_spawn":("include/play_state.h","include/player.h","src/overlays/actors/ovl_En_Encount1/z_en_encount1.h",ROOT/"port/rgds_fix_rules.h",ROOT/"port/rgds_settings.h"),
    "gfx_rgds_gles":("port/src/gfx/gfx_rendering_api.h",ROOT/"port/abi/gfx_cc.h"),
    "banana_platform":("port/src/gfx/gfx_window_manager_api.h",),
    "rgds_panel":(ROOT/"port/abi/port_minimap.h",),
}

class ContractError(ValueError):
    pass

def require(ok,message):
    if not ok:
        raise ContractError(message)

def rows(raw):
    result=raw.splitlines()
    require(bool(result),"empty manifest")
    require(all(x and x.strip()==x and not any(c.isspace() for c in x) for x in result),
            "malformed manifest row")
    require(len(result)==len(set(result)),"duplicate manifest row")
    return result

def census(root, donor, cc, plan, romfree, target):
    args=["make","-s","--no-print-directory","-C",str(donor),"-f",str(root/"Makefile.native"),
          "CC="+cc,"RGDS_ASSET_PLAN="+(str(plan) if plan else ""),"RGDS_ROMFREE="+str(int(romfree)),target]
    return rows(subprocess.check_output(args,text=True))

def local_modules(host):
    modules=set()
    for p in host:
        if p.startswith("native/") and p.endswith(".c") and p.count("/")==1:
            modules.add(Path(p).stem)
    require(set(host)==DONOR_HOST|{"native/"+m+".c" for m in modules},"unexpected native host source")
    return modules

def verify_inventory(available,host,base,repacked,portable):
    base,repacked,portable=map(local_modules,(base,repacked,portable))
    require(PLAN_ONLY<=available and NATIVE_ONLY<=available,"declared module missing from source")
    require(base==available-PLAN_ONLY,"base native inventory differs from source")
    require(repacked==portable==available,"planned native inventory differs from source")
    require(set(host)=={"port/"+m+".c" for m in available-PLAN_ONLY-NATIVE_ONLY},
            "host archive inventory differs from source ownership")
    return {"port_c_units":len(available),"host_archive_units":len(host),
            "native_base_units":len(base),"native_planned_units":len(portable),
            "plan_only_units":sorted(PLAN_ONLY),"native_only_units":sorted(NATIVE_ONLY),
            "modules":sorted(available)}

def expected_objects(game,host):
    prefix="build/rgds-romfree/"
    require(not set(game)&set(host),"game/host source overlap")
    require(all(x.endswith(".c") and (not x.startswith("native/") or x in {"native/"+m+".c" for m in GAME_LOCAL}) for x in game),"unexpected game source")
    result={prefix+x[:-2]+".o" for x in game+host}
    result|={prefix+"native/port_version.o",prefix+"native/native_vrom_map.o"}
    return result

def validate_objects(expected,actual):
    require(set(actual)==expected,"compiled object manifest differs from Make source census")
    require(len(actual)==len(expected),"duplicate compiled object")

def dep_paths(raw,donor):
    # GCC -MMD -MP: first rule is the target/dependency list; following
    # empty rules are header-removal guards, not independent build inputs.
    rule=raw.replace("\\\n"," ").splitlines()[0]
    left,sep,right=rule.partition(":")
    require(sep and bool(left.strip()) and bool(right.strip()),"malformed object dependency rule")
    def resolved(value):
        return (donor/Path(value)).resolve()
    return [resolved(x) for x in shlex.split(left)],{resolved(x) for x in shlex.split(right)}

def check_dependency(raw,root,donor,obj,source,required=()):
    targets,deps=dep_paths(raw,donor)
    require(targets==[obj.resolve()],"dependency target differs from object")
    require(source.resolve() in deps,"dependency source differs from owner")
    require(not any(p.is_relative_to(root/"contracts") for p in deps),
            "fixture contract header entered native target compilation")
    require(all((donor/p).resolve() in deps for p in required),"missing actual donor ABI header")
    return len(deps)

def check_bridge_symbols(symbols):
    by_name={}
    required=FUNCTIONS|set(TABLES)|{"gPortVersion","gRgdsBuildIdentity"}
    for name,value,size,kind,bind,index in symbols:
        if name not in required or bind not in (1,2) or not 0<index<0xff00:
            continue
        require(name not in by_name,"duplicate bridge symbol: "+name)
        by_name[name]=(size,kind)
    require(set(by_name)==required,"missing linked bridge symbols: "+", ".join(sorted(required-set(by_name))))
    for name in FUNCTIONS:
        size,kind=by_name[name]
        require(kind==2 and size>0,"non-function/empty bridge: "+name)
    for name,size in TABLES.items():
        require(by_name[name]==(size,1),"linked ABI table extent/type differs: "+name)
    for name in ("gPortVersion","gRgdsBuildIdentity"):
        size,kind=by_name[name]
        require(kind==1 and size>0,"invalid build identity symbol: "+name)
    return {"functions":len(FUNCTIONS),"tables":TABLES,"identity_symbols":2}

def compiled_report(root,donor,available,expected):
    build=donor/"build/rgds-romfree"
    manifest=build/"player/code-objects.txt"
    validate_objects(expected,rows(manifest.read_text()))
    for unit,native,original in (
            ("audio/internal/seqplayer","rgds_audio_mix_player","Audio_SequencePlayerProcessSound"),
            ("audio/internal/playback","rgds_audio_envelope","Audio_AdsrUpdate"),
            ("audio/internal/thread","rgds_audio_recv_mesg","osRecvMesg"),
            ("code/z_skelanime","PortRgds_MappedFileBase",None),
            ("overlays/actors/ovl_En_Kakasi2/z_en_kakasi2","PortRgds_InstantScarecrowEnabled",None),
            ("overlays/actors/ovl_Obj_Oshihiki/z_obj_oshihiki","PortRgds_FastBlockPushEnabled",None),
            ("overlays/actors/ovl_En_Ge3/z_en_ge3","PortRgds_FixGerudoClothesEnabled",None),
            ("code/z_en_item00","rgds_dampe_update",None),
            ("overlays/actors/ovl_En_Tk/z_en_tk","rgds_dampe_update",None),
            ("code/z_sram","rgds_slot_io","SsSram_ReadWrite"),
            ("code/main","rgds_runtime_init","Runtime_Init"),
            ("code/z_lifemeter","rgds_health_sound","Sfx_PlaySfxCentered"),
            ("overlays/actors/ovl_En_Kz/z_en_kz","rgds_king_move","Actor_MoveXZGravity"),
            ("overlays/actors/ovl_En_Du/z_en_du","rgds_dance_animation","Animation_ChangeByInfo"),
            ("overlays/actors/ovl_Obj_Switch/z_obj_switch","rgds_switch_focus","Actor_SetFocus"),
            ("overlays/actors/ovl_En_Zo/z_en_zo","PortRgds_FixZoraHintEnabled",None),
            ("overlays/actors/ovl_En_Dnt_Demo/z_en_dnt_demo","PortRgds_FixDekuNutUpgradeEnabled",None)):
        consumer=Elf(build/"src"/(unit+".o"))
        imports={s[0] for s in consumer.symbols() if s[5]==0}
        require(native in imports and original not in imports,"incorrect service binding: "+unit)
    for unit,entry in (("native/native_graph","Graph_ThreadEntry"),
                       ("native/native_gameplay","EnGSwitch_SilverRupeeTracker"),
                       ("src/overlays/actors/ovl_En_G_Switch/z_en_g_switch","rgds_silver_count"),
                       ("native/native_slot_io","Sram_OpenSave"),
                       ("native/native_slot_io","Sram_EraseSave"),
                       ("src/code/z_sram","rgds_load_slot"),
                       ("src/code/z_sram","rgds_erase_slot"),
                       ("src/code/graph","Graph_DonorThreadEntry")):
        definitions={s[0] for s in Elf(build/(unit+".o")).symbols() if s[5] and s[3]==2}
        require(entry in definitions,"missing definition of "+entry+" in "+unit)
    for name in ("Room_SetupFirstRoom", "Room_RequestNewRoom", "Room_DecodeJpeg", "Room_DrawBackground2D"):
        for unit,binding in (("src/code/z_room",2),("native/native_room",1)):
            require(any(s[0]==name and s[5] and s[3]==2 and s[4]==binding
                        for s in Elf(build/(unit+".o")).symbols()), "incorrect room binding: "+unit+":"+name)
    for unit,binding in (("src/code/z_scene",2),("native/native_scene",1)):
        names={s[0] for s in Elf(build/(unit+".o")).symbols() if s[5] and s[3]==2 and s[4]==binding}
        require(set("Object_SpawnPersistent Object_InitContext Object_UpdateEntries Object_IsLoaded func_800981B8 func_800982FC Scene_ExecuteCommands Scene_CommandObjectList Scene_CommandCutsceneData".split()) <= names,"incorrect scene binding: "+unit)
    for unit,binding in (("src/audio/internal/thread",2),("native/native_audio",1)):
        names={s[0] for s in Elf(build/(unit+".o")).symbols() if s[5] and s[3]==2 and s[4]==binding}
        require(set("AudioThread_QueueCmd AudioThread_QueueCmdF32 AudioThread_QueueCmdS32 AudioThread_QueueCmdS8 AudioThread_QueueCmdU16".split()) <= names,
                "incorrect audio command binding: "+unit)
    for unit,binding in (("src/overlays/actors/ovl_En_Encount1/z_en_encount1",2),("native/native_water_spawn",1)):
        require(any(s[0]=="EnEncount1_SpawnStalchildOrWolfos" and s[5] and s[3]==2 and s[4]==binding
                    for s in Elf(build/(unit+".o")).symbols()),
                "incorrect water spawn binding: "+unit)
    for unit,binding in (("src/code/z_map_exp",2),("native/native_map_upper_bind",1)):
        require(any(s[0]=="Minimap_Draw" and s[5] and s[3]==2 and s[4]==binding
                    for s in Elf(build/(unit+".o")).symbols()),
                "incorrect map upper binding: "+unit+":Minimap_Draw")
    for unit,binding in (("src/code/z_message",2),("native/native_message_load",1)):
        names={s[0] for s in Elf(build/(unit+".o")).symbols() if s[5] and s[3]==2 and s[4]==binding}
        require(set("Message_FindMessageJPN Message_FindMessageNES Message_FindCreditsMessage".split()) <= names,
                "incorrect message lookup binding: "+unit)
    for unit,binding in (("src/code/z_play",2),("native/native_play_load",1)):
        require(any(s[0]=="Play_LoadFile" and s[5] and s[3]==2 and s[4]==binding
                    for s in Elf(build/(unit+".o")).symbols()),
                "incorrect play load binding: "+unit+":Play_LoadFile")
    for unit,binding in (("src/overlays/misc/ovl_kaleido_scope/z_kaleido_scope",2),("native/native_kaleido_preview_adapter",1)):
        require(any(s[0]=="KaleidoScope_ProcessPlayerPreRender" and s[5] and s[3]==2 and s[4]==binding
                    for s in Elf(build/(unit+".o")).symbols()),
                "incorrect kaleido preview binding: "+unit)
    thread_obj=build/"src/audio/internal/thread.o"
    targets,deps=dep_paths(thread_obj.with_suffix(".d").read_text(),donor)
    require(targets==[thread_obj.resolve()] and (root/"port/native_audio_thread.h").resolve() in deps,
            "missing audio thread force include")
    water_obj=build/"src/overlays/actors/ovl_En_Encount1/z_en_encount1.o"
    targets,deps=dep_paths(water_obj.with_suffix(".d").read_text(),donor)
    require(targets==[water_obj.resolve()] and (root/"port/native_water_spawn.h").resolve() in deps,
            "missing water spawn force include")
    selector=(root/"port/native_donor_paths.h").resolve()
    for name in DONOR_PATHS | DONOR_HOST:
        obj=build/Path(name).with_suffix(".o")
        targets,deps=dep_paths(obj.with_suffix(".d").read_text(),donor)
        require(targets==[obj.resolve()] and (selector in deps)==(name in DONOR_PATHS),
                "donor compatibility selector mismatch: "+name)
    dep_counts={}
    for name in sorted(available):
        obj=build/"native"/(name+".o")
        elf=Elf(obj)
        require(elf.bits==64 and elf.e=="<" and elf.data[16:20]==b"\x01\x00\xb7\x00",
                "not an AArch64 relocatable object: "+name)
        dep_counts[name]=check_dependency(obj.with_suffix(".d").read_text(),root,donor,obj,
                                          root/"port"/(name+".c"),REQUIRED_HEADERS.get(name,()))
    # These are generated inputs with deliberately different producers.
    for name,source in (("port_version",build/"generated/rgds_build_stamp.c"),):
        obj=build/"native"/(name+".o")
        dep_counts[name]=check_dependency(obj.with_suffix(".d").read_text(),root,donor,obj,source)
    runtime=Elf(build/"player/runtime.fixed")
    require(runtime.bits==64 and runtime.e=="<" and runtime.data[16:20]==b"\x02\x00\xb7\x00",
            "not a linked AArch64 ET_EXEC")
    return {"code_objects":len(expected),"checked_native_dependencies":dep_counts,
            "linked_bridge":check_bridge_symbols(runtime.symbols())}

def verify(root,donor,cc,plan,compiled=False):
    available={p.stem for p in (root/"port").glob("*.c") if p.is_file()}
    host=rows(subprocess.check_output(["make","-s","--no-print-directory","-C",str(root),
                                       "host-module-census"],text=True))
    base=census(root,donor,cc,None,False,"native-host-census")
    repacked=census(root,donor,cc,plan,False,"native-host-census")
    portable=census(root,donor,cc,plan,True,"native-host-census")
    inventory=verify_inventory(available-GAME_LOCAL,host,base,repacked,portable)
    game=census(root,donor,cc,plan,True,"native-game-census")
    require(GAME_LOCAL<=available and all("native/"+m+".c" in game for m in GAME_LOCAL) and
            all("src/audio/tables/"+m[7:]+".c" not in game for m in AUDIO_TABLES) and
            "port/src/dma_shim.c" not in game,"wrong freestanding module owner")
    require(set(census(root,donor,cc,plan,True,"native-donor-paths"))==DONOR_PATHS<=set(game),
            "unreviewed donor compatibility paths")
    inventory["donor_paths"]=sorted(DONOR_PATHS)
    inventory["freestanding_units"]=sorted(GAME_LOCAL)
    inventory["port_c_units"]=len(available)
    expected=expected_objects(game,portable)
    validate_objects(expected,census(root,donor,cc,plan,True,"native-code-object-manifest"))
    report={"schema":1,"inventory":inventory,"planned_code_objects":len(expected),
            "compiled":compiled_report(root,donor,available,expected) if compiled else None,
            "limits":["Literal source inventory and selected native ELF/dependency checks.",
                      "No claim about all C signatures, game behavior or physical hardware.",
                      "Existing ROM-free, Gfx/Acmd, linker-layout and donor parity gates remain separate."]}
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--donor",type=Path,required=True)
    p.add_argument("--cc",default="aarch64-linux-gnu-gcc")
    p.add_argument("--plan",type=Path)
    p.add_argument("--compiled",action="store_true")
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    if a.compiled and not a.plan:
        p.error("--compiled requires the actual --plan")
    try:
        with tempfile.TemporaryDirectory(prefix="rgds-census-") as temp:
            result=verify(ROOT,a.donor.resolve(),a.cc,(a.plan or Path(temp)).resolve(),a.compiled)
    except (ContractError,OSError,ValueError,subprocess.CalledProcessError) as exc:
        p.exit(1,"Native build contract failed: "+str(exc)+"\n")
    a.output.parent.mkdir(parents=True,exist_ok=True)
    a.output.write_text(json.dumps(result,indent=2,sort_keys=True)+"\n")
    i=result["inventory"]
    print("PASS: build inventory %d host, %d base, %d planned, %d code objects; compiled=%d"%
          (i["host_archive_units"],i["native_base_units"],i["native_planned_units"],result["planned_code_objects"],a.compiled))
    if a.compiled:
        c=result["compiled"]
        print("PASS: actual ARM64 native dependencies=%d, bridge functions=%d, exact ABI tables=%d"%
              (len(c["checked_native_dependencies"]),c["linked_bridge"]["functions"],len(TABLES)))

if __name__=="__main__":
    main()
