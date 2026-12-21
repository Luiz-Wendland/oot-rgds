#define _POSIX_C_SOURCE 200809L
#include "rgds_settings.h"
#include "platform_settings.h"
#include "rgds_panel.h"
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int gPortHudTop;
static int prepare_calls,select_calls,last_selected,fail_mode=-1;
int rgds_gles_prepare_resolution(int preset,int width,int height){
    assert(width>0&&height>0);prepare_calls++;
    return preset!=fail_mode;
}
void rgds_gles_select_resolution(int preset){select_calls++;last_selected=preset;}
void rgds_gles_set_dither_enabled(int enabled){(void)enabled;}
void rgds_gles_set_presentation_filter(int mode,int intensity){(void)mode;(void)intensity;}
void rgds_gles_set_vanishing_paths(int enabled){(void)enabled;}
void rgds_perf_overlay_set_mode(int mode){(void)mode;}

static void put(const char *path,const char *text){
    FILE *f=fopen(path,"w");assert(f);assert(fputs(text,f)>=0);assert(!fclose(f));
}
static int contains(const struct RgdsSettingsMenu *menu,int option){
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
    int n=rgds_settings_menu_rows(menu,rows,RGDS_OPTION_COUNT);
    for(int i=0;i<n;i++)if(rows[i].option==option)return 1;
    return 0;
}
int main(void){
    char dir[]="/tmp/rgds-settings-platform-XXXXXX";assert(mkdtemp(dir));
    char path[256];assert(snprintf(path,sizeof path,"%s/options.txt",dir)>0);
    put(path,"resolution=3\nfps=2\nvol_music=70\ndeadzone=12\nremap_a=3\n");
    assert(rgds_settings_load(path));
    rgds_settings_set_resolution_mask(UINT32_C(0x07)); /* original model */
    struct RgdsPanel panel={0};
    prepare_calls=select_calls=0;fail_mode=-1;
    assert(rgds_platform_register_settings(&panel,0));
    assert(prepare_calls==1&&last_selected==0&&rgds_platform_effective_resolution()==0);
    assert(select_calls==1&&rgds_settings_get(RGDS_RESOLUTION)==3);
    struct RgdsSettingsMenu menu;rgds_settings_menu_open(&menu);
    /* Contract update: unlike the old behavior, keep an imported Plus Custom
     * row visible on Original. It must lead to Image editing, not activate the
     * unsupported persisted mode or silently rewrite it. */
    assert(menu.selected==4&&contains(&menu,RGDS_ROW_CUSTOM));
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];int n=rgds_settings_menu_rows(&menu,rows,RGDS_OPTION_COUNT);
    assert(n==5&&rows[4].option==RGDS_ROW_CUSTOM&&!strcmp(rows[4].detail,"1024x768 (N/A)/60"));
    assert(rgds_settings_menu_tap(&menu,270,RGDS_MENU_LIST_Y+4*RGDS_MENU_ROW_H+7,
        path,rgds_settings_validate_candidate,NULL));
    assert(menu.category==RGDS_CAT_DISPLAY&&!menu.dirty&&menu.draft.value[RGDS_RESOLUTION]==3);
    assert(rgds_settings_menu_tap(&menu,RGDS_MENU_TAB_X(RGDS_CAT_DISPLAY)+20,RGDS_MENU_TAB_Y+8,
        path,rgds_settings_validate_candidate,NULL));
    n=rgds_settings_menu_rows(&menu,rows,RGDS_OPTION_COUNT);
    int found_unavailable=0;
    for(int i=0;i<n;i++)if(rows[i].option==RGDS_RESOLUTION)
        found_unavailable=!strcmp(rows[i].detail,"1024x768 (N/A)");
    assert(found_unavailable);

    /* Merely opening the editor and leaving without edits must preserve the
     * unsupported preference in the file; no implicit fallback is saved. */
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert(!menu.open&&rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==3);
    rgds_settings_menu_open(&menu);
    assert(rgds_settings_menu_tap(&menu,RGDS_MENU_TAB_X(RGDS_CAT_AUDIO)+20,RGDS_MENU_TAB_Y+8,
        path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_tap(&menu,200,RGDS_MENU_LIST_Y+RGDS_MENU_ROW_H+7,
        path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==3&&rgds_settings_get(RGDS_FPS)==2);
    assert(rgds_settings_get(RGDS_DEADZONE)==12&&rgds_settings_get(RGDS_REMAP_A)==3);
    assert(rgds_platform_effective_resolution()==0&&select_calls==1&&prepare_calls==1);

    /* Editing the unavailable resolution selects a supported Original mode,
     * then persists that deliberate replacement and prepares it. */
    rgds_settings_menu_open(&menu);
    assert(rgds_settings_menu_tap(&menu,270,RGDS_MENU_LIST_Y+4*RGDS_MENU_ROW_H+7,
        path,rgds_settings_validate_candidate,NULL));
    assert(menu.category==RGDS_CAT_DISPLAY&&menu.draft.value[RGDS_RESOLUTION]==3);
    assert(rgds_settings_menu_tap(&menu,280,RGDS_MENU_LIST_Y+7,
        path,rgds_settings_validate_candidate,NULL));
    assert(menu.draft.value[RGDS_RESOLUTION]==0&&menu.dirty);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_get(RGDS_RESOLUTION)==0&&rgds_platform_effective_resolution()==0);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==0);

    /* Plus supports the retained native preference and selects it after reload. */
    put(path,"resolution=3\nfps=2\nvol_music=70\ndeadzone=12\nremap_a=3\ncustom_resolution=3\ncustom_fps=2\ncustom_filter_mode=0\ncustom_dithering=1\npreset=2\n");
    assert(rgds_settings_load(path));
    rgds_settings_set_resolution_mask(UINT32_C(0x0f));
    assert(rgds_platform_register_settings(&panel,0));
    assert(last_selected==3&&rgds_platform_effective_resolution()==3);
    rgds_settings_menu_open(&menu);
    assert(menu.selected==4&&contains(&menu,RGDS_ROW_CUSTOM));
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==3);
    /* On Plus, an unrelated save must retain the supported custom mode too. */
    assert(rgds_settings_menu_tap(&menu,RGDS_MENU_TAB_X(RGDS_CAT_AUDIO)+20,RGDS_MENU_TAB_Y+8,
        path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_tap(&menu,200,RGDS_MENU_LIST_Y+RGDS_MENU_ROW_H+7,
        path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==3&&
        rgds_settings_get(RGDS_VOL_MUSIC)!=70);
    int before_prepare=prepare_calls,before_select=select_calls;
    rgds_settings_menu_open(&menu);
    assert(rgds_settings_menu_tap(&menu,270,RGDS_MENU_LIST_Y+7,
        path,rgds_settings_validate_candidate,NULL)); /* Performance */
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(prepare_calls==before_prepare+1&&select_calls==before_select+1&&
        last_selected==0&&rgds_platform_effective_resolution()==0);

    /* A supported current mode that fails preparation still boots on a
     * prepared 320x240 fallback, without replacing the persisted value. */
    put(path,"resolution=3\nfps=2\nvol_music=70\ndeadzone=12\nremap_a=3\n");
    assert(rgds_settings_load(path));
    fail_mode=3;prepare_calls=select_calls=0;
    assert(rgds_platform_register_settings(&panel,0));
    assert(prepare_calls==2&&select_calls==1&&last_selected==0);
    assert(rgds_settings_get(RGDS_RESOLUTION)==3&&rgds_platform_effective_resolution()==0);

    assert(!unlink(path)&&!rmdir(dir));
    puts("PASS: platform resolution fallback, preparation count, persisted preference and effective mode");
    return 0;
}
