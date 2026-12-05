#define _POSIX_C_SOURCE 200809L
#include "banana_platform.h"
#include "banana_input_remap.h"
#include "banana_physical_input.h"
#include "banana_hotkeys.h"
#include "frame_clock.h"
#include "gfx_rgds_gles.h"
#include "rgds_settings.h"
#include "port_minimap.h"
#include <SDL.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

PortMinimap gPortMinimap;
PortFloorMap gPortFloorMap;
int gPortMinimapOnBottom=1,gPortHudKeys=-1,gPortHudNavi,gPortHudTop=1;
const unsigned char *gPortHudIconSeg;
unsigned gPortHudSerial;
volatile int gPortTouchOcarina,gPortTouchBoots,gPortTouchPage=-1,gPortFloorReq=-1;
volatile int gPortTouchAssignC=-1,gPortTouchAssignSlot=-1,gPortTouchEquip=-1;
void Port_GetHudInfo(PortHudInfo *h){memset(h,0,sizeof *h);h->valid=1;h->health=h->healthCapacity=48;h->cItem[0]=h->cItem[1]=h->cItem[2]=255;h->cAmmo[0]=h->cAmmo[1]=h->cAmmo[2]=-1;h->keys=-1;}
const unsigned char *Port_GetItemIcon(int id){(void)id;return NULL;}

static uint64_t fake_now;
static uint64_t fake_now_cb(void *ctx){(void)ctx;return fake_now;}
static int fake_wait_cb(void *ctx,uint64_t until){(void)ctx;if(until>fake_now)fake_now=until;return 1;}
static int fake_logic_cb(void *ctx){(void)ctx;fake_now+=1000000ULL;return 1;}
static int fake_draw_cb(void *ctx,unsigned n,unsigned d){(void)ctx;(void)n;(void)d;fake_now+=500000ULL;return 1;}
static int fake_present_cb(void *ctx){(void)ctx;fake_now+=200000ULL;return 1;}
static void fake_discard_cb(void *ctx){(void)ctx;}

