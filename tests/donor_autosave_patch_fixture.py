#!/usr/bin/env python3
"""ROM-free structural checks for the donor autosave patch text."""
from pathlib import Path

patch = (Path(__file__).resolve().parents[1] / "native-base.diff").read_text()
body = patch.split("diff --git a/src/code/z_sram.c ", 1)[1].split("diff --git ", 1)[0]
body = "\n".join(line for line in body.splitlines() if not line.startswith("-"))
session = (Path(__file__).resolve().parents[1] / "port/native_save_session.c").read_text()
assert "rgds_save_session_open(gSaveContext.fileNum);" in body
assert "PortRgds_AutosaveSerialize" not in body
assert body.count("+    SRAM_WRITE(SRAM_DEVICE_ADDR + offset, &gSaveContext, SLOT_WRITE_SIZE);") >= 2
assert "Sram_WriteSave(&play->sramCtx);" in session
assert "Sram_WriteSave(NULL);" not in session
assert "play->sceneId >= ARRAY_COUNT(gSaveContext.save.info.sceneFlags)" in session
print("donor autosave patch structure: pass (static text only; donor runtime not compiled)")
