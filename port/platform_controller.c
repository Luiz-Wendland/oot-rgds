#include "platform_controller.h"
#include "banana_input_remap.h"
#include "rgds_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGDS_SDL_CONTROLLER_BUTTON_COUNT (SDL_CONTROLLER_BUTTON_DPAD_RIGHT+1)
/* SDL2 loads SDL_GAMECONTROLLERCONFIG at USER priority, above AddMapping
 * at API priority. Append our built-in mappings before SDL_Init, so an
 * inherited 0.6.0.1 one-stick mapping cannot mask the original's stick
 * or Guide. Preserve external mappings; this is process-local. */
void rgds_controller_install_mappings(int board){
    const char *old=getenv("SDL_GAMECONTROLLERCONFIG");
    const char *a=rgds_physical_mapping(board,0),*b=rgds_physical_mapping(board,1);
    size_t n=old?strlen(old):0,extra=strlen(a)+strlen(b)+3;
    if(n>SIZE_MAX-extra)return;
    char *config=malloc(n+extra);
    if(!config)return;
    snprintf(config,n+extra,"%s%s%s\n%s",old?old:"",n?"\n":"",a,b);
    if(SDL_setenv("SDL_GAMECONTROLLERCONFIG",config,1)<0)
        fprintf(stderr,"[physical-input] could not install user-priority built-in mapping\n");
    free(config);
}
void rgds_controller_register_mappings(int board){
    if(SDL_GameControllerAddMapping(rgds_physical_mapping(board,0))<0)
        fprintf(stderr,"[physical-input] built-in mapping registration failed: %s\n",SDL_GetError());
    if(SDL_GameControllerAddMapping(rgds_physical_mapping(board,1))<0)
        fprintf(stderr,"[physical-input] built-in CRC mapping registration failed: %s\n",SDL_GetError());
}
static int builtin_guid(SDL_JoystickGUID guid){
    char name[33];SDL_JoystickGetGUIDString(guid,name,sizeof name);
    return rgds_physical_is_builtin(name);
}
void rgds_controller_close(struct RgdsController *c,int f2_down){
    rgds_hotkeys_reset(&c->hotkeys);
    if(f2_down)rgds_hotkeys_f2_event(&c->hotkeys,1,SDL_CONTROLLER_BUTTON_START,0);
    rgds_physical_latch_bind(&c->latch,0,0);
    if(c->handle)SDL_GameControllerClose(c->handle);
    c->handle=NULL;c->builtin=0;c->blocked_buttons=0;
}
void rgds_controller_scan(struct RgdsController *c,int handheld,int f2_down){
    if(c->handle&&!SDL_GameControllerGetAttached(c->handle))rgds_controller_close(c,f2_down);
    if(c->handle&&(!handheld||c->builtin))return;
    int count=SDL_NumJoysticks(),preferred=-1;
    if(handheld)for(int i=0;i<count;i++)
        if(builtin_guid(SDL_JoystickGetDeviceGUID(i))&&SDL_IsGameController(i)){preferred=i;break;}
    if(c->handle&&preferred<0)return;
    SDL_GameController *selected=NULL;
    if(preferred>=0)selected=SDL_GameControllerOpen(preferred);
    if(!selected&&!c->handle)for(int i=0;i<count;i++)
        if(i!=preferred&&SDL_IsGameController(i)&&(selected=SDL_GameControllerOpen(i)))break;
    if(!selected)return;
    rgds_controller_close(c,f2_down);c->handle=selected;
    SDL_Joystick *joy=SDL_GameControllerGetJoystick(c->handle);
    SDL_JoystickGUID guid=SDL_JoystickGetGUID(joy);
    char guid_text[33];SDL_JoystickGetGUIDString(guid,guid_text,sizeof guid_text);
    c->builtin=handheld&&rgds_physical_is_builtin(guid_text);
    SDL_JoystickID instance=SDL_JoystickInstanceID(joy);
    rgds_physical_latch_bind(&c->latch,instance>=0,instance);
    char *mapping=SDL_GameControllerMapping(c->handle);
    const char *name=SDL_GameControllerName(c->handle);
    fprintf(stderr,"[physical-input] selected=%s guid=%s instance=%d builtin=%d mapping=%s\n",
        name?name:"unknown",guid_text,(int)instance,c->builtin,mapping?mapping:"unavailable");
    SDL_free(mapping);
}