int main(void){
    /* 1. Settings defaults, multi-digit persistence, and audio channel gains */
    char dir[]="/tmp/rgds-phase3-test-XXXXXX";
    assert(mkdtemp(dir)!=NULL);
    char path[512];
    snprintf(path,sizeof path,"%s/options.txt",dir);

    struct RgdsSettings def;
    rgds_settings_defaults(&def);
    assert(def.value[RGDS_VOL_MASTER]==100);
    assert(def.value[RGDS_VOL_MUSIC]==100);
    assert(def.value[RGDS_VOL_SFX]==100);
    assert(def.value[RGDS_DEADZONE]==0);
    assert(def.value[RGDS_SENSITIVITY]==100);
    assert(def.value[RGDS_LOW_HEALTH_ALARM]==1);
    assert(def.value[RGDS_CRIT_HEALTH_SHAKE]==1);
    assert(def.value[RGDS_INVERT_AIM_Y]==0);
    assert(def.value[RGDS_BOW_RETICLE]==0);
    assert(def.value[RGDS_HOOKSHOT_RANGE]==0);

    assert(rgds_settings_load(path));
    assert(fabsf(PortRgds_AudioChannelGain(0)-1.0f)<1e-6f);
    assert(fabsf(PortRgds_AudioChannelGain(1)-1.0f)<1e-6f);

    assert(rgds_settings_set(RGDS_VOL_MASTER,50));
    assert(rgds_settings_set(RGDS_VOL_MUSIC,80));
    assert(rgds_settings_set(RGDS_VOL_SFX,0));
    assert(fabsf(PortRgds_AudioChannelGain(0)-0.40f)<1e-6f);
    assert(fabsf(PortRgds_AudioChannelGain(1)-0.00f)<1e-6f);

    assert(rgds_settings_set(RGDS_VOL_MASTER,0));
    assert(rgds_settings_set(RGDS_VOL_SFX,100));
    assert(fabsf(PortRgds_AudioChannelGain(0)-0.0f)<1e-6f);
    assert(fabsf(PortRgds_AudioChannelGain(1)-0.0f)<1e-6f);

    assert(rgds_settings_set(RGDS_VOL_MASTER,100));
    assert(rgds_settings_set(RGDS_VOL_MUSIC,0));
    assert(rgds_settings_set(RGDS_VOL_SFX,100));
    assert(fabsf(PortRgds_AudioChannelGain(0)-0.0f)<1e-6f);
    assert(fabsf(PortRgds_AudioChannelGain(1)-1.0f)<1e-6f);

    assert(rgds_settings_set(RGDS_DEADZONE,20));
    assert(rgds_settings_set(RGDS_SENSITIVITY,150));
    assert(rgds_settings_set(RGDS_REMAP_LT,RGDS_ACT_CUP));
    assert(rgds_settings_save(path));
    assert(rgds_settings_set(RGDS_VOL_MUSIC,100));
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_VOL_MUSIC)==0);
    assert(rgds_settings_get(RGDS_DEADZONE)==20);
    assert(rgds_settings_get(RGDS_SENSITIVITY)==150);
    assert(rgds_settings_get(RGDS_REMAP_LT)==RGDS_ACT_CUP);

    /* 2. Analog conditioning (deadzone & sensitivity).
     * Zero is a configuration change, NOT a new response curve.
     * Exact digital center is zero, while small movements are subject
     * only to existing signed output quantization. Physical drift and
     * in-game slow walk/aim require a real controller. */
    for(int max=80;max<=127;max+=47){
        assert(rgds_condition_axis(0,max,0,100)==0);
        for(int raw=-32768;raw<=32767;raw++){
            int magnitude=raw<0?-raw:raw;
            int expected=magnitude>=32767?max:magnitude*max/32767;
            assert(rgds_condition_axis(raw,max,0,100)==(raw<0?-expected:expected));
        }
    }
    assert(rgds_condition_axis(410,80,0,100)==1);
    assert(rgds_condition_axis(-410,80,0,100)==-1);
    assert(rgds_condition_axis(3000,80,0,100)==7);
    assert(rgds_condition_axis(3000,127,0,100)==11);
    assert(rgds_condition_axis(3000,80,12,100)==0);
    assert(rgds_condition_axis(-3000,80,12,100)==0);
    assert(rgds_condition_axis(32767,80,12,100)==80);
    assert(rgds_condition_axis(-32767,80,12,100)==-80);
    assert(rgds_condition_axis(18000,80,12,150)>rgds_condition_axis(18000,80,12,100));
    assert(rgds_condition_axis(32767,80,12,150)==80); /* clamped */

    /* 3. Ocarina note loss prevention (latch B and C-buttons between 20 Hz ticks) */
    struct RgdsPhysicalLatch latch={0};
    rgds_physical_latch_bind(&latch,1,7);
    rgds_physical_latch_down(&latch,7,RGDS_PHYSICAL_B);
    rgds_physical_latch_down(&latch,7,0x0008); /* C-Up */
    rgds_physical_latch_down(&latch,7,0x0004); /* C-Down */
    rgds_physical_latch_down(&latch,7,0x0002); /* C-Left */
    rgds_physical_latch_down(&latch,7,0x0001); /* C-Right */
    assert(rgds_physical_latch_commit(&latch,0)==(RGDS_PHYSICAL_B|0x000Fu));
    assert(rgds_physical_latch_commit(&latch,0)==0);

    /* 4. Hotkey protection: F1+Start and F2+Start never blocked */
    struct RgdsBananaHotkeys hk={0};
    rgds_hotkeys_event(&hk,SDL_CONTROLLER_BUTTON_GUIDE,1,SDL_CONTROLLER_BUTTON_GUIDE,SDL_CONTROLLER_BUTTON_START);
    rgds_hotkeys_event(&hk,SDL_CONTROLLER_BUTTON_START,1,SDL_CONTROLLER_BUTTON_GUIDE,SDL_CONTROLLER_BUTTON_START);
    assert(rgds_hotkeys_blocks(&hk,SDL_CONTROLLER_BUTTON_START));
    assert((rgds_hotkeys_take(&hk)&RGDS_HOTKEY_QUIT)!=0);
    rgds_hotkeys_reset(&hk);
    rgds_hotkeys_f2_event(&hk,1,SDL_CONTROLLER_BUTTON_START,1);
    assert((rgds_hotkeys_take(&hk)&RGDS_HOTKEY_SETTINGS)!=0);

    /* 5. Frame clock resume re-anchors without catchup burst */
    struct RgdsFrameClock fc;
    fake_now=1000000000ULL;
    rgds_frame_clock_init(&fc,fake_now);
    static const struct RgdsFrameOps fops={
        fake_now_cb,fake_wait_cb,fake_logic_cb,fake_draw_cb,fake_present_cb,NULL,fake_discard_cb,NULL
    };
    assert(rgds_frame_clock_step(&fc,&fops,NULL));
    fake_now+=5000000000ULL; /* simulate 5s suspend */
    rgds_frame_clock_resume(&fc,fake_now);
    uint64_t before_overrun=fc.timing.overrun_updates;
    assert(rgds_frame_clock_step(&fc,&fops,NULL));
    assert(fc.timing.overrun_updates==before_overrun);

    /* 6. Platform + Audio resync + GLES verify on resume */
    assert(rgds_platform_open(1));
    Port3ds_AudioInit();
    assert(Port3ds_AudioReady());
    int16_t pcm[1024]={0};
    for(int i=0;i<1024;i++)pcm[i]=(int16_t)(i&255);
    Port3ds_AudioSubmit(pcm,512);
    Port3ds_AudioSubmit(pcm,512);
    struct RgdsAudioStats st0=rgds_audio_stats();
    assert(st0.started==1&&st0.queued_frames>0);
    rgds_platform_on_suspend();
    uint64_t submitted=rgds_audio_stats().submitted_frames;
    Port3ds_AudioSubmit(pcm,512);
    assert(rgds_audio_stats().submitted_frames==submitted);
    assert(rgds_platform_on_resume());
    struct RgdsAudioStats st1=rgds_audio_stats();
    assert(st1.resyncs==st0.resyncs+1&&st1.queued_frames==0&&st1.empty_queue_observations==st0.empty_queue_observations);
    assert(rgds_gles_verify_state());
    Port3ds_AudioSubmit(pcm,512);Port3ds_AudioSubmit(pcm,512);
    assert(rgds_audio_stats().submitted_frames==submitted+1024&&rgds_audio_stats().started);
    rgds_platform_close();

    unlink(path);
    rmdir(dir);
    puts("PASS: phase3 suspend/resume, input remap/deadzone/sensitivity/ocarina latch, and independent audio channels");
    return 0;
}
