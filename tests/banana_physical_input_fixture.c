#include "banana_physical_input.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    assert(rgds_board_from_token("rgds")==RGDS_BOARD_ORIGINAL);
    assert(rgds_board_from_token("rgds-plus")==RGDS_BOARD_PLUS);
    assert(rgds_board_from_token("universal")==RGDS_BOARD_UNKNOWN);
    assert(rgds_board_from_token(NULL)==RGDS_BOARD_UNKNOWN);
    assert(rgds_board_from_model("Anbernic RG DS")==RGDS_BOARD_ORIGINAL);
    assert(rgds_board_from_model("Anbernic RG DS Plus")==RGDS_BOARD_PLUS);
    assert(rgds_board_from_model("Other RG DS")==RGDS_BOARD_UNKNOWN);
    assert(rgds_board_from_model("ANBERNIC RG DS PLUS rev2")==RGDS_BOARD_PLUS);
    assert(rgds_board_from_model("Anbernic rg ds Rev A")==RGDS_BOARD_ORIGINAL);
    assert(rgds_board_from_model("Anbernic RG DS PlusX")==RGDS_BOARD_UNKNOWN);
    assert(rgds_board_from_cmdline("foo banana.board=rgds root=/dev/a")==RGDS_BOARD_ORIGINAL);
    assert(rgds_board_from_cmdline("banana.board=rgds-plus\n")==RGDS_BOARD_PLUS);
    assert(rgds_board_from_cmdline("foo=banana.board=rgds banana.board=rgds-plus-foo")==RGDS_BOARD_UNKNOWN);
    assert(rgds_board_from_cmdline(" \n")==RGDS_BOARD_UNKNOWN);
    for(int board=RGDS_BOARD_UNKNOWN;board<=RGDS_BOARD_PLUS;board++)for(int crc=0;crc<2;crc++){
        const char *m=rgds_physical_mapping(board,crc);
        assert(!strncmp(m,crc?RGDS_BUILTIN_PAD_CRC_GUID:RGDS_BUILTIN_PAD_GUID,32));
        assert(strstr(m,",a:b1,b:b0,")&&strstr(m,",guide:b10,")&&strstr(m,",leftx:a0,lefty:a1,"));
        assert(!!strstr(m,",rightx:a2,righty:a3,")== (board!=RGDS_BOARD_PLUS));
        signed char x=88,y=-99;rgds_physical_filter_camera(rgds_physical_suppress_camera(1,board),&x,&y);
        assert(board==RGDS_BOARD_PLUS?x==0&&y==0:x==88&&y==-99);
        assert(!rgds_physical_suppress_camera(0,board));
    }
    assert(rgds_physical_is_f2_device("adc-keys-home",1));
    assert(rgds_physical_is_f2_device("adc-keys-back",1));
    assert(!rgds_physical_is_f2_device("adc-keys-home",0));
    assert(!rgds_physical_is_f2_device("retrogame_joypad",1));
    assert(!rgds_physical_is_f2_device(NULL,1));
    assert(!strcmp(rgds_physical_event_name("/dev/input/event12"),"event12"));
    assert(!rgds_physical_event_name("/dev/input/event"));
    assert(!rgds_physical_event_name("/dev/input/event3 (deleted)"));
    assert(!rgds_physical_event_name("/dev/input/event3/../event4"));
    assert(!rgds_physical_event_name("/dev/tty0"));
    assert(rgds_physical_touch_source("../../devices/platform/fe5c0000.i2c/i2c-3/3-0014/input/input5/event5")==RGDS_TOUCH_SOURCE_UPPER);
    assert(rgds_physical_touch_source("../../devices/platform/fe5e0000.i2c/i2c-5/5-0014/input/input6/event6")==RGDS_TOUCH_SOURCE_LOWER);
    assert(rgds_physical_touch_source("/devices/virtual/input/event0")==RGDS_TOUCH_SOURCE_UNKNOWN);
    assert(rgds_physical_touch_source(NULL)==RGDS_TOUCH_SOURCE_UNKNOWN);
    puts("PASS: board-aware mappings, F2/Home/Back and touchscreen source classification");
    const char *guid[]={"190000004b4800000111000000010000",
                        "19009b4d4b4800000111000000010000"};
    const char *mapping[]={RGDS_BUILTIN_PAD_MAPPING,RGDS_BUILTIN_PAD_CRC_MAPPING};
    for(unsigned i=0;i<2;i++){
        assert(rgds_physical_is_builtin(guid[i]));
        assert(strncmp(mapping[i],guid[i],32)==0&&mapping[i][32]==',');
        assert(strstr(mapping[i],",a:b1,b:b0,"));
        assert(strstr(mapping[i],",start:b9,"));
        assert(strstr(mapping[i],",leftx:a0,lefty:a1,"));
        assert(!strstr(mapping[i],"rightx:"));
        assert(!strstr(mapping[i],"righty:"));
        signed char x=88,y=-99;
        rgds_physical_filter_camera(rgds_physical_is_builtin(guid[i]),&x,&y);
        assert(!x&&!y);
    }
    assert(strcmp(mapping[0]+32,mapping[1]+32)==0);
    assert(!rgds_physical_is_builtin(NULL));
    assert(!rgds_physical_is_builtin("00000000000000000000000000000000"));
    /* Different CRC or product: do not suppress another controller. */
    assert(!rgds_physical_is_builtin("19009c4d4b4800000111000000010000"));
    assert(!rgds_physical_is_builtin("19009b4d4b4900000111000000010000"));
    signed char x=88,y=-99;
    rgds_physical_filter_camera(0,&x,&y);assert(x==88&&y==-99);
    struct RgdsPhysicalLatch s={0};
    rgds_physical_latch_bind(&s,1,42);
    rgds_physical_latch_down(&s,19,RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_A);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_START);
    rgds_physical_latch_bind(&s,1,42); /* normal rescan preserves pending */
    assert(rgds_physical_latch_commit(&s,0x0004)==0x9004);
    assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,RGDS_PHYSICAL_A)==RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,RGDS_PHYSICAL_A)==RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_START);
    rgds_physical_latch_reset(&s);assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_A);
    rgds_physical_latch_bind(&s,1,43);assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,43,RGDS_PHYSICAL_START);
    rgds_physical_latch_bind(&s,0,0);assert(rgds_physical_latch_commit(&s,0)==0);
    puts("PASS: both exact built-in GUIDs and mappings, phantom camera filter, A/Start short taps, instance and reset isolation");
    return 0;
}
