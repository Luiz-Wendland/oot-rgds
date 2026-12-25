#include "platform_controller.h"
#include "rgds_settings.h"
#include "banana_input_remap.h"
#include <assert.h>
#include <stdio.h>

/* Test remapping at the real controller boundary without hardware. SDL
 * discovery/axis delivery still use the existing integration fixtures. */
static int remap_a=RGDS_ACT_A,remap_back=RGDS_ACT_Z;
static int remap_l=RGDS_ACT_L,remap_r=RGDS_ACT_R;
static uint32_t sampled_buttons;
static Sint16 sampled_axes[SDL_CONTROLLER_AXIS_MAX];
#ifdef TEST_SDL_H
typedef int RgdsFixtureControllerButton;
typedef int RgdsFixtureControllerAxis;
#else
typedef SDL_GameControllerButton RgdsFixtureControllerButton;
typedef SDL_GameControllerAxis RgdsFixtureControllerAxis;
#endif
Uint8 SDL_GameControllerGetButton(SDL_GameController *controller,RgdsFixtureControllerButton button){
    (void)controller;
    return button>=0&&button<32?(Uint8)((sampled_buttons>>button)&1u):0;
}
Sint16 SDL_GameControllerGetAxis(SDL_GameController *controller,RgdsFixtureControllerAxis axis){
    (void)controller;
    return axis>=0&&axis<SDL_CONTROLLER_AXIS_MAX?sampled_axes[axis]:0;
}
int rgds_settings_get(enum RgdsOption opt){
    return opt==RGDS_REMAP_A?remap_a:opt==RGDS_REMAP_B?RGDS_ACT_B:
        opt==RGDS_REMAP_BACK?remap_back:opt==RGDS_REMAP_L?remap_l:
        opt==RGDS_REMAP_R?remap_r:
        opt==RGDS_SENSITIVITY?100:0;
}
static void event(struct RgdsController *c,unsigned key,int down,int allow){
    rgds_controller_button_event(c,42,key,down,allow,0);
}
static uint16_t commit(struct RgdsController *c){
    return rgds_controller_sample(c,0,RGDS_BOARD_ORIGINAL,0).buttons;
}
int main(void){
    struct RgdsController c={0};
    c.builtin=1;rgds_physical_latch_bind(&c.latch,1,42);
    assert(!rgds_controller_present(&c)&&!rgds_controller_start_down(&c));
    rgds_controller_button_event(&c,17,SDL_CONTROLLER_BUTTON_A,1,1,0);
    assert(commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_A,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_A,0,1);
    assert(commit(&c)==RGDS_PHYSICAL_A&&commit(&c)==0);
    remap_a=RGDS_ACT_CLEFT;
    event(&c,SDL_CONTROLLER_BUTTON_A,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_A,0,1);
    assert(commit(&c)==0x0002);
    /* Z/L/R taps between 20 Hz samples must latch only their mapped N64
     * action, once. Check both default mappings and remapped destinations. */
    event(&c,SDL_CONTROLLER_BUTTON_BACK,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_BACK,0,1);
    assert(commit(&c)==RGDS_PHYSICAL_Z&&commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,0,1);
    assert(commit(&c)==0x0020&&commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,0,1);
    assert(commit(&c)==0x0010&&commit(&c)==0);
    remap_back=RGDS_ACT_CUP;remap_l=RGDS_ACT_B;remap_r=RGDS_ACT_A;
    event(&c,SDL_CONTROLLER_BUTTON_BACK,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_BACK,0,1);
    assert(commit(&c)==0x0008&&commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,0,1);
    assert(commit(&c)==RGDS_PHYSICAL_B&&commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,0,1);
    assert(commit(&c)==RGDS_PHYSICAL_A&&commit(&c)==0);
    /* Menu/shortcut arbitration and explicit menu clearing still suppress
     * pending taps; held/committed buttons are not synthesized as extras. */
    event(&c,SDL_CONTROLLER_BUTTON_BACK,1,0);
    event(&c,SDL_CONTROLLER_BUTTON_BACK,0,0);
    assert(commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,1,1);
    rgds_controller_clear_latch(&c);
    assert(commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_B,1,0);
    event(&c,SDL_CONTROLLER_BUTTON_B,0,0);
    assert(commit(&c)==0);
    remap_a=RGDS_ACT_A;
    event(&c,SDL_CONTROLLER_BUTTON_A,1,1);
    event(&c,SDL_CONTROLLER_BUTTON_GUIDE,1,1);
    c.handle=(SDL_GameController *)(uintptr_t)1;
    sampled_buttons=UINT32_C(1)<<SDL_CONTROLLER_BUTTON_A;
    assert(rgds_controller_hotkey_held(&c)&&commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_START,1,1);
    assert(!rgds_controller_take_settings(&c));
    assert(rgds_controller_take_actions(&c)==RGDS_HOTKEY_QUIT);
    assert(commit(&c)==0);
    event(&c,SDL_CONTROLLER_BUTTON_GUIDE,0,1);
    event(&c,SDL_CONTROLLER_BUTTON_START,0,1);
    event(&c,SDL_CONTROLLER_BUTTON_A,0,1);
    assert(!rgds_controller_hotkey_held(&c));
    sampled_buttons=UINT32_C(1)<<SDL_CONTROLLER_BUTTON_A;
    event(&c,SDL_CONTROLLER_BUTTON_A,1,1);
    assert(commit(&c)==RGDS_PHYSICAL_A);
    event(&c,SDL_CONTROLLER_BUTTON_A,0,1);
    sampled_buttons=0;
    assert(commit(&c)==0);

    /* F2 neutralizes sampled input while held and restores A on release. */
    sampled_buttons=UINT32_C(1)<<SDL_CONTROLLER_BUTTON_A;
    rgds_controller_f2_event(&c,1,1);
    assert(rgds_controller_take_settings(&c));
    assert(!rgds_controller_take_settings(&c));
    assert(rgds_controller_hotkey_held(&c)&&commit(&c)==0);
    rgds_controller_f2_event(&c,0,0);
    assert(!rgds_controller_hotkey_held(&c)&&commit(&c)==RGDS_PHYSICAL_A);
    sampled_buttons=0;
    assert(commit(&c)==0);

    /* F2+Start stays blocked through partial release; a fresh press works. */
    sampled_buttons=UINT32_C(1)<<SDL_CONTROLLER_BUTTON_START;
    rgds_controller_f2_event(&c,1,1);
    assert(rgds_controller_take_settings(&c)&&commit(&c)==0);
    rgds_controller_f2_event(&c,0,1);
    assert(!rgds_controller_hotkey_held(&c)&&commit(&c)==0);
    sampled_buttons=0;
    event(&c,SDL_CONTROLLER_BUTTON_START,0,1);
    assert(commit(&c)==0);
    sampled_buttons=UINT32_C(1)<<SDL_CONTROLLER_BUTTON_START;
    event(&c,SDL_CONTROLLER_BUTTON_START,1,1);
    assert(commit(&c)==RGDS_PHYSICAL_START);
    sampled_buttons=0;
    event(&c,SDL_CONTROLLER_BUTTON_START,0,1);
    assert(commit(&c)==0);

    event(&c,SDL_CONTROLLER_BUTTON_B,1,1);
    rgds_controller_clear_latch(&c);
    assert(commit(&c)==0);
    c.handle=NULL;
    rgds_controller_close(&c,1);
    assert(rgds_controller_hotkey_held(&c)&&!c.latch.active);
    rgds_controller_close(&c,0);
    assert(!rgds_controller_hotkey_held(&c));
    puts("PASS: controller owner, remap, short taps, hotkey and menu arbitration");
    return 0;
}
