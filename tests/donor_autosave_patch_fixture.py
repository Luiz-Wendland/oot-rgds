#!/usr/bin/env python3
"""ROM-free structural checks for the donor autosave patch text."""
from pathlib import Path

patch = (Path(__file__).resolve().parents[1] / "native-base.diff").read_text()
body = patch.split("diff --git a/src/code/z_sram.c ", 1)[1].split("diff --git ", 1)[0]
body = "\n".join(line for line in body.splitlines() if not line.startswith("-"))
placement = (
    "     offset = gSramSlotOffsets[gSaveContext.fileNum + 3];\n"
    "+    SRAM_WRITE(SRAM_DEVICE_ADDR + offset, &gSaveContext, SLOT_WRITE_SIZE);\n"
    "+}\n"
    "+\n"
    "+#ifdef PORT_RGDS_NATIVE\n"
    "+/*\n"
)
assert placement in body
assert "+int PortRgds_AutosaveSerialize(PlayState* play, u8 expectedFileNum) {" in body
assert "+    Sram_WriteSave(&play->sramCtx);" in body
assert "Sram_WriteSave(NULL);" not in body
assert "play->sceneId >= ARRAY_COUNT(gSaveContext.save.info.sceneFlags)" in body
print("donor autosave patch structure: pass (static text only; donor runtime not compiled)")
