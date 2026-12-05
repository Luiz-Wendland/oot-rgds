#include "banana_hotkeys.h"
#include <assert.h>
#include <stdio.h>
enum { A=0, X=2, Y=3, F=5, START=6, L=9 };
static void event(struct RgdsBananaHotkeys *s,unsigned key,int down){rgds_hotkeys_event(s,key,down,F,START);}
int main(void){
    struct RgdsBananaHotkeys s={0};
    event(&s,START,1);assert(!rgds_hotkeys_blocks(&s,START)&&!rgds_hotkeys_take(&s));event(&s,START,0);
    event(&s,F,1);event(&s,F,0);assert(!rgds_hotkeys_take(&s)); /* brightness safe */
    event(&s,F,1);event(&s,X,1);event(&s,X,1);assert(!rgds_hotkeys_take(&s));
    assert(!rgds_hotkeys_take(&s));event(&s,F,0);assert(rgds_hotkeys_blocks(&s,X));
    event(&s,X,0);assert(!rgds_hotkeys_blocks(&s,X));
    event(&s,F,1);event(&s,START,1);event(&s,START,0);event(&s,F,0);
    assert(rgds_hotkeys_take(&s)==RGDS_HOTKEY_QUIT&&!rgds_hotkeys_blocks(&s,START));
    event(&s,F,1);event(&s,Y,1);assert(!rgds_hotkeys_take(&s));
    event(&s,L,1);event(&s,A,1);assert(!rgds_hotkeys_take(&s));
    event(&s,F,0);assert(rgds_hotkeys_blocks(&s,L)&&rgds_hotkeys_blocks(&s,A));
    rgds_hotkeys_reset(&s);assert(!rgds_hotkeys_blocks(&s,A)&&!rgds_hotkeys_take(&s));
    event(&s,X,1);event(&s,F,1);assert(!rgds_hotkeys_take(&s)); /* require F first */
    rgds_hotkeys_reset(&s);
    rgds_hotkeys_f2_event(&s,1,START,0);assert(!rgds_hotkeys_take(&s));
    rgds_hotkeys_f2_event(&s,1,START,1);
    assert(rgds_hotkeys_take(&s)==RGDS_HOTKEY_SETTINGS&&rgds_hotkeys_blocks(&s,START));
    rgds_hotkeys_f2_event(&s,0,START,1);assert(rgds_hotkeys_blocks(&s,START));
    event(&s,START,0);assert(!rgds_hotkeys_blocks(&s,START));
    rgds_hotkeys_reset(&s);rgds_hotkeys_f2_event(&s,1,START,1);
    assert(rgds_hotkeys_take(&s)==RGDS_HOTKEY_SETTINGS);
    /* Early presentation ownership consumes the menu request once,
     * but leaves a simultaneous quit for the existing logic owner. */
    rgds_hotkeys_reset(&s);
    rgds_hotkeys_f2_event(&s,1,START,1);
    rgds_hotkeys_f2_event(&s,0,START,0);
    assert(rgds_hotkeys_take_settings(&s)&&!rgds_hotkeys_take_settings(&s));
    assert(!rgds_hotkeys_take(&s));
    rgds_hotkeys_f2_event(&s,1,START,1);
    rgds_hotkeys_f2_event(&s,0,START,0);
    event(&s,F,1);event(&s,START,1);
    assert(!rgds_hotkeys_take_settings(&s));
    assert(rgds_hotkeys_take(&s)==(RGDS_HOTKEY_SETTINGS|RGDS_HOTKEY_QUIT));
    rgds_hotkeys_reset(&s);
    puts("PASS: BananaOS F1 quit/F2 settings hotkeys, no repeats or Start leakage, early owner preserves quit");
    return 0;
}
