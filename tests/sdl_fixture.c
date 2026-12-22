#define _POSIX_C_SOURCE 200809L
#include <signal.h>
void rgds_platform_test_request_exit(void);
int rgds_platform_test_settings_feedback(void);
#include "rgds_panel.h"
#include "rgds_settings.h"
#include "rgds_settings_panel.h"
#include "perf_overlay.h"
#include "dobra_frame.h"
#include "banana_platform.h"
#include "platform_display.h"
#include "platform_ui.h"
#include "gfx_rgds_gles.h"
#include "port_minimap.h"
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
/* These SDL2 APIs exist in the linked library but are omitted from the
 * deliberately small local contract header. Only query device metadata;
 * the fixture never opens or sends input to host devices. */
extern Uint16 SDL_JoystickGetDeviceVendor(int device_index);
extern Uint16 SDL_JoystickGetDeviceProduct(int device_index);
PortMinimap gPortMinimap;
PortFloorMap gPortFloorMap;
int gPortMinimapOnBottom=1,gPortHudKeys=-1,gPortHudNavi,gPortHudTop=1;
const unsigned char *gPortHudIconSeg;
unsigned gPortHudSerial;
extern unsigned gPortPlaySerial;
extern int gPortInCutscene;
extern void PortRgds_ResetGameUI(void);
extern volatile int gPortAudioResync;
volatile int gPortTouchOcarina,gPortTouchBoots,gPortTouchPage=-1,gPortFloorReq=-1;
volatile int gPortTouchAssignC=-1,gPortTouchAssignSlot=-1,gPortTouchEquip=-1;
void Port_GetHudInfo(PortHudInfo *h){memset(h,0,sizeof *h);h->valid=1;h->touchSafe=1;h->health=h->healthCapacity=48;h->cItem[0]=h->cItem[1]=h->cItem[2]=255;h->cAmmo[0]=h->cAmmo[1]=h->cAmmo[2]=-1;h->keys=-1;}
const unsigned char *Port_GetItemIcon(int id){(void)id;return NULL;}
static unsigned char map_bytes[128];
static void touch(Uint32 type,float x,float y){SDL_Event e={0};e.tfinger.type=type;e.tfinger.touchId=1;e.tfinger.fingerId=0x123456789LL;e.tfinger.x=x;e.tfinger.y=y;assert(SDL_PushEvent(&e)==1);}
static SDL_Joystick *virtual_gamepad(int *device_index){
    int index=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,15,1);
    assert(index>=0);
    *device_index=index;
    SDL_Joystick *joy=SDL_JoystickOpen(index);assert(joy);
    char guid[33],mapping[512];
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joy),guid,sizeof guid);
    /* SDL 2.30 appends crc metadata, so keep the mapping's trailing comma. */
    int n=snprintf(mapping,sizeof mapping,
        "%s,RGDS SDL fixture,a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"
        "leftshoulder:b7,rightshoulder:b8,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,"
        "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:+a4,righttrigger:+a5,",guid);
    assert(n>0&&(size_t)n<sizeof mapping);
    assert(SDL_GameControllerAddMapping(mapping)>=0);
    SDL_JoystickClose(joy);
    return SDL_JoystickOpen(index);
}
static void isolate_host_gamecontrollers(void){
    /* The platform picks the first SDL game controller. SDL device order is
     * host-dependent, so hide every controller already present before the
     * platform initializes. The test's subsequently attached virtual pad
     * remains eligible and is the only controller the platform can select. */
    assert(SDL_Init(SDL_INIT_GAMECONTROLLER|SDL_INIT_EVENTS)==0);
    char ignored[4096]={0};size_t used=0;
    int count=SDL_NumJoysticks();
    for(int i=0;i<count;i++){
        Uint16 vendor=SDL_JoystickGetDeviceVendor(i);
        Uint16 product=SDL_JoystickGetDeviceProduct(i);
        if(!vendor&&!product)continue; /* Do not mask SDL's later virtual pad. */
        int n=snprintf(ignored+used,sizeof ignored-used,"%s0x%04x/0x%04x",
                       used?",":"",vendor,product);
        assert(n>0&&(size_t)n<sizeof ignored-used);
        used+=(size_t)n;
    }
    SDL_Quit();
    if(used)
        assert(SDL_setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES",ignored,1)==0);
    else
        assert(SDL_setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES","",1)==0);
}
static void handheld_joystick_hint_case(const char *override,int expected){
    pid_t child=fork();assert(child>=0);
    if(child==0){
        if(override)assert(setenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS",override,1)==0);
        else assert(unsetenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS")==0);
        assert(rgds_display_prepare_handheld());
        assert(getenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"));
        assert(!strcmp(getenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"),expected?"1":"0"));
        assert((SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,SDL_FALSE)!=SDL_FALSE)==expected);
        _exit(0);
    }
    int status=0;
    assert(waitpid(child,&status,0)==child);
    assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
}
static void virtual_button(SDL_Joystick *joy,int button,int down){
    assert(SDL_JoystickSetVirtualButton(joy,button,(Uint8)down)==0);
    SDL_JoystickUpdate();
}
static void virtual_axis(SDL_Joystick *joy,int axis,Sint16 value){
    assert(SDL_JoystickSetVirtualAxis(joy,axis,value)==0);
    SDL_JoystickUpdate();
}
static void push_mouse_click(int logical_x,int logical_y){
    SDL_Event e={0};e.button.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
    e.button.x=logical_x*2;e.button.y=480+logical_y*2;assert(SDL_PushEvent(&e)==1);
}
static void mouse_click(int logical_x,int logical_y){
    push_mouse_click(logical_x,logical_y);
    rgds_platform_menu_tick();
}
static int settings_tap(struct RgdsSettingsPanel *p,int x,int y){
    struct RgdsTouch t;
    rgds_touch_reset(&t);
    rgds_touch_bottom(&t,RGDS_TOUCH_DOWN,1,x,y);
    rgds_touch_bottom(&t,RGDS_TOUCH_UP,1,x,y);
    return rgds_settings_panel_input(p,&t,"options.txt");
}
static int accept_settings_candidate(const struct RgdsSettings *candidate,void *ctx){
    (void)candidate;(void)ctx;return 1;
}
static void export_ui_preview(const char *name,const uint8_t *rgba){
    const char *dir=getenv("RGDS_MENU_PREVIEW_DIR");
    if(!dir||!*dir)return;
    char path[1024];int n=snprintf(path,sizeof path,"%s/%s.ppm",dir,name);
    assert(n>0&&(size_t)n<sizeof path);
    FILE *file=fopen(path,"wb");assert(file);
    assert(fprintf(file,"P6\n320 240\n255\n")>0);
    for(size_t i=0;i<320u*240u*4u;i+=4)assert(fwrite(rgba+i,1,3,file)==3);
    assert(!fclose(file));
}
static int ui_pixel_differs(const uint8_t *a,const uint8_t *b,int x,int y){
    size_t i=((size_t)y*320u+(size_t)x)*4u;
    return memcmp(a+i,b+i,3)!=0;
}
static int ui_light_pixels(const uint8_t *rgba,int x0,int x1,int y0,int y1){
    int count=0;
    for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
        const uint8_t *p=rgba+((size_t)y*320u+(size_t)x)*4u;
        if(p[0]>180&&p[1]>180&&p[2]>160)count++;
    }
    return count;
}
static void assert_exit_labels(const uint8_t *rgba){
    assert(ui_light_pixels(rgba,78,117,140,160)>0);
    assert(ui_light_pixels(rgba,198,254,140,160)>0);
    assert(ui_light_pixels(rgba,149,174,140,160)==0);
}
/* Actual production lower-panel painter. Capture no game assets or save data. */
static void preview_menu(const char *name,struct RgdsSettingsPanel *p){
    static uint8_t bg[320*240*4],snapshot[320*240*4];
    memset(bg,0,sizeof bg);p->visible=0;
    assert(rgds_settings_panel_draw(p,bg,1));
    memcpy(snapshot,p->rgba,sizeof snapshot);
    assert(!rgds_settings_panel_draw(p,bg,0));
    memset(bg,0x75,sizeof bg);p->visible=0;
    assert(rgds_settings_panel_draw(p,bg,1));
    assert(!memcmp(snapshot,p->rgba,sizeof snapshot));
    for(size_t i=3;i<sizeof p->rgba;i+=4)assert(p->rgba[i]==255);
    export_ui_preview(name,p->rgba);
}
static void preview_all_menus(void){
    static struct RgdsSettingsPanel p;
    const struct RgdsCapabilities normal=rgds_settings_get_capabilities();
    rgds_settings_panel_reset(&p);rgds_settings_menu_open(&p.menu);
    preview_menu("normal-presets",&p);
    p.menu.error=RGDS_SETTINGS_FEEDBACK_SYNC_PENDING;
    preview_menu("sync-pending",&p);
    p.menu.error=RGDS_SETTINGS_FEEDBACK_NONE;
    p.menu.category=RGDS_CAT_DISPLAY;preview_menu("normal-display",&p);
    p.menu.category=RGDS_CAT_ADVANCED;preview_menu("normal-advanced",&p);
    struct RgdsCapabilities synthetic;memset(synthetic.enabled,1,sizeof synthetic.enabled);
    rgds_settings_set_capabilities(&synthetic);
    static const char *const names[]={"presets","display","controls","audio","game","advanced","mapping","extras","gameplay-fixes","visual-fixes","camera-fixes"};
    for(int cat=0;cat<RGDS_CAT_COUNT;cat++){
        rgds_settings_menu_open(&p.menu);p.menu.category=cat;
        p.menu.selected=0;p.menu.scroll=0;
        struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
        int n=rgds_settings_menu_rows(&p.menu,rows,RGDS_OPTION_COUNT);
        assert(n>0);
        char name[64];snprintf(name,sizeof name,"synthetic-%s-first",names[cat]);
        preview_menu(name,&p);
        if(n>RGDS_MENU_VISIBLE_ROWS){
            assert(rgds_settings_menu_nav(&p.menu,0,-1,0,0,NULL,NULL,NULL));
            assert(p.menu.selected==n-1);
            assert(p.menu.scroll==n-RGDS_MENU_VISIBLE_ROWS);
            assert(p.menu.selected-p.menu.scroll==RGDS_MENU_VISIBLE_ROWS-1);
            snprintf(name,sizeof name,"synthetic-%s-last",names[cat]);
            preview_menu(name,&p);
        }
    }
    rgds_settings_menu_open(&p.menu);p.menu.category=RGDS_CAT_MAPPING;
    assert(rgds_settings_menu_nav(&p.menu,0,0,0,5,NULL,NULL,NULL)&&p.menu.mapping_active);
    assert(rgds_settings_menu_nav(&p.menu,0,0,1,0,NULL,NULL,NULL));
    preview_menu("mapping-conflict",&p);
    rgds_settings_menu_open(&p.menu);p.menu.category=RGDS_CAT_CONTROLS;p.menu.restore_pending=1;
    preview_menu("restore-controls",&p);
    rgds_settings_set_capabilities(&normal);
    puts("PASS: actual settings painter, all categories and end pages, opaque pixels, no idle redraw");
}
static void test_ui_owner(void){
    static struct RgdsPlatformUi u;
    rgds_ui_begin(&u);rgds_ui_init_panels(&u);
    assert(!rgds_ui_is_open(&u));
    struct RgdsUiTouchResult r=rgds_ui_finger(&u,RGDS_TOUCH_DOWN,101,.03,.03,640,960,1);
    assert(!r.opened&&!r.accepted);
    r=rgds_ui_finger(&u,RGDS_TOUCH_DOWN,102,.03,.51,640,960,0);
    assert(!r.opened&&r.accepted);
    (void)rgds_ui_finger(&u,RGDS_TOUCH_UP,102,.03,.51,640,960,0);
    rgds_ui_cancel_touch(&u);
    r=rgds_ui_finger(&u,RGDS_TOUCH_DOWN,103,.03,.51,640,960,1);
    assert(r.opened&&r.swallowed&&rgds_ui_is_open(&u));
    assert(u.settings_contact==103&&!u.touch.queued);
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,103,.03,.51,640,960,1);
    assert(r.swallowed&&u.settings_contact==-1&&!u.touch.queued);
    struct RgdsUiNavigation *n=&u.menu_input;
    assert(n->release_pending&&!n->armed);
    assert(!rgds_ui_menu_edges(n,256,256,1,10)&&!n->armed);
    assert(!rgds_ui_menu_edges(n,0,0,0,11)&&n->armed);
    assert(rgds_ui_menu_edges(n,2,0,0,12)==2);
    assert(!rgds_ui_menu_edges(n,2,0,0,350000011));
    assert(rgds_ui_menu_edges(n,2,0,0,350000012)==2);
    assert(!rgds_ui_menu_edges(n,2,0,0,440000011));
    assert(rgds_ui_menu_edges(n,2,0,0,440000012)==2);
    assert(!rgds_ui_menu_edges(n,0,0,0,440000013)&&!n->repeat_at);
    rgds_ui_release_gate(n,256,0);assert(n->release_pending);
    rgds_ui_release_gate(n,0,1);assert(n->release_pending);
    rgds_ui_release_gate(n,0,0);assert(!n->release_pending);
    rgds_ui_reset_input(&u);assert(!n->armed&&!u.touch.held);
    /* Isolate scene reset from the earlier menu gesture and contact. */
    u.settings.menu.open=0;
    rgds_ui_cancel_touch(&u);u.settings_contact=-1;
    rgds_ui_reset_input(&u);
    assert(!rgds_ui_is_open(&u)&&!u.touch.held&&u.settings_contact==-1&&!n->armed);
    /* A scene reset must retire a stale swallowed SETTINGS contact ID too. */
    u.settings_contact=777;
    (void)rgds_ui_reset_scene(&u,0);
    assert(u.settings_contact==-1&&!u.touch.held&&!n->armed);
    r=rgds_ui_finger(&u,RGDS_TOUCH_DOWN,777,.5,.75,640,960,0);
    assert(!r.swallowed&&r.accepted);
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,777,.5,.75,640,960,0);
    assert(!r.swallowed&&r.accepted&&u.settings_contact==-1&&!u.touch.held);
    /* reset_scene may have already produced the same pixels and therefore
     * legitimately skipped its redraw; explicitly restore the current scene. */
    rgds_ui_draw_restore(&u,0);
    static uint8_t resting[320*240*4],cancel_preview[320*240*4],yes_preview[320*240*4];
    memcpy(resting,rgds_ui_pixels(&u),sizeof resting);
    rgds_ui_request_exit(&u);
    assert(u.exit_confirm==1&&!rgds_ui_exit_confirmed(&u)); /* cancel is default */
    assert(rgds_ui_draw(&u,0));
    assert(!rgds_ui_draw(&u,0)); /* no repeated upload while modal is idle */
    /* The modal's central panel must be real, opaque pixels above the normal
     * lower-screen image, not merely a state transition or button highlight. */
    size_t center=((size_t)125*320u+160u)*4u;
    assert(rgds_ui_pixels(&u)[center+3]==255);
    assert(ui_pixel_differs(rgds_ui_pixels(&u),resting,160,125));
    memcpy(cancel_preview,rgds_ui_pixels(&u),sizeof cancel_preview);
    assert_exit_labels(cancel_preview);
    export_ui_preview("exit-cancel-selected",cancel_preview);
    assert(rgds_ui_exit_button(&u,4)&&u.exit_confirm==2); /* select YES */
    assert(rgds_ui_draw(&u,0));
    assert(rgds_ui_pixels(&u)[center+3]==255);
    assert(ui_pixel_differs(rgds_ui_pixels(&u),cancel_preview,60,145));
    memcpy(yes_preview,rgds_ui_pixels(&u),sizeof yes_preview);
    assert_exit_labels(yes_preview);
    export_ui_preview("exit-yes-selected",yes_preview);
    rgds_ui_exit_cancel(&u);
    assert(rgds_ui_draw(&u,0));
    /* The UI owner clears this only after presenting the restored frame. */
    assert(!u.exit_confirm&&u.exit_restore_pending);
    assert(!memcmp(rgds_ui_pixels(&u),resting,sizeof resting));
    assert(!rgds_ui_draw(&u,0)); /* restored resting image is also idle */
    rgds_ui_request_exit(&u); /* the keyboard-edge cases require a live modal */
    struct RgdsUiNavigation exit_keys={0};
    assert(!rgds_ui_menu_edges(&exit_keys,0,0,0,1)); /* release opening chord */
    assert(rgds_ui_exit_button(&u,rgds_ui_menu_edges(&exit_keys,8,8,0,2))&&u.exit_confirm==1); /* right selects CANCEL */
    assert(!rgds_ui_menu_edges(&exit_keys,8,8,0,3)); /* held right cannot repeat */
    assert(!rgds_ui_menu_edges(&exit_keys,0,0,0,4));
    assert(rgds_ui_exit_button(&u,rgds_ui_menu_edges(&exit_keys,4,4,0,5))&&u.exit_confirm==2); /* left selects YES */
    assert(!rgds_ui_exit_confirmed(&u));
    assert(!rgds_ui_menu_edges(&exit_keys,4,4,0,6)); /* held left cannot repeat */
    assert(!rgds_ui_menu_edges(&exit_keys,0,0,0,7));
    assert(rgds_ui_exit_button(&u,rgds_ui_menu_edges(&exit_keys,64,64,0,8))&&rgds_ui_exit_confirmed(&u));
    rgds_ui_exit_cancel(&u);
    rgds_ui_request_exit(&u);
    r=rgds_ui_finger(&u,RGDS_TOUCH_DOWN,901,.28,.8125,640,960,0);
    assert(r.swallowed&&u.exit_confirm==1);
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,901,.28,.8125,640,960,0);
    assert(r.swallowed&&rgds_ui_exit_confirmed(&u)); /* touch YES */
    rgds_ui_exit_cancel(&u);
    rgds_ui_request_exit(&u);
    r=rgds_ui_finger(&u,RGDS_TOUCH_DOWN,902,.7,.8125,640,960,0);
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,902,.7,.8125,640,960,0);
    assert(r.swallowed&&!u.exit_confirm); /* touch CANCEL */
    rgds_ui_request_exit(&u);
    (void)rgds_ui_finger(&u,RGDS_TOUCH_DOWN,903,.28,.8125,640,960,0);
    (void)rgds_ui_finger(&u,RGDS_TOUCH_MOVE,903,.30,.82,640,960,0);
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,903,.30,.82,640,960,0);
    assert(r.swallowed&&u.exit_confirm==1); /* drag does not activate */
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,904,.28,.8125,640,960,0);
    assert(r.swallowed&&u.exit_confirm==1); /* orphan release is ignored */
    (void)rgds_ui_finger(&u,RGDS_TOUCH_DOWN,905,.28,.8125,640,960,0);
    rgds_ui_cancel_touch(&u); /* focus/lid cancellation retires the contact */
    r=rgds_ui_finger(&u,RGDS_TOUCH_UP,905,.28,.8125,640,960,0);
    assert(r.swallowed&&u.exit_confirm==1);
    rgds_ui_exit_cancel(&u);rgds_ui_request_exit(&u);
    assert(rgds_ui_exit_button(&u,64)&&!u.exit_confirm); /* A on default CANCEL cancels */
    u.menu_input.release_pending=0; /* prove request_exit arms a fresh gate */
    rgds_ui_request_exit(&u);
    assert(rgds_ui_exit_button(&u,128)&&!u.exit_confirm); /* B always cancels */
    assert(u.menu_input.release_pending);
    rgds_ui_release_gate(&u.menu_input,128,0); /* B still held */
    assert(u.menu_input.release_pending);
    rgds_ui_release_gate(&u.menu_input,0,0); /* only release rearms navigation */
    assert(!u.menu_input.release_pending);
    u.exit_confirm=3;u.exit_drawn=3;u.exit_restore_pending=1;
    rgds_ui_begin(&u);
    assert(!u.exit_confirm&&u.exit_drawn==-1&&!u.exit_restore_pending&&u.exit_contact==-1);
    puts("PASS: UI owner, touch isolation and deterministic menu repeat/release");
}
int main(void){
    rgds_settings_set_resolution_mask(0x07);
    assert(rgds_settings_resolution_available(0)&&rgds_settings_resolution_available(1)&&
           rgds_settings_resolution_available(2)&&!rgds_settings_resolution_available(3));
    rgds_settings_set_resolution_mask(0x0f);
    for(int mode=0;mode<4;mode++)assert(rgds_settings_resolution_available(mode));
    struct RgdsDisplay lost={.pending=1};
    assert(!rgds_display_restore_context(&lost));
    assert(!rgds_display_pending(&lost));
    /* Exercise the handheld-only hint before SDL starts. Forks isolate all
     * environment changes from the desktop/offscreen fixture that follows. */
    handheld_joystick_hint_case(NULL,1);
    handheld_joystick_hint_case("0",0);
    /* Check the actual handheld environment helper without changing the
     * desktop fixture's offscreen SDL/EGL setup. */
    assert(unsetenv("RGDS_DIAG_READBACK")==0);
    const char *const inherited[]={"","0","1"};
    for(unsigned i=0;i<sizeof inherited/sizeof *inherited;i++){
        assert(setenv("SDL_BANANA_READBACK",inherited[i],1)==0);
        assert(rgds_display_protect_zero_copy());
        assert(getenv("SDL_BANANA_READBACK")==NULL);
    }
    assert(setenv("RGDS_DIAG_READBACK","1",1)==0);
    assert(rgds_display_protect_zero_copy());
    assert(!strcmp(getenv("SDL_BANANA_READBACK"),"1"));
    assert(unsetenv("RGDS_DIAG_READBACK")==0);
    assert(rgds_display_protect_zero_copy());
    assert(getenv("SDL_BANANA_READBACK")==NULL);
    test_ui_owner();
    rgds_settings_capabilities(RGDS_CAP(RGDS_FAST_TEXT)|RGDS_CAP(RGDS_SKIP_CS));
    struct RgdsDisplayGeometry original_geometry=rgds_display_classify_geometry(640,960);
    struct RgdsDisplayGeometry plus=rgds_display_classify_geometry(1024,1536);
    struct RgdsDisplayGeometry invalid=rgds_display_classify_geometry(640,480);
    assert(original_geometry.stacked_4_3&&original_geometry.panel_width==640&&original_geometry.panel_height==480);
    assert(plus.stacked_4_3&&plus.panel_width==1024&&plus.panel_height==768);
    assert(!invalid.stacked_4_3&&!invalid.panel_width&&!invalid.panel_height);
    assert(!rgds_platform_display_geometry().stacked_4_3);
    assert(rgds_platform_install_shutdown());
    isolate_host_gamecontrollers();
    assert(rgds_platform_open(1));
    for(int mode=0;mode<4;mode++)assert(rgds_settings_resolution_available(mode));
    struct RgdsDisplayGeometry actual=rgds_platform_display_geometry();
    assert(actual.stacked_4_3&&actual.width==640&&actual.height==960);
    /* A virtual SDL game controller traverses discovery, SDL event delivery,
     * the platform logic tick and the public game-pad ABI. */
    int pad_index=-1;
    SDL_Joystick *pad=virtual_gamepad(&pad_index);assert(pad);
    SDL_GameController *mapped_pad=SDL_GameControllerOpen(pad_index);assert(mapped_pad);
    /* SDL's mapping uses positive half-axes for triggers; put both at their
     * documented negative-end rest value rather than the ambiguous midpoint. */
    virtual_axis(pad,4,-32768);virtual_axis(pad,5,-32768);
    rgds_platform_logic_input();
    virtual_button(pad,6,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0x1000u); /* Start down */
    virtual_button(pad,6,0);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0); /* Start up */
    /* A button held through focus loss remains quarantined after focus
     * returns; a different new button is still delivered independently. */
    virtual_button(pad,6,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0x1000u);
    SDL_Event focus={0};
    focus.type=SDL_WINDOWEVENT;focus.window.type=SDL_WINDOWEVENT;
    focus.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    assert(SDL_PushEvent(&focus)==1);
    rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0);
    assert(PortInput_GetPad(NULL,NULL)==0); /* Held Start stays suspended. */
    focus.window.event=SDL_WINDOWEVENT_FOCUS_GAINED;
    assert(SDL_PushEvent(&focus)==1);
    rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0); /* Held Start remains blocked. */
    virtual_button(pad,11,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0x0008u); /* New button is independent. */
    virtual_button(pad,11,0);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0);
    virtual_button(pad,6,0);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0); /* Release rearms Start only. */
    virtual_button(pad,6,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0x1000u);
    virtual_button(pad,6,0);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0);
    virtual_button(pad,0,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)!=0);
    rgds_platform_on_suspend();
    assert(rgds_platform_on_resume());
    rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0); /* Held A is quarantined across resume. */
    virtual_button(pad,11,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0x0008u); /* A does not block a new D-pad press. */
    virtual_button(pad,11,0);virtual_button(pad,0,0);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0);
    virtual_button(pad,0,1);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)!=0); /* A rearms on its own release. */
    virtual_button(pad,0,0);rgds_platform_logic_input();
    assert(PortInput_GetPad(NULL,NULL)==0);

    /* RT and D-pad-down share N64 C-down (0x0004). Prove the trigger
     * independently while every button and the other trigger are neutral. */
    virtual_axis(pad,5,32767);rgds_platform_logic_input();
    Sint16 right_trigger=SDL_GameControllerGetAxis(mapped_pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    if(right_trigger<=16384)
        fprintf(stderr,"FAIL: SDL mapping righttrigger:+a5 returned %d (expected >16384)\n",
                (int)right_trigger);
    assert(right_trigger>16384);
    assert(PortInput_GetPad(NULL,NULL)==0x0004u);
    virtual_axis(pad,5,-32768);rgds_platform_logic_input();
    right_trigger=SDL_GameControllerGetAxis(mapped_pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    assert(right_trigger<=16384&&PortInput_GetPad(NULL,NULL)==0);
    static const struct {int button;unsigned mask;} dpad[]={
        {11,0x0008u},{12,0x0004u},{13,0x0002u},{14,0x0001u}
    };
    for(unsigned i=0;i<sizeof dpad/sizeof dpad[0];i++){
        virtual_button(pad,dpad[i].button,1);rgds_platform_logic_input();
        assert(PortInput_GetPad(NULL,NULL)==dpad[i].mask);
        virtual_button(pad,dpad[i].button,0);rgds_platform_logic_input();
        assert(PortInput_GetPad(NULL,NULL)==0);
    }
    virtual_button(pad,0,1);virtual_button(pad,1,1);
    virtual_button(pad,2,1);virtual_button(pad,3,1);
    virtual_button(pad,4,1);virtual_button(pad,7,1);virtual_button(pad,8,1);
    virtual_button(pad,11,1);virtual_button(pad,12,1);
    virtual_button(pad,13,1);virtual_button(pad,14,1);
    /* Drive mapped axes to their extrema so SDL versions cannot round a
     * trigger near the platform's >16384 activation threshold differently. */
    virtual_axis(pad,4,32767);virtual_axis(pad,5,32767);
    virtual_axis(pad,0,32767);virtual_axis(pad,1,-32768);
    rgds_platform_logic_input();
    signed char pad_x=0,pad_y=0;
    unsigned pad_buttons=PortInput_GetPad(&pad_x,&pad_y);
    if(pad_buttons!=0xe03fu)
        fprintf(stderr,"FAIL: virtual SDL pad mask expected=0xe03f actual=0x%04x stick=(%d,%d)\n",
                pad_buttons,(int)pad_x,(int)pad_y);
    assert(pad_buttons==0xe03fu);
    assert(pad_x>0&&pad_y>0);
    virtual_button(pad,0,0);virtual_button(pad,1,0);virtual_button(pad,2,0);
    virtual_button(pad,3,0);virtual_button(pad,4,0);virtual_button(pad,7,0);
    virtual_button(pad,8,0);
    virtual_button(pad,11,0);virtual_button(pad,12,0);virtual_button(pad,13,0);
    virtual_button(pad,14,0);virtual_axis(pad,4,-32768);virtual_axis(pad,5,-32768);
    virtual_axis(pad,0,0);virtual_axis(pad,1,0);
    rgds_platform_logic_input();assert(PortInput_GetPad(&pad_x,&pad_y)==0&&!pad_x&&!pad_y);
    SDL_GameControllerClose(mapped_pad);
    SDL_JoystickClose(pad);
    puts("PASS: virtual SDL gamepad Start, independent RT/C-down and D-pad mappings, other buttons and stick axes reach platform logic input");
    struct RgdsDisplay token={.pending=1,.swaps=17};
    rgds_display_consume(&token,0);
    assert(!rgds_display_pending(&token)&&token.swaps==17);
    rgds_display_consume(&token,0);
    assert(token.swaps==17);
    token.pending=1;
    rgds_display_discard(&token);
    assert(!rgds_display_pending(&token)&&token.swaps==17);

    assert((rgds_settings_available()&RGDS_CAP(RGDS_OVERLAY))&&!rgds_perf_overlay_enabled());
    assert((rgds_settings_available()&(RGDS_CAP(RGDS_RESOLUTION)|RGDS_CAP(RGDS_DITHER)))==
        (RGDS_CAP(RGDS_RESOLUTION)|RGDS_CAP(RGDS_DITHER)));
    preview_all_menus();
    PortRgds_HudSessionBegin();
    /* The initial session seed is admitted by the real scene reset. */
    PortRgds_ResetGameUI();gPortPlaySerial++;gPortHudSerial++;
    /* A focus-loss event must block later mouse and finger events in the
     * same SDL batch, and remain blocked until a real focus-gained event. */
    focus.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    assert(SDL_PushEvent(&focus)==1);
    push_mouse_click(20,10); /* Would open settings if routed. */
    touch(SDL_FINGERDOWN,0.09f,0.94f);touch(SDL_FINGERUP,0.09f,0.94f);
    rgds_platform_logic_input();
    assert(!rgds_platform_menu_open()&&!gPortTouchOcarina);
    push_mouse_click(20,10);
    touch(SDL_FINGERDOWN,0.09f,0.94f);touch(SDL_FINGERUP,0.09f,0.94f);
    rgds_platform_logic_input(); /* No gained event: still suspended. */
    assert(!rgds_platform_menu_open()&&!gPortTouchOcarina);
    focus.window.event=SDL_WINDOWEVENT_FOCUS_GAINED;
    assert(SDL_PushEvent(&focus)==1);
    push_mouse_click(20,10);
    rgds_platform_logic_input();
    assert(rgds_platform_menu_open());
    mouse_click(275,219); /* Clean draft: Apply is a no-op and closes without claiming a save. */
    assert(!rgds_platform_menu_open());
    uint64_t before_exit_cancel=rgds_platform_swap_requests();
    rgds_platform_test_request_exit();
    assert(rgds_platform_menu_open());
    touch(SDL_FINGERDOWN,.70f,.8125f);touch(SDL_FINGERUP,.70f,.8125f); /* CANCEL */
    rgds_platform_menu_tick();
    assert(!rgds_platform_menu_open()&&rgds_platform_swap_requests()==before_exit_cancel+1);
    /* Keep the gameplay HUD export live across the focus/menu ticks above;
     * touch remains gated by the real play/HUD freshness policy. */
    gPortPlaySerial++;gPortHudSerial++;
    memset(map_bytes,0xff,sizeof map_bytes);
    gPortMinimap.tex=map_bytes;gPortMinimap.w=gPortMinimap.h=16;
    gPortMinimap.fmt=PORT_MINIMAP_I4;gPortMinimap.r=100;gPortMinimap.g=gPortMinimap.b=255;
    gPortMinimap.compass=1;gPortMinimap.playerX=gPortMinimap.playerY=8;gPortMinimap.serial++;
    touch(SDL_FINGERDOWN,0.9f,0.1f);touch(SDL_FINGERUP,0.9f,0.1f);rgds_platform_logic_input();assert(PortInput_GetPad(NULL,NULL)==0);
    touch(SDL_FINGERDOWN,0.9f,0.53f);touch(SDL_FINGERUP,0.9f,0.53f);rgds_platform_logic_input();assert(PortInput_GetPad(NULL,NULL)==2);
    touch(SDL_FINGERDOWN,0.09f,0.94f);touch(SDL_FINGERUP,0.09f,0.94f);rgds_platform_logic_input();assert(gPortTouchOcarina==3);
    /* The former settings plate cannot steal the following gameplay tap. */
    touch(SDL_FINGERDOWN,0.1f,0.77f);touch(SDL_FINGERUP,0.1f,0.77f);rgds_platform_logic_input();assert(PortInput_GetPad(NULL,NULL)==0);
    gPortPlaySerial++;gPortHudSerial++;
    touch(SDL_FINGERDOWN,0.15f,0.94f);touch(SDL_FINGERUP,0.15f,0.94f);rgds_platform_logic_input();
    assert(gPortTouchOcarina==3&&PortInput_GetPad(NULL,NULL)==0);
    gPortPlaySerial++;gPortHudSerial++;gPortMinimap.serial++;rgds_platform_logic_input();
    /* The first tick after scene/HUD ownership can legitimately publish the
     * map cache. Let that boundary settle before measuring unchanged exports. */
    uint64_t settle_uploads=rgds_platform_panel_stats().uploads;
    gPortPlaySerial++;gPortHudSerial++;gPortMinimap.serial++;rgds_platform_logic_input();
    assert(rgds_platform_panel_stats().uploads-settle_uploads<=1);
    uint64_t swaps_before_game_frame=rgds_platform_swap_requests();
    struct GfxRenderingAPI *a=&gfx_rgds_gles_api;a->start_frame();uint64_t key=((uint64_t)CCS_SHADE<<12)|((uint64_t)CCS_1<<28)|((uint64_t)CCS_COMB<<44)|((uint64_t)CCS_COMBA<<60);
    assert(a->create_and_load_new_shader(key,0));float v[39]={-.8f,-.8f,0,1,0,0,0,0,1,0,0,1,0, .8f,-.8f,0,1,0,0,0,0,1,0,0,1,0, 0,.8f,0,1,0,0,0,0,1,0,0,1,0};a->draw_triangles(v,39,1);gfx_rgds_window_api.swap_buffers_begin();
    int w=0,h=0;
    uint8_t *before=rgds_platform_debug_capture_stack(&w,&h);
    assert(before&&w>0&&h>0&&h%2==0);
    gfx_rgds_window_api.swap_buffers_end();
    assert(!rgds_platform_should_quit());assert(rgds_platform_swap_requests()==swaps_before_game_frame+1);assert(rgds_gles_stats().top_frames==1);
    /* Compare the actual complete lower half of the pre-swap framebuffer,
     * not just a software buffer. Upper rendering must be able to change
     * independently while fresh identical panel exports cause no uploads. */
    size_t bytes=(size_t)w*h*4u,half=bytes/2;
    uint8_t *after=malloc(bytes);assert(after);
    uint64_t uploads=rgds_platform_panel_stats().uploads;
    for(int i=0;i<30;i++){
        gPortPlaySerial++;gPortHudSerial++;gPortMinimap.serial++;
        rgds_platform_logic_input();
        assert(rgds_platform_panel_stats().uploads==uploads);
        a->start_frame();assert(a->create_and_load_new_shader(key,0));
        v[0]=(i&1)?-.4f:-.1f;
        a->draw_triangles(v,39,1);assert(rgds_gles_finish_top());
        assert(rgds_gles_compose(w,h));
        assert(rgds_gles_debug_capture_stacked(w,h,after,bytes));
        assert(!memcmp(before,after,half));
        assert(memcmp(before+half,after+half,half));
    }
    /* Move only the map arrow. A single upload changes pixels strictly in
     * the lower map rectangle, never in the stone plates or status HUD. */
    gPortMinimap.playerX=12;gPortMinimap.serial++;gPortPlaySerial++;gPortHudSerial++;
    rgds_platform_logic_input();
    assert(rgds_platform_panel_stats().uploads==uploads+1);
    assert(rgds_gles_compose(w,h)&&rgds_gles_debug_capture_stacked(w,h,after,bytes));
    DobraLayer layer={1,320,240,0};DobraLayout layout;
    assert(dobra_layout(w,h,w,h/2,&layer,&layer,&layout));
    int changed_pixels=0;
    for(int y=0;y<h/2;y++)for(int x=0;x<w;x++){
        size_t i=((size_t)y*w+x)*4u;
        if(!memcmp(before+i,after+i,4))continue;
        int lx,ly;
        assert(dobra_touch_map(layout.lower,x,h-1-y,320,240,0,&lx,&ly));
        assert(lx>=66&&lx<254&&ly>=34&&ly<204);
        changed_pixels++;
    }
    assert(changed_pixels>0);
    /* Presentation filters affect only the upper screen, never lower or canonical target. */
    memcpy(before,after,bytes);
    rgds_gles_set_presentation_filter(1,50);
    assert(rgds_gles_compose(w,h)&&rgds_gles_debug_capture_stacked(w,h,after,bytes));
    assert(!memcmp(before,after,half)&&memcmp(before+half,after+half,half));
    rgds_gles_set_presentation_filter(2,75);
    assert(rgds_gles_compose(w,h)&&rgds_gles_debug_capture_stacked(w,h,after,bytes));
    assert(!memcmp(before,after,half)&&memcmp(before+half,after+half,half));
    rgds_gles_set_presentation_filter(0,0);
    assert(rgds_gles_compose(w,h)&&rgds_gles_debug_capture_stacked(w,h,after,bytes));
    assert(!memcmp(before,after,bytes));
    free(before);free(after);
    puts("PASS: 30 independent GLES compositions with identical lower pixels and zero redundant uploads; moving map changes only the map region");
    /* Lower menu -> real registered display consumers.
     * Isolate persistence; never create options.txt in the source tree. */
    char cwd[4096],temp[]="/tmp/rgds-integrated-options-XXXXXX";
    assert(getcwd(cwd,sizeof cwd)&&mkdtemp(temp)&&!chdir(temp));
    assert(!rgds_platform_menu_open());
    /* The opener hit box is in lower logical space, never the top display. */
    touch(SDL_FINGERDOWN,0.03f,0.02f);touch(SDL_FINGERUP,0.03f,0.02f);
    rgds_platform_logic_input();assert(!rgds_platform_menu_open());
    uint64_t menu_swaps=rgds_platform_swap_requests();
    mouse_click(20,10);assert(rgds_platform_menu_open());
    assert(rgds_platform_swap_requests()==menu_swaps+1);
    /* Preserve the open menu and pending draft across suspend/resume. */
    rgds_platform_on_suspend();assert(rgds_platform_on_resume());
    assert(rgds_platform_menu_open());
    mouse_click(RGDS_MENU_TAB_X(RGDS_CAT_DISPLAY)+20,RGDS_MENU_TAB_Y+8); /* Display tab */
    assert(rgds_settings_get(RGDS_RESOLUTION)==1);
    mouse_click(270,54); /* Next resolution: 480x360 -> 640x480 */
    mouse_click(270,104); /* Dithering toggle control */
    mouse_click(275,219);
    assert(rgds_platform_menu_open()&&rgds_platform_test_settings_feedback()==RGDS_SETTINGS_FEEDBACK_SAVED);
    mouse_click(40,219);assert(!rgds_platform_menu_open());
    assert(rgds_settings_get(RGDS_RESOLUTION)==2);
    assert(rgds_settings_get(RGDS_DITHER)==0);
    FILE *platform_opts=fopen("options.txt","r");assert(platform_opts);
    char platform_buf[256];size_t platform_n=fread(platform_buf,1,sizeof(platform_buf)-1,platform_opts);
    platform_buf[platform_n]=0;assert(!fclose(platform_opts)&&strstr(platform_buf,"resolution=2")&&
        strstr(platform_buf,"dithering=0"));
    assert(!unlink("options.txt"));
    static struct RgdsSettingsPanel settings;
    rgds_settings_panel_reset(&settings);
    /* Deterministic starting point for the cycling top-HUD row below. */
    assert(rgds_settings_set(RGDS_TOP_HUD,1));gPortHudTop=1;
    assert(!settings_tap(&settings,30,130)&&!settings.menu.open);
    rgds_settings_menu_open(&settings.menu);
    assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8)); /* Game */
    assert(settings.menu.category==RGDS_CAT_GAME);
    struct RgdsSettings original=settings.menu.draft;
    struct RgdsTouch gesture;rgds_touch_reset(&gesture);
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_DOWN,7,265,160));
    assert(rgds_settings_panel_input(&settings,&gesture,"options.txt"));
    assert(!memcmp(&settings.menu.draft,&original,sizeof original));
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_MOVE,7,265,70));
    assert(rgds_settings_panel_input(&settings,&gesture,"options.txt"));
    assert(settings.menu.scroll>0);
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_UP,7,265,70));
    assert(rgds_settings_panel_input(&settings,&gesture,"options.txt"));
    assert(!memcmp(&settings.menu.draft,&original,sizeof original));
    /* Fast same-tick swipe must not toggle even when down and up are batched. */
    rgds_touch_reset(&gesture);
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_DOWN,8,265,150));
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_UP,8,265,65));
    assert(rgds_settings_panel_input(&settings,&gesture,"options.txt"));
    assert(!memcmp(&settings.menu.draft,&original,sizeof original));
    assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_AUDIO)+20,RGDS_MENU_TAB_Y+8)); /* Audio */
    assert(settings.menu.category==RGDS_CAT_AUDIO);
    rgds_touch_reset(&gesture);
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_DOWN,9,235,56));
    assert(rgds_settings_panel_input(&settings,&gesture,"options.txt"));
    assert(settings.menu.draft.value[RGDS_VOL_MASTER]==100);
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_MOVE,9,174,56));
    assert(rgds_touch_bottom(&gesture,RGDS_TOUCH_UP,9,174,56));
    assert(rgds_settings_panel_input(&settings,&gesture,"options.txt"));
    assert(settings.menu.draft.value[RGDS_VOL_MASTER]==0&&rgds_settings_get(RGDS_VOL_MASTER)==100);
    assert(settings_tap(&settings,40,225)&&!settings.menu.open);
    assert(rgds_settings_get(RGDS_VOL_MASTER)==100);
    for(int step=1;step<=3;step++){
        int mode=step%3;
        rgds_settings_menu_open(&settings.menu);
        assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_ADVANCED)+20,RGDS_MENU_TAB_Y+8)); /* Advanced */
        assert(settings_tap(&settings,270,60));
        assert(settings_tap(&settings,275,219)&&settings.menu.open&&
               settings.menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
        assert(settings_tap(&settings,40,219)&&!settings.menu.open);
        assert(rgds_settings_get(RGDS_OVERLAY)==mode&&rgds_perf_overlay_mode()==mode&&rgds_perf_overlay_enabled()==(mode!=0));
        assert(PortInput_GetPad(NULL,NULL)==0&&gPortTouchOcarina==0&&gPortTouchPage==-1);
        FILE *opts=fopen("options.txt","r");assert(opts);
        char line[128],expected[32];int found=0;
        snprintf(expected,sizeof expected,"overlay_mode=%d\n",mode);
        while(fgets(line,sizeof line,opts))if(!strcmp(line,expected))found=1;
        assert(!fclose(opts)&&found);
    }
    rgds_settings_menu_open(&settings.menu);
    assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8)); /* Game */
    assert(settings_tap(&settings,270,RGDS_MENU_LIST_Y+7)&&gPortHudTop==1); /* draft is isolated */
    assert(settings.menu.draft.value[RGDS_TOP_HUD]==2);
    assert(settings_tap(&settings,275,219)&&settings.menu.open&&gPortHudTop==2);
    assert(settings.menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert(settings_tap(&settings,40,219)&&!settings.menu.open&&gPortHudTop==2);
    rgds_settings_menu_open(&settings.menu);
    assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8));
    assert(settings_tap(&settings,270,RGDS_MENU_LIST_Y+7));
    assert(settings_tap(&settings,275,219)&&settings.menu.open&&
           settings.menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert(settings_tap(&settings,40,219)&&!settings.menu.open);
    rgds_settings_menu_open(&settings.menu);
    assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8));
    assert(settings_tap(&settings,270,RGDS_MENU_LIST_Y+7));
    assert(rgds_settings_menu_tap(&settings.menu,275,219,
        "/definitely-not-created/options.txt",accept_settings_candidate,NULL));
    assert(settings.menu.open&&settings.menu.error==RGDS_SETTINGS_FEEDBACK_SAVE_FAILED);
    assert(settings_tap(&settings,40,219)&&!settings.menu.open);
    assert(rgds_settings_get(RGDS_TOP_HUD)==0&&gPortHudTop==0);
    assert(rgds_settings_load("options.txt")&&rgds_settings_get(RGDS_TOP_HUD)==0);
    rgds_settings_menu_open(&settings.menu);
    assert(settings_tap(&settings,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8));
    assert(settings_tap(&settings,270,RGDS_MENU_LIST_Y+7));
    assert(settings_tap(&settings,275,219)&&settings.menu.open&&
           settings.menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert(settings_tap(&settings,40,219)&&!settings.menu.open);
    assert(rgds_settings_get(RGDS_TOP_HUD)==1&&gPortHudTop==1);
    assert(!unlink("options.txt")&&!chdir(cwd)&&!rmdir(temp));
    gPortPlaySerial++;gPortHudSerial++;gPortInCutscene=1;
    touch(SDL_FINGERDOWN,0.09f,0.94f);touch(SDL_FINGERUP,0.09f,0.94f);rgds_platform_logic_input();
    assert(!gPortTouchOcarina&&PortInput_GetPad(NULL,NULL)==0);
    gPortInCutscene=0;
    puts("PASS: touch settings toggle real overlay, persist in isolated file, no game action leakage; cutscene gate");
    /* Reference baseline: caller's environment must not affect it. */
    assert(setenv("RGDS_P2R_PRIME_MS","32",1)==0);
    /* Rejection during priming preserves accepted PCM and does not advance
     * the target. SDL stays paused until the target is reached, so the
     * queue cannot drain between these submissions. */
    Port3ds_AudioInit();
    assert(Port3ds_AudioReady());
    int16_t pcm[6401*2]={0};
    Port3ds_AudioSubmitAi(pcm,512);
    struct RgdsAudioStats as=rgds_audio_stats();
    unsigned partial_queue=as.queued_frames;
    assert(partial_queue>0&&partial_queue<=512&&!as.started&&as.submitted_frames==512);
    Port3ds_AudioSubmitAi(pcm,6401);
    as=rgds_audio_stats();
    assert(as.queued_frames==partial_queue&&!as.started&&as.submitted_frames==512);
    assert(as.rejected_frames==6401&&as.rejected_submissions==1);
    Port3ds_AudioSubmitAi(pcm,512);
    as=rgds_audio_stats();
    assert(as.started&&as.submitted_frames==1024&&as.prime_completions==1);
    rgds_audio_close();

    Port3ds_AudioInit();
    assert(Port3ds_AudioReady());
    Port3ds_AudioSubmitAi(pcm,512);
    int queued=Port3ds_AudioQueuedFrames();
    assert(queued>0 && queued<=256);
    as=rgds_audio_stats();
    unsigned primed_queue=as.queued_frames;
    assert(as.submitted_frames==512&&primed_queue>0&&primed_queue<=512&&!as.started&&as.device_buffer_frames);
    /* The over-capacity submission leaves the accepted queue and counters unchanged. */
    Port3ds_AudioSubmitAi(pcm,6401);
    as=rgds_audio_stats();
    assert(as.rejected_frames==6401&&as.rejected_submissions==1&&as.queued_frames==primed_queue);
    gPortAudioResync=1;Port3ds_AudioSubmitAi(pcm,512);
    as=rgds_audio_stats();
    assert(as.resyncs==1&&as.submitted_frames==1024&&as.queued_frames==primed_queue&&!as.started);
    Port3ds_AudioSubmitAi(pcm,512);
    assert(rgds_audio_stats().started);
    for(int i=0;i<100 && rgds_audio_stats().queued_frames>0;i++)SDL_Delay(10);
    assert(rgds_audio_stats().queued_frames==0&&Port3ds_AudioQueuedFrames()==0);
    assert(rgds_audio_observe_queue()==1);
    struct RgdsAudioQueueWindow qw=rgds_audio_take_queue_window();
    assert(qw.samples==1&&qw.empty_samples==1&&qw.low_samples==1&&!qw.min_frames&&!qw.max_frames);
    assert(!rgds_audio_take_queue_window().samples);
    Port3ds_AudioSubmitAi(pcm,512);
    as=rgds_audio_stats();
    assert(as.submitted_frames==2048&&as.empty_queue_observations==1&&as.queued_frames>0&&as.queued_frames<=512&&!as.started);
    assert(as.prime_target_frames==1024&&as.prime_completions==1);
    rgds_audio_close();
    for(unsigned k=0;k<3;k++){
        const char *profile=k==0?"48":k==1?"64":"invalid";
        unsigned target=k==0?1536:k==1?2048:1024;
        assert(setenv("RGDS_P2R_PRIME_MS",profile,1)==0);
        Port3ds_AudioInit();assert(Port3ds_AudioReady());
        assert(rgds_audio_stats().prime_target_frames==target);
        for(unsigned sent=512;sent<=target;sent+=512){
            Port3ds_AudioSubmitAi(pcm,512);
            struct RgdsAudioStats now=rgds_audio_stats();
            assert(now.started==(sent==target)&&now.submitted_frames==sent);
        }
        assert(rgds_audio_stats().prime_completions==1);
        rgds_audio_set_paused(1);
        assert(rgds_audio_observe_queue()==0);assert(!rgds_audio_take_queue_window().samples);
        Port3ds_AudioSubmitAi(pcm,512);assert(rgds_audio_stats().submitted_frames==target);
        rgds_audio_resync();assert(!rgds_audio_stats().started&&!rgds_audio_stats().queued_frames);
        rgds_audio_set_paused(0);
        for(unsigned sent=512;sent<=target;sent+=512){
            Port3ds_AudioSubmitAi(pcm,512);
            assert(rgds_audio_stats().started==(sent==target));
        }
        assert(rgds_audio_stats().prime_completions==2);
        rgds_audio_close();
    }
    assert(unsetenv("RGDS_P2R_PRIME_MS")==0);
    Port3ds_AudioInit();assert(Port3ds_AudioReady());
    /* A deliberately composed frame must not survive suspend/resume.
     * The resume path owns its own fresh stack, and cannot be swapped
     * again by the old pending token. */
    a->start_frame();a->draw_triangles(v,39,1);gfx_rgds_window_api.swap_buffers_begin();
    uint64_t old_swaps=rgds_platform_swap_requests();
    SDL_Window *owner_window=SDL_GL_GetCurrentWindow();
    SDL_GLContext owner_context=SDL_GL_GetCurrentContext();
    assert(owner_window&&owner_context);
    rgds_platform_on_suspend();
    assert(!rgds_platform_present_pose()&&rgds_platform_swap_requests()==old_swaps);
    assert(SDL_GL_MakeCurrent(owner_window,NULL)==0&&!SDL_GL_GetCurrentContext());
    assert(rgds_platform_on_resume());
    assert(SDL_GL_GetCurrentContext()==owner_context&&SDL_GL_GetCurrentWindow()==owner_window);
    assert(rgds_platform_swap_requests()==old_swaps+1);
    assert(!rgds_platform_present_pose()&&rgds_platform_swap_requests()==old_swaps+1);
    /* Actual sealed GLES record interrupted before its canonical.
     * Restore resources without publishing the pending intermediate,
     * then finish the same record and request exactly one new swap. */
    assert(rgds_gles_record_begin());a->start_frame();
    float alt[24];for(int i=0;i<3;i++){
        memcpy(alt+8*i,v+13*i,4*sizeof(float));
        memcpy(alt+8*i+4,v+13*i,4*sizeof(float));
    }
    assert(a->create_and_load_new_shader(key,0));
    assert(rgds_gles_record_batch(v,alt,3)&&rgds_gles_record_seal());
    assert(rgds_platform_draw_pose(1));
    old_swaps=rgds_platform_swap_requests();
    rgds_platform_on_suspend();
    assert(SDL_GL_MakeCurrent(owner_window,NULL)==0&&!SDL_GL_GetCurrentContext());
    assert(rgds_platform_restore_after_resume(0));
    assert(SDL_GL_GetCurrentContext()==owner_context&&SDL_GL_GetCurrentWindow()==owner_window);
    assert(rgds_platform_swap_requests()==old_swaps);
    assert(!rgds_platform_present_pose());
    assert(rgds_platform_draw_pose(3)&&rgds_platform_present_pose());
    assert(rgds_platform_swap_requests()==old_swaps+1);
    rgds_gles_record_abort();
    puts("PASS: deferred resume restores sealed GLES record without stale or duplicate swap");
    const char *gpu_timing=getenv("RGDS_DIAG_GPU_TIMER");
    if(gpu_timing&&(!strcmp(gpu_timing,"1")||!strcmp(gpu_timing,"composition"))){
        /* Exercise multiple query periods with actual offscreen GLES.
         * Driver support and timing values are not fixture requirements. */
        old_swaps=rgds_platform_swap_requests();
        for(unsigned i=0;i<96;i++){
            assert(rgds_gles_record_begin());a->start_frame();
            assert(a->create_and_load_new_shader(key,0));
            assert(rgds_gles_record_batch(v,alt,3)&&rgds_gles_record_seal());
            assert(rgds_platform_draw_pose(3)&&rgds_platform_present_pose());
            rgds_gles_record_abort();
        }
        assert(rgds_platform_swap_requests()==old_swaps+96);
    }
#ifdef RGDS_PLATFORM_TESTING
    /* Real pending GLES stack; inject the F2 detector's completed
     * request after drawing, before any next N64 input update.
     * No direct menu swap until its own tick; canonical remains valid. */
    assert(rgds_gles_record_begin());a->start_frame();
    assert(a->create_and_load_new_shader(key,0));
    assert(rgds_gles_record_batch(v,alt,3)&&rgds_gles_record_seal());
    assert(rgds_platform_draw_pose(1));
    old_swaps=rgds_platform_swap_requests();
    assert(!rgds_platform_menu_open());
    rgds_platform_test_f2_chord();
    rgds_platform_poll_presentation_state();
    assert(rgds_platform_menu_open()&&rgds_platform_presentation_blocked());
    assert(rgds_platform_swap_requests()==old_swaps);
    assert(!rgds_platform_present_pose());
    assert(rgds_platform_draw_pose(3));
    assert(!rgds_platform_present_pose()&&rgds_platform_swap_requests()==old_swaps);
    rgds_gles_record_abort();
    rgds_platform_menu_tick();
    assert(rgds_platform_swap_requests()==old_swaps+1);
    mouse_click(40,225); /* Cancel: no options.txt write */
    assert(!rgds_platform_menu_open());
    rgds_platform_poll_presentation_state();
    assert(!rgds_platform_menu_open()); /* consumed, not replayed */
    puts("PASS: F2 menu ownership before next logic, canonical retained, stale swaps refused and no repeat");
    /* Logic input used to touch GL while a system resume was pending.
     * Change the HUD serial so an accidental panel pass is detectable. */
    struct RgdsPanelStats before_resume=rgds_platform_panel_stats();
    uint64_t before_resume_uploads=rgds_gles_stats().bottom_uploads;
    old_swaps=rgds_platform_swap_requests();
    gPortHudSerial++;
    gPortTouchOcarina=1;gPortTouchAssignC=1;
    rgds_platform_test_pending_resume();
    assert(rgds_platform_presentation_blocked());
    rgds_platform_logic_input();
    signed char neutral_x=1,neutral_y=1;
    assert(!PortInput_GetPad(&neutral_x,&neutral_y)&&!neutral_x&&!neutral_y);
    assert(!gPortTouchOcarina&&gPortTouchAssignC==-1);
    assert(rgds_platform_panel_stats().updates==before_resume.updates);
    assert(rgds_gles_stats().bottom_uploads==before_resume_uploads);
    assert(rgds_platform_swap_requests()==old_swaps);
    assert(rgds_platform_take_resumed());
    assert(rgds_platform_restore_after_resume(0));
    assert(rgds_platform_swap_requests()==old_swaps);
    rgds_platform_logic_input();
    assert(rgds_platform_panel_stats().updates==before_resume.updates+1);
    puts("PASS: pending resume keeps logic input neutral and defers HUD/GL work until restored");
#endif
    puts("PASS: SDL raw queue, bounded rejection, explicit resync, measured empty observations, bounded 32/48/64 ms prime profiles, paused/reprime and stale swap token invalidation");
    uint64_t before_probe=rgds_platform_swap_requests();
    touch(SDL_FINGERDOWN,1.f,1.f);assert(rgds_platform_probe_frame());
    assert(rgds_platform_swap_requests()==before_probe+1);
    touch(SDL_FINGERUP,1.f,1.f);assert(rgds_platform_probe_frame());
    uint64_t last_swap=rgds_platform_swap_requests();
    assert(rgds_gles_record_begin());a->start_frame();
    assert(a->create_and_load_new_shader(key,0));
    assert(rgds_gles_record_batch(v,alt,3)&&rgds_gles_record_seal());
    assert(rgds_platform_draw_pose(3));
    assert(!rgds_platform_should_quit());
    rgds_platform_test_request_exit();
    assert(!rgds_platform_should_quit()); /* modal cannot mask external stop */
    assert(raise(SIGTERM)==0&&rgds_platform_should_quit());
    assert(!rgds_platform_present_pose());
    rgds_gles_record_abort();
    assert(raise(SIGINT)==0&&raise(SIGHUP)==0);
    assert(last_swap==rgds_platform_swap_requests());
    rgds_platform_close();
    assert(!Port3ds_AudioReady());
    puts("PASS: real SDL offscreen/GLES, touch event queue, donor input shim, swap request accounting, SDL dummy PCM queue/drain");
    return 0;
}
