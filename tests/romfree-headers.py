#!/usr/bin/env python3
import copy
import json
from pathlib import Path
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from native_romfree_headers import PIN, parse_header, render_header, materialize, load_contract
import gzip

name="assets/objects/object_example/object_example.h"
fixture="""#ifndef OBJECT_EXAMPLE_H
#define OBJECT_EXAMPLE_H
#include "ultra64.h"
#include "tex_len.h"
#define gFixtureTex_WIDTH 16
#define gFixtureTex_HEIGHT 8
extern u64 gFixtureTex[TEX_LEN(u64, gFixtureTex_WIDTH, gFixtureTex_HEIGHT, 16)];
extern Gfx gFixtureDL[17];
extern Vtx gFixtureVtx[];
extern StandardLimb* gFixtureLimbs[4];
typedef enum FixtureLimb {
    /* 0 */ FIXTURE_NONE,
    /* 1 */ FIXTURE_BODY,
    /* 2 */ FIXTURE_MAX
} FixtureLimb;
extern FlexSkeletonHeader gFixtureSkel;
#define LENGTH_gFixtureRoomEntries 3
extern Gfx gFixtureRoomEntries[LENGTH_gFixtureRoomEntries];
#define FRAMECOUNT_gFixturePlayerAnim 20
extern s16 gFixturePlayerAnim[FRAMECOUNT_gFixturePlayerAnim * (PLAYER_LIMB_MAX * 3 + 1)];
#endif
"""
rows=parse_header(name,fixture)
assert parse_header(name,render_header(name,rows))==rows
contract={"format":1,"donor":PIN,"rom_version":"ntsc-1.0","headers":{name:rows}}
with tempfile.TemporaryDirectory() as d:
    dest=Path(d)/"includes"
    assert materialize(contract,dest)==1
    assert (dest/name).read_text()==render_header(name,rows)
    blob=Path(d)/"contract.json.gz"
    blob.write_bytes(gzip.compress(json.dumps(contract).encode(),mtime=0))
    assert load_contract(blob)==contract
def reject(fn):
    try:fn()
    except ValueError:pass
    else:raise AssertionError("unsafe declaration accepted")
for statement in ('static u8 data[] = {1, 2, 3};',
                  'extern u8 data[4] = {1, 2, 3, 4};',
                  '#define gFixtureTex_WIDTH "data"',
                  '#include "assets/text/message_data.h"',
                  '#include "../../private.h"',
                  '#include "payload.inc.h"',
                  'typedef enum Bad { A=0x12345678 } Bad;',
                  '#define RAW 0x1234',
                  'extern char *data;\\\n#define RAW 1'):
    reject(lambda:parse_header(name,fixture.replace("#endif",statement+"\n#endif")))
for bad in (dict(contract,donor="unknown"),dict(contract,headers={"../evil.h":rows}),
            dict(contract,headers={name:rows+[{"kind":"extern","type":"u8","name":"data","bounds":"[4] = {1,2,3,4}"}]})):
    with tempfile.TemporaryDirectory() as d:
        dest=Path(d)/"includes"
        reject(lambda:materialize(bad,dest))
        assert not dest.exists()
print("PASS: declaration-only header roundtrip, guarded materialization, no initializer/ROM/text data")
