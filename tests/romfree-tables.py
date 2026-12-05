#!/usr/bin/env python3
import copy
import struct
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_romfree_tables import PIN, audio_rows, message_rows, render, BANK_TABLE,FONT_TABLE

# Exact original format, synthetic metadata only.
public={"SampleBank_0_Start":0,"SampleBank_0_Size":128,
        "SampleBank_2_Start":128,"SampleBank_2_Size":64,
        "Soundfont_0_Start":0,"Soundfont_0_Size":256}
def table(rows):
    return struct.pack(">hhI8x",len(rows),0,0)+b"".join(struct.pack(">IIBBHHH",*r) for r in rows)
b=table([(0,128,2,0,0,0,0),(0,0,2,1,0,0,0),(128,64,2,2,0,0,0)])
f=table([(0,256,2,0,0x02ff,0x0304,17)])
audio=audio_rows(b+f,{BANK_TABLE:0,FONT_TABLE:len(b)},public)
assert audio=={"banks":[[0,None,2,0],[1,0,2,1],[2,None,2,2]],"fonts":[[0,2,0,2,255,3,4,17]]}
m=lambda *entries:b"".join(struct.pack(">HBxI",*x) for x in entries)+struct.pack(">HBxI",0xffff,0,0)
j=message_rows(m((0x1234,0x21,0x07000000),(0xfffc,0,0x07000004),(0xfffd,0,0x07000008)),0,16)
n=message_rows(m((0x1234,0x12,0x07000000),(0xfffd,0,0x07000004)),0,16)
s=message_rows(m((0x0500,0xb0,0x07000000)),0,16)
data={"format":1,"donor":PIN,"rom_version":"ntsc-1.0","audio":audio,"messages":{"jpn":j,"nes":n,"staff":s}}
out=render(data,public)
assert "DEFINE_SAMPLE_BANK_PTR(0, MEDIUM_CART, CACHE_LOAD_PERSISTENT)" in out["assets/audio/samplebank_table.h"]
assert "DEFINE_SOUNDFONT(Soundfont_0, MEDIUM_CART, CACHE_LOAD_PERMANENT, 2, 255, 3, 4, 17)" in out["assets/audio/soundfont_table.h"]
assert "DEFINE_MESSAGE_JPN(0x1234, TEXTBOX_TYPE_BLUE, TEXTBOX_POS_TOP" in out["text/message_data.h"]
assert "DEFINE_MESSAGE_NES(0x1234, TEXTBOX_TYPE_WOODEN, TEXTBOX_POS_MIDDLE" in out["text/message_data.h"]
assert "FFFC" not in out["text/message_data.h"] and "FFFD" not in out["text/message_data.h"]
assert "TEXTBOX_TYPE_CREDITS" in out["text/message_data_staff.h"]
def reject(fn):
    try:fn()
    except ValueError:return
    raise AssertionError("bad table metadata accepted")
reject(lambda:message_rows(m((0x1234,0,16)),0,16))
reject(lambda:audio_rows(b+f,{BANK_TABLE:0,FONT_TABLE:len(b)},dict(public,Soundfont_0_Size=100)))
for change in (
    lambda d:d["audio"]["banks"][1].__setitem__(1,1),
    lambda d:d["messages"]["jpn"][0].__setitem__(1,9),
    lambda d:d["messages"]["staff"][0].append("not metadata"),
    lambda d:d.update(text="secret"),
):
    d=copy.deepcopy(data);change(d);reject(lambda:render(d,public))
print("PASS: exact retail table shape, aliases, split-language IDs, and no payload bodies")
