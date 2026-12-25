#!/usr/bin/env python3
"""Materialize the pinned donor as editable C in a disposable, ignored checkout.

Never commits or publishes donor files. Keeps HEAD pinned for existing ABI/asset
gates; the index records the exact applied baseline. No ROM is required.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASE_NAME = "native-base.diff"
HISTORY = "1580acbcffe0fd0976d8b9112d79ef7c5e7c9661"
HISTORY_INPUTS = "abb21ca47779d47fa77f29028a405e7de8f9d61a"
LEGACY_TREE = "f70158ddd392006db6b6318ad7d7b80d3040c27a"
BASE_TREE = "fe5468080be4d4759f95e005c2be5f89ff69190c"

REVIEWED_PATHS = [
    "include/audio.h",
    "include/buffers.h",
    "include/cutscene.h",
    "include/fid16_safety.h",
    "include/interface.h",
    "include/libc/stdint.h",
    "include/play_state.h",
    "include/port_interp.h",
    "include/rgds_rom_payload.h",
    "include/sram.h",
    "include/ultra64/R4300.h",
    "include/ultra64/abi.h",
    "include/ultra64/convert.h",
    "include/ultra64/gs2dex.h",
    "include/ultra64/ultratypes.h",
    "include/z_en_item00.h",
    "port/include/port_minimap.h",
    "port/include/segment_symbols.h",
    "port/include/segmented_address.h",
    "port/src/arena_shim.c",
    "port/src/dma_shim.c",
    "port/src/gfx/gfx_cc.h",
    "port/src/gfx/gfx_pc.c",
    "port/src/gfx/gfx_pc.h",
    "port/src/jpeg_port.c",
    "port/src/port_link_stubs.c",
    "port/src/sched_shim.c",
    "port/src/syscfb_shim.c",
    "port/src/ultra_shims.c",
    "port/src/ultra_shims2.c",
    "port/src/zbuffer_port.c",
    "src/audio/game/general.c",
    "src/audio/internal/effects.c",
    "src/audio/internal/load.c",
    "src/audio/internal/os.c",
    "src/audio/internal/playback.c",
    "src/audio/internal/seqplayer.c",
    "src/audio/internal/thread.c",
    "src/audio/tables/samplebank_table.c",
    "src/audio/tables/sequence_table.c",
    "src/audio/tables/soundfont_table.c",
    "src/buffers/audio_heap.c",
    "src/buffers/zbuffer.c",
    "src/code/code_n64dd_800AD410.c",
    "src/code/game.c",
    "src/code/graph.c",
    "src/code/main.c",
    "src/code/title_setup.c",
    "src/overlays/gamestates/ovl_opening/z_opening.c",
    "src/code/sys_matrix.c",
    "src/code/z_camera.c",
    "src/code/z_demo.c",
    "src/code/z_effect_soft_sprite.c",
    "src/code/z_en_item00.c",
    "src/code/z_fbdemo_circle.c",
    "src/code/z_fbdemo_triforce.c",
    "src/code/z_fbdemo_wipe1.c",
    "src/code/z_kaleido_setup.c",
    "src/code/z_kanfont.c",
    "src/code/z_kankyo.c",
    "src/code/z_lifemeter.c",
    "src/code/z_lights.c",
    "src/code/z_map_mark.c",
    "src/code/z_message.c",
    "src/code/z_parameter.c",
    "src/code/z_play.c",
    "src/code/z_room.c",
    "src/code/z_scene.c",
    "src/code/z_skelanime.c",
    "src/code/z_skin_matrix.c",
    "src/code/z_sram.c",
    "src/code/z_view.c",
    "src/code/z_vr_box_draw.c",
    "src/libultra/gu/cosf.c",
    "src/libultra/gu/mtxutil.c",
    "src/libultra/gu/sinf.c",
    "src/overlays/actors/ovl_Arrow_Fire/z_arrow_fire.c",
    "src/overlays/actors/ovl_Arrow_Ice/z_arrow_ice.c",
    "src/overlays/actors/ovl_Arrow_Light/z_arrow_light.c",
    "src/overlays/actors/ovl_Bg_Ganon_Otyuka/z_bg_ganon_otyuka.c",
    "src/overlays/actors/ovl_Bg_Jya_Cobra/z_bg_jya_cobra.c",
    "src/overlays/actors/ovl_Boss_Dodongo/z_boss_dodongo.c",
    "src/overlays/actors/ovl_Boss_Ganon2/z_boss_ganon2.c",
    "src/overlays/actors/ovl_Elf_Msg/z_elf_msg.c",
    "src/overlays/actors/ovl_Elf_Msg2/z_elf_msg2.c",
    "src/overlays/actors/ovl_En_Dnt_Demo/z_en_dnt_demo.c",
    "src/overlays/actors/ovl_En_Du/z_en_du.c",
    "src/overlays/actors/ovl_En_Encount1/z_en_encount1.c",
    "src/overlays/actors/ovl_En_G_Switch/z_en_g_switch.c",
    "src/overlays/actors/ovl_En_Ganon_Mant/z_en_ganon_mant.c",
    "src/overlays/actors/ovl_En_Ganon_Organ/z_en_ganon_organ.c",
    "src/overlays/actors/ovl_En_Ge3/z_en_ge3.c",
    "src/overlays/actors/ovl_En_Holl/z_en_holl.c",
    "src/overlays/actors/ovl_En_Jsjutan/z_en_jsjutan.c",
    "src/overlays/actors/ovl_En_Kakasi2/z_en_kakasi2.c",
    "src/overlays/actors/ovl_En_Kanban/z_en_kanban.c",
    "src/overlays/actors/ovl_En_Kz/z_en_kz.c",
    "src/overlays/actors/ovl_En_St/z_en_st.c",
    "src/overlays/actors/ovl_En_Tk/z_en_tk.c",
    "src/overlays/actors/ovl_En_Zo/z_en_zo.c",
    "src/overlays/actors/ovl_End_Title/z_end_title.c",
    "src/overlays/actors/ovl_Magic_Dark/z_magic_dark.c",
    "src/overlays/actors/ovl_Magic_Fire/z_magic_fire.c",
    "src/overlays/actors/ovl_Obj_Oshihiki/z_obj_oshihiki.c",
    "src/overlays/actors/ovl_Obj_Switch/z_obj_switch.c",
    "src/overlays/actors/ovl_Oceff_Spot/z_oceff_spot.c",
    "src/overlays/actors/ovl_Oceff_Storm/z_oceff_storm.c",
    "src/overlays/actors/ovl_Oceff_Wipe/z_oceff_wipe.c",
    "src/overlays/actors/ovl_Oceff_Wipe2/z_oceff_wipe2.c",
    "src/overlays/actors/ovl_Oceff_Wipe3/z_oceff_wipe3.c",
    "src/overlays/actors/ovl_Oceff_Wipe4/z_oceff_wipe4.c",
    "src/overlays/actors/ovl_player_actor/z_player.c",
    "src/overlays/effects/ovl_Effect_Ss_Fhg_Flash/z_eff_ss_fhg_flash.c",
    "src/overlays/gamestates/ovl_file_choose/z_file_choose.c",
    "src/overlays/gamestates/ovl_file_choose/z_file_nameset_data.c",
    "src/overlays/gamestates/ovl_title/z_title.c",
]

def git(path, *args, capture=False):
    cmd = ["git", "-C", str(path), *map(str, args)]
    if capture:
        return subprocess.check_output(cmd, text=True).strip()
    subprocess.run(cmd, check=True)

def pin(root=None):
    return dict(line.split("=", 1) for line in
                ((root or ROOT) / "donor.lock").read_text().splitlines() if "=" in line)["commit"]

def historic_inputs(directory):
    """Only the optional audit reads Git history. Never fetch implicitly."""
    if git(ROOT,"rev-parse",HISTORY+":patches",capture=True)!=HISTORY_INPUTS:
        raise ValueError("unexpected historical input tree")
    names=git(ROOT,"ls-tree","--name-only",HISTORY_INPUTS,capture=True).splitlines()
    if len(names)!=89 or not all(re.fullmatch(r"[0-9]{4}-[A-Za-z0-9_-]+\.patch",n) for n in names):
        raise ValueError("unexpected historical input list")
    for name in names:
        dest=directory/name
        data=subprocess.check_output(["git","-C",str(ROOT),"cat-file","blob",HISTORY_INPUTS+":"+name])
        with dest.open("xb") as f:
            f.write(data)
        yield dest

def ensure_donor(path):
    if not (path == ROOT / "donor" or (ROOT / "build") in path.parents):
        raise ValueError("donor must be the ignored donor/ or build/ checkout")
    if Path(git(path, "rev-parse", "--show-toplevel", capture=True)).resolve() != path:
        raise ValueError("not the donor checkout root")
    if git(path, "rev-parse", "HEAD", capture=True) != pin():
        raise ValueError("wrong donor revision")
    for name in ("extracted", "build/ntsc-1.0", "baseroms/ntsc-1.0/baserom.z64",
                 "baseroms/ntsc-1.0/baserom-decompressed.z64"):
        p = path / name
        if p.exists() or p.is_symlink():
            raise ValueError("source workspace refuses private inputs: " + name)

def baseline_input(path, tree, root=None):
    """Only a reviewed tree identical to the pinned donor can omit the delta."""
    if git(path, "rev-parse", "HEAD", capture=True) != pin(root):
        raise ValueError("wrong donor revision")
    base = (root or ROOT) / BASE_NAME
    if base.is_symlink():
        raise ValueError("refusing symlinked baseline")
    if tree == git(path, "rev-parse", "HEAD^{tree}", capture=True):
        if base.exists():
            raise ValueError("unexpected delta for pristine donor")
        return None
    if not base.is_file() or not base.stat().st_size:
        raise ValueError("reviewed donor tree still requires its delta")
    return base

def materialize(path):
    base = baseline_input(path, BASE_TREE)
    if git(path, "status", "--porcelain", "--untracked-files=no", capture=True):
        raise ValueError("tracked donor files changed before materialization")
    if base is not None:
        git(path, "apply", "--index", base)
    tree = git(path, "write-tree", capture=True)
    if tree != BASE_TREE:
        raise ValueError("unexpected native base tree: " + tree)
    return tree

def manifest(path, tree):
    base = baseline_input(path, tree)
    return {
        "schema": 2,
        "donor_commit": pin(),
        "baseline_tree": tree,
        "base_sha256": hashlib.sha256(base.read_bytes()).hexdigest() if base else None,
    }

def verify_legacy(path, expected):
    # Independent checkout; use exactly the historic non-indexed apply method.
    with tempfile.TemporaryDirectory(prefix="native-parity-", dir=ROOT / "build") as tmp:
        reference = Path(tmp) / "legacy"
        git(path, "worktree", "add", "--detach", reference, pin())
        try:
            for patch in historic_inputs(Path(tmp)):
                git(reference, "apply", "--check", patch)
                git(reference, "apply", patch)
            git(reference, "add", "-A")
            observed = git(reference, "write-tree", capture=True)
            if observed != LEGACY_TREE:
                raise ValueError("historical tree changed: " + observed)
            changed = git(path, "diff", "--name-only", observed, expected, capture=True)
            if changed.splitlines() != REVIEWED_PATHS:
                raise ValueError("unreviewed migration scope: " + changed)
            print("PASS: historical tree reproduced; DMA, texture, soundfont, dialogue, room, autosave, HUD, cutscene and RC2 camera adapters checked")
        finally:
            git(path, "worktree", "remove", "--force", reference)

def prepare(path, receipt, compare):
    ensure_donor(path)
    if git(path, "status", "--porcelain", "--untracked-files=all", capture=True):
        raise ValueError("checkout is not clean; refusing to overwrite edits")
    if receipt.exists():
        raise ValueError("receipt already exists; use a separate receipt for a fresh checkout")
    if compare and subprocess.run(["git","-C",str(ROOT),"cat-file","-e",HISTORY+"^{commit}"],
                                  stderr=subprocess.DEVNULL).returncode:
        raise ValueError("optional comparison needs local history: git fetch --no-tags --depth=1 origin "+HISTORY)
    tree = materialize(path)
    if compare:
        (ROOT / "build").mkdir(exist_ok=True)
        verify_legacy(path, tree)
    result = manifest(path, tree)
    receipt.parent.mkdir(parents=True, exist_ok=True)
    with receipt.open("x") as f:
        json.dump(result, f, indent=2)
        f.write("\n")
    print("Editable source ready; baseline tree:", tree)

def verify(path, receipt):
    ensure_donor(path)
    saved = json.loads(receipt.read_text())
    if saved != manifest(path, BASE_TREE):
        raise ValueError("donor pin or patch inputs changed since preparation")
    tree = saved["baseline_tree"]
    if git(path, "write-tree", capture=True) != tree:
        raise ValueError("index differs from recorded baseline")
    git(path, "diff", "--exit-code", tree, "--")
    if git(path, "ls-files", "--others", "--exclude-standard", capture=True):
        raise ValueError("untracked source files exist")
    print("PASS: editable baseline unchanged:", tree)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode", choices=("prepare", "verify", "status"))
    p.add_argument("--donor", type=Path, default=ROOT / "donor")
    p.add_argument("--receipt", type=Path, default=ROOT / "build/native-workspace.json")
    p.add_argument("--compare-legacy", action="store_true")
    a = p.parse_args()
    path, receipt = a.donor.resolve(), a.receipt.resolve()
    if ROOT / "build" not in receipt.parents:
        p.error("receipt must remain in ignored build/")
    (ROOT / "build").mkdir(exist_ok=True)
    try:
        if a.mode == "prepare":
            prepare(path, receipt, a.compare_legacy)
        elif a.mode == "verify":
            verify(path, receipt)
        else:
            ensure_donor(path)
            saved = json.loads(receipt.read_text())
            if saved != manifest(path, saved["baseline_tree"]):
                raise ValueError("donor pin or patch inputs changed")
            git(path, "diff", "--stat", saved["baseline_tree"], "--")
            untracked = git(path, "ls-files", "--others", "--exclude-standard", capture=True)
            if untracked:
                print("Untracked files (not part of the baseline):\n" + untracked)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as e:
        p.exit(1, "native workspace: " + str(e) + "\n")

if __name__ == "__main__":
    main()
