#define _POSIX_C_SOURCE 200809L
#include "rgds_fix_rules.h"
#include "rgds_surface_blend.h"
#include "rgds_settings.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static void surface_fixture(void){
    struct RgdsSurfaceBlend s={0};
    int owner=0,other=0;
    struct RgdsSurfacePose a={{0,0,50},{0,0,0}},b={{12,0,50},{12,0,0}},out;
    assert(!rgds_surface_step(&s,&owner,10,1,2,0,1,1,a,&out));
    assert(rgds_surface_step(&s,&owner,11,1,2,0,1,0,b,&out)&&s.remaining==10);
    assert(out.eye.x==2.0f&&out.at.x==2.0f);
    assert(rgds_surface_step(&s,&owner,11,1,2,0,1,0,b,&out)&&s.remaining==10);
    for(uint32_t frame=12;frame<=21;frame++){
        int active=rgds_surface_step(&s,&owner,frame,1,2,0,1,0,b,&out);
        assert(s.remaining==(int)(21-frame)&&active==(frame<21));
    }
    assert(out.eye.x==12.0f);
    assert(!rgds_surface_step(&s,&owner,22,1,2,0,1,3,a,&out));
    assert(rgds_surface_step(&s,&owner,23,1,2,0,1,2,b,&out));
    rgds_surface_reject(&s,b);assert(s.remaining==0&&s.last.eye.x==12.0f);
    assert(!rgds_surface_step(&s,&owner,24,1,2,0,1,3,a,&out));
    assert(!rgds_surface_step(&s,&other,25,1,2,0,1,0,b,&out));
    assert(!rgds_surface_step(&s,&other,26,1,2,0,1,1,a,&out));
    assert(!rgds_surface_step(&s,&other,28,1,2,0,1,0,b,&out)); /* gap */
    assert(!rgds_surface_step(&s,&other,29,1,2,0,1,1,a,&out));
    assert(!rgds_surface_step(&s,&other,30,1,3,0,1,0,b,&out)); /* room */
    assert(!rgds_surface_step(&s,&other,31,1,3,0,1,1,a,&out));
    struct RgdsSurfacePose far={{90,0,50},{90,0,0}};
    assert(!rgds_surface_step(&s,&other,32,1,3,0,1,0,far,&out)); /* cut */
    assert(!rgds_surface_step(&s,&other,33,1,3,0,0,0,b,&out)&&!s.valid);
}
static void player_fixture(void) {
    unsigned char cooldown = 255;
    assert(rgds_fix_putaway_action(1, 2, 0, 1, &cooldown) == 1 && cooldown == 20);
    for (int i = 19; i >= 0; --i) {
        assert(rgds_fix_putaway_action(2, 2, 0, 0, &cooldown) == 0 && cooldown == i);
    }
    assert(rgds_fix_putaway_action(2, 2, 0, 0, &cooldown) == 2 && !cooldown);
    cooldown = 255;
    assert(rgds_fix_putaway_action(2, 2, 0, 1, &cooldown) == 2 && !cooldown);
    for (int y = -128; y <= 127; ++y) {
        assert(rgds_fix_aim_stick_y(y, 0) == y);
        assert(rgds_fix_aim_stick_y(y, 1) == -y);
    }
    assert(rgds_fix_fast_climb_speed(2, 1, 0) == 2);
    assert(rgds_fix_fast_climb_speed(2, 1, 1) == 3);
    assert(rgds_fix_fast_crawl_speed(-2, 0) == -2);
    assert(rgds_fix_fast_crawl_speed(-2, 1) == -3);
    assert(rgds_fix_fast_bottle_speed(1, 60, 1) == 3);
    assert(rgds_fix_fast_bottle_speed(3, 61, 1) == 1);
    assert(rgds_fix_fast_bottle_speed(3, 60, 0) == 1);
    assert(rgds_fix_fast_bottle_speed(2, 60, 0) == 2);
    assert(rgds_fix_fast_farore_timer(2, 0) == 2);
    assert(rgds_fix_fast_farore_timer(3, 1) == 3);
    assert(rgds_fix_fast_farore_timer(rgds_fix_fast_farore_timer(2, 1), 0) == 20);
}
int main(void) {
    player_fixture();
    surface_fixture();
    unsigned short flags[RGDS_OW_BASE_MAPS]={0};
    short ys[RGDS_OW_POSITION_MAPS]={0};
    flags[3]=0xFFFF; flags[4]=5; flags[5]=16; ys[23]=-833;
    assert(rgds_fix_entrance_visible(3,23,flags,ys,0,1));
    assert(!rgds_fix_entrance_visible(3,3,flags,ys,0,1));
    assert(rgds_fix_entrance_visible(3,3,flags,ys,0,0));
    assert(rgds_fix_entrance_visible(4,23,flags,ys,1u<<5,1));
    assert(!rgds_fix_entrance_visible(4,23,flags,ys,1u<<4,1));
    assert(!rgds_fix_entrance_visible(5,23,flags,ys,~0u,0));
    assert(!rgds_fix_entrance_visible(20,23,flags,ys,~0u,0));
    assert(!rgds_fix_entrance_visible(-1,23,flags,ys,~0u,0));
    assert(!rgds_fix_entrance_visible(3,24,flags,ys,~0u,0));
    assert(!rgds_fix_entrance_visible(3,-1,flags,ys,~0u,0));
    assert(rgds_fix_floor_under_water(95,100,10,1));
    assert(!rgds_fix_floor_under_water(95,100,10,0));
    assert(!rgds_fix_floor_under_water(115,100,10,1));
    assert(!rgds_fix_floor_under_water(95,100,-10,1));
    for(int swing=0;swing<2;swing++)for(int adjust=0;adjust<2;adjust++)
      for(int hand=0;hand<2;hand++)for(int shield=0;shield<2;shield++)for(int melee=0;melee<2;melee++){
        if(swing&&adjust)continue;
        assert(rgds_fix_fidget_allowed(swing,adjust,hand,shield,melee,0)==
            ((!swing&&!adjust)||(hand&&(adjust||melee))));
        assert(rgds_fix_fidget_allowed(swing,adjust,hand,shield,melee,1)==
            ((!swing&&!adjust)||(swing?melee:(hand&&shield))));
      }
    /* All normal, legacy-overlap, completed and inconsistent states. */
    for(int stage=0;stage<2;stage++)for(int owns=0;owns<2;owns++)
      for(int merchant=0;merchant<2;merchant++)for(int level=-1;level<5;level++){
        assert(rgds_fix_nut_reward_allowed(0,stage,owns,merchant,level)==!stage);
        assert(rgds_fix_nut_reward_allowed(1,stage,owns,merchant,level)==
            ((!merchant||owns)&&level>=0&&level<3&&level==owns+merchant));
      }
    assert(rgds_fix_nut_reward_allowed(1,1,0,0,0)); /* saw, no nuts */
    assert(rgds_fix_nut_reward_allowed(1,1,1,0,1)); /* saw, base nuts */
    assert(rgds_fix_nut_reward_allowed(1,1,1,1,2)); /* saw plus merchant */
    assert(!rgds_fix_nut_reward_allowed(1,1,1,0,2)); /* legitimate stage reward */
    assert(!rgds_fix_nut_reward_allowed(1,1,1,1,3)); /* both upgrades */
    assert(!rgds_fix_nut_reward_allowed(1,0,1,0,2)); /* grant happened, flag not yet set */
    for(int fast=0;fast<2;fast++)for(int cap=0;cap<=200;cap+=20)
      for(int rupees=0;rupees<cap;rupees+=7)for(int acc=1;acc<=30;acc++){
        short a=(short)acc,r=(short)rupees;
        rgds_fix_rupee_gain_step(fast,&a,&r,cap);
        int step=fast?5:1,room=cap-rupees;
        if(step>acc)step=acc;
        if(step>room)step=room;
        if(step<1)step=1;
        assert(a==acc-step&&r==rupees+step&&r<=cap&&a>=0);
      }
    for(int fast=0;fast<2;fast++)for(int rupees=1;rupees<=120;rupees+=11)
      for(int neg=1;neg<=120;neg++){
        short a=(short)-neg,r=(short)rupees;
        rgds_fix_rupee_loss_step(fast,&a,&r);
        int ea=-neg,er=rupees;
        if(fast&&ea>-50){
          int step=5;
          if(step>-ea)step=-ea;
          if(step>er)step=er;
          ea+=step;er-=step;
        } else if(ea<=-50){
          ea+=10;er-=10;
          if(er<0)er=0;
        } else {ea++;er--;}
        assert(a==ea&&r==er&&r>=0);
      }
    char dir[]="/tmp/rgds-fixes-XXXXXX",path[512];
    assert(mkdtemp(dir)); snprintf(path,sizeof path,"%s/options.txt",dir);
    assert(rgds_settings_load(path));
    int (*getters[])(void)={PortRgds_FixZoraHintEnabled,PortRgds_FixWaterSpawnsEnabled,PortRgds_FixPauseLREnabled,PortRgds_FixEntranceIconsEnabled,PortRgds_FixGerudoClothesEnabled,PortRgds_FixTwoHandedIdleEnabled,PortRgds_FixDekuNutUpgradeEnabled,PortRgds_FixFloorSwitchesEnabled,PortRgds_FixDaruniaDanceEnabled,PortRgds_FixSleepingEyesEnabled,PortRgds_FixCameraDriftEnabled,PortRgds_FixCameraSwingEnabled,PortRgds_FixLedgeSwingEnabled,PortRgds_FixVineFallEnabled,PortRgds_FixSurfaceHopEnabled,PortRgds_FixGravediggingTourEnabled,PortRgds_FixVanishingPathsEnabled};
    struct RgdsSettings preset;
    for(int i=0;i<17;i++){
        assert(!getters[i]());
        assert(rgds_settings_set(RGDS_FIX_ZORA_HINT+i,1));
        assert(!getters[i]()); /* unregistered options remain inactive */
    }
    struct RgdsCapabilities caps={0};
    for(int k=RGDS_FIX_ZORA_HINT;k<RGDS_OPTION_COUNT;k++)caps.enabled[k]=1;
    rgds_settings_set_capabilities(&caps);
    assert(!rgds_settings_option_available((enum RgdsOption)-1));
    assert(!rgds_settings_option_available(RGDS_OPTION_COUNT));
    assert(RGDS_CAP(64)==0&&RGDS_CAP(-1)==0);
    assert(rgds_settings_get_capabilities().enabled[RGDS_FIX_VINE_FALL]);
    assert(RGDS_FIX_SURFACE_HOP==62);
    assert(rgds_settings_get_capabilities().enabled[RGDS_FIX_SURFACE_HOP]);
    assert(RGDS_FIX_GRAVEDIGGING_TOUR==63);
    assert(rgds_settings_get_capabilities().enabled[RGDS_FIX_GRAVEDIGGING_TOUR]);
    assert(PortRgds_FixGravediggingTourEnabled());
    assert(RGDS_FIX_VANISHING_PATHS==64&&PortRgds_FixVanishingPathsEnabled());
    rgds_settings_capabilities(UINT64_MAX);
    assert(!PortRgds_FixVanishingPathsEnabled());
    assert(PortRgds_FixGravediggingTourEnabled());
    assert(PortRgds_FixSurfaceHopEnabled());
    rgds_settings_set_capabilities(&caps);
    assert(rgds_settings_save(path));
    assert(rgds_settings_load(path));
    struct RgdsSettingsMenu menu;struct RgdsSettingsRow rows[17];
    int seen[17]={0};
    for(int cat=RGDS_CAT_FIX_GAMEPLAY;cat<=RGDS_CAT_FIX_CAMERA;cat++){
        rgds_settings_menu_open(&menu);menu.category=cat;
        int n=rgds_settings_menu_rows(&menu,rows,17);assert(n>0);
        for(int i=0;i<n;i++){
            int idx=rows[i].option-RGDS_FIX_ZORA_HINT;
            assert(idx>=0&&idx<17&&++seen[idx]==1&&rows[i].value==1);
        }
    }
    rgds_settings_vanilla(&preset);
    for(int i=0;i<17;i++){
        assert(getters[i]()&&seen[i]==1);
        assert(!preset.value[RGDS_FIX_ZORA_HINT+i]);
    }
    assert(!unlink(path)&&!rmdir(dir));
    puts("Miyoo fixes: seventeen toggles, indices 63/64, vanilla, persistence, grouped fix pages and progression PASS");
    return 0;
}