int rgds_controller_present(const struct RgdsController *c){return c->handle!=NULL;}
int rgds_controller_start_down(const struct RgdsController *c){
    return c->handle&&
        !(c->blocked_buttons&(UINT32_C(1)<<SDL_CONTROLLER_BUTTON_START))&&
        SDL_GameControllerGetButton(c->handle,SDL_CONTROLLER_BUTTON_START);
}
void rgds_controller_clear_latch(struct RgdsController *c){rgds_physical_latch_reset(&c->latch);}
void rgds_controller_block_held(struct RgdsController *c){
    c->blocked_buttons=0;
    if(!c->handle)return;
    for(unsigned key=0;key<RGDS_SDL_CONTROLLER_BUTTON_COUNT;key++)
        if(SDL_GameControllerGetButton(c->handle,(int)key))
            c->blocked_buttons|=UINT32_C(1)<<key;
}
void rgds_controller_unbind(struct RgdsController *c){rgds_physical_latch_bind(&c->latch,0,0);}
void rgds_controller_clear_hotkeys(struct RgdsController *c){rgds_hotkeys_reset(&c->hotkeys);}
int rgds_controller_hotkey_held(const struct RgdsController *c){return c->hotkeys.f1||c->hotkeys.f2;}
void rgds_controller_f2_event(struct RgdsController *c,int down,int start_down){
    rgds_hotkeys_f2_event(&c->hotkeys,down,SDL_CONTROLLER_BUTTON_START,start_down);
}
int rgds_controller_take_settings(struct RgdsController *c){return rgds_hotkeys_take_settings(&c->hotkeys);}
unsigned rgds_controller_take_actions(struct RgdsController *c){return rgds_hotkeys_take(&c->hotkeys);}

static uint16_t remap_sdl_button(unsigned key){
    switch(key){
    case SDL_CONTROLLER_BUTTON_A: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_A));
    case SDL_CONTROLLER_BUTTON_B: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_B));
    case SDL_CONTROLLER_BUTTON_X: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_X));
    case SDL_CONTROLLER_BUTTON_Y: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_Y));
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_L));
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_R));
    case SDL_CONTROLLER_BUTTON_BACK: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_BACK));
    case SDL_CONTROLLER_BUTTON_START: return RGDS_PHYSICAL_START;
    default: return 0;
    }
}
static signed char axis(int v,int max){
    return rgds_condition_axis(v,max,rgds_settings_get(RGDS_DEADZONE),rgds_settings_get(RGDS_SENSITIVITY));
}
static int pressed(const struct RgdsController *c,int id){return c->handle&&
    !(c->blocked_buttons&(UINT32_C(1)<<(unsigned)id))&&
    !rgds_hotkeys_blocks(&c->hotkeys,(unsigned)id)&&SDL_GameControllerGetButton(c->handle,id);}
unsigned rgds_controller_menu_buttons(const struct RgdsController *c,int raw){
    static const int ids[]={SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
        SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y};
    unsigned out=0;
    if(c->handle)for(unsigned i=0;i<sizeof ids/sizeof ids[0];i++)
        if(raw?SDL_GameControllerGetButton(c->handle,ids[i]):pressed(c,ids[i]))out|=1u<<i;
    return out;
}

