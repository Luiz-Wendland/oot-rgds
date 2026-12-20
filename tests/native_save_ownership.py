#!/usr/bin/env python3
"""Check native save ownership and, in integration, the actual serializer."""
from pathlib import Path
import sys

port = Path(__file__).resolve().parents[1] / "port"
session = (port / "native_save_session.c").read_text()
assert "int PortRgds_AutosaveSerialize(" in session
assert "void rgds_save_session_open(" in session
assert "#define SRAM_DEVICE_ADDR 0x08000000u" in (port / "native_save_session.h").read_text()
assert "Sram_WriteSave(&play->sramCtx);" in session
assert "Sram_WriteSave(NULL);" not in session
assert "play->sceneId >= ARRAY_COUNT(gSaveContext.save.info.sceneFlags)" in session
print("PASS: native save session and PI address ownership")
if len(sys.argv) > 1:
    donor = Path(sys.argv[1])
    body = (donor / "src/code/z_sram.c").read_text()
    slots = (port / "native_slot_io.c").read_text()
    assert "rgds_save_session_open(gSaveContext.fileNum);" in slots
    assert "seal_slot(&gSaveContext.save);" in slots and "bytes = sizeof(gSaveContext);" in slots
    assert "PortRgds_AutosaveSerialize" not in body
    assert "PortRgds_AutosaveSerialize" not in (donor / "include/play_state.h").read_text()
    write = body.split("void Sram_WriteSave(", 1)[1].split("\n}", 1)[0]
    assert write.count("SRAM_WRITE(OS_K1_TO_PHYSICAL(0xA8000000) + offset, &gSaveContext, SLOT_SIZE);") == 2
    for slot in ("gSaveContext.fileNum", "gSaveContext.fileNum + 3"):
        assert f"offset = gSramSlotOffsets[{slot}];" in write
    print("PASS: materialized serializer writes primary and backup slots")