void rgds_controller_button_event(struct RgdsController *c,int32_t instance,
                                  unsigned key,int down,int allow_latch,int trace){
    if(trace)fprintf(stderr,"[physical-button] instance=%d sdl=%u down=%d selected=%d latch_active=%d latch_instance=%d instance_match=%d allow_latch=%d builtin=%d\n",
                     (int)instance,key,down,c->handle!=NULL,c->latch.active,
                     (int)c->latch.instance,c->latch.active&&instance==c->latch.instance,
                     allow_latch,c->builtin);
    if(!c->latch.active||instance!=c->latch.instance)return;
    if(key<RGDS_SDL_CONTROLLER_BUTTON_COUNT){
        uint32_t bit=UINT32_C(1)<<key;
        if(!down)c->blocked_buttons&=~bit;
        else if(c->blocked_buttons&bit)return;
    }
    if(c->builtin){
        rgds_hotkeys_event(&c->hotkeys,key,down,SDL_CONTROLLER_BUTTON_GUIDE,SDL_CONTROLLER_BUTTON_START);
        if(key==SDL_CONTROLLER_BUTTON_GUIDE&&down)rgds_physical_latch_reset(&c->latch);
    }
    if(down&&allow_latch&&!rgds_hotkeys_blocks(&c->hotkeys,key))
        rgds_physical_latch_down(&c->latch,instance,remap_sdl_button(key));
}

struct RgdsPadState rgds_controller_sample(struct RgdsController *c,int suspended,
                                           int board,int menu_direction){
    struct RgdsPadState out={0};
    if(c->handle&&!suspended&&!c->hotkeys.f1&&!c->hotkeys.f2){
        if(pressed(c,SDL_CONTROLLER_BUTTON_A))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_A);
        if(pressed(c,SDL_CONTROLLER_BUTTON_B))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_B);
        if(pressed(c,SDL_CONTROLLER_BUTTON_X))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_X);
        if(pressed(c,SDL_CONTROLLER_BUTTON_Y))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_Y);
        if(pressed(c,SDL_CONTROLLER_BUTTON_START))out.buttons|=RGDS_PHYSICAL_START;
        if(pressed(c,SDL_CONTROLLER_BUTTON_BACK))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_BACK);
        if(pressed(c,SDL_CONTROLLER_BUTTON_LEFTSHOULDER))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        if(pressed(c,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))out.buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        if(SDL_GameControllerGetAxis(c->handle,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>16384)
            out.buttons|=rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_RT));
        if(SDL_GameControllerGetAxis(c->handle,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>16384)
            out.buttons|=rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_LT));
        out.x=axis(SDL_GameControllerGetAxis(c->handle,SDL_CONTROLLER_AXIS_LEFTX),80);
        out.y=axis(-SDL_GameControllerGetAxis(c->handle,SDL_CONTROLLER_AXIS_LEFTY),80);
        if(menu_direction){if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_UP))out.y=80;if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_DOWN))out.y=-80;if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_LEFT))out.x=-80;if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_RIGHT))out.x=80;}
        else {if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_UP))out.buttons|=0x0008;if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_DOWN))out.buttons|=0x0004;if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_LEFT))out.buttons|=0x0002;if(pressed(c,SDL_CONTROLLER_BUTTON_DPAD_RIGHT))out.buttons|=0x0001;}
        if(board==RGDS_BOARD_ORIGINAL&&rgds_settings_get(RGDS_RIGHT_STICK_CAMERA)){
            int dz=rgds_settings_get(RGDS_DEADZONE),sens=rgds_settings_get(RGDS_CAMERA_SENS);
            int x=SDL_GameControllerGetAxis(c->handle,SDL_CONTROLLER_AXIS_RIGHTX);
            int y=-SDL_GameControllerGetAxis(c->handle,SDL_CONTROLLER_AXIS_RIGHTY);
            if(dz<4)dz=4;
            out.camera_x=rgds_condition_axis(rgds_settings_get(RGDS_CAMERA_INVERT_X)?-x:x,127,dz,sens);
            out.camera_y=rgds_condition_axis(rgds_settings_get(RGDS_CAMERA_INVERT_Y)?-y:y,127,dz,sens);
        }
    }
    rgds_physical_filter_camera(rgds_physical_suppress_camera(c->builtin,board),&out.camera_x,&out.camera_y);
    out.buttons=rgds_physical_latch_commit(&c->latch,out.buttons);
    return out;
}
