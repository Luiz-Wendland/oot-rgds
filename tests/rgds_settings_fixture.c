#define _POSIX_C_SOURCE 200809L
#include "rgds_settings.h"
#include "banana_input_remap.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <dirent.h>
static int accept(const struct RgdsSettings *s,void *p){(void)s;return *(int*)p;}
static int saw_saved_label;
static int active_marker_y;
static void discard_rect(void *ctx,int x,int y,int w,int h,unsigned color){
    (void)ctx;(void)x;(void)y;(void)w;(void)h;(void)color;
}
static void capture_text(void *ctx,int x,int y,const char *text,unsigned color,int scale){
    (void)ctx;(void)color;(void)scale;
    if(!strcmp(text,"Settings saved"))saw_saved_label=1;
    if(x==145&&!strcmp(text,"*"))active_marker_y=y;
}
/* A fresh process must load the persisted value, not retain the
 * parent's in-memory settings. Tests only use a private temp root. */
static void assert_restarted(const char *exe,const char *path,const char *dz,const char *sens){
    pid_t pid=fork();assert(pid>=0);
    if(pid==0){execlp(exe,exe,"--check-profile",path,dz,sens,(char *)NULL);_exit(127);}
    int status=0;assert(waitpid(pid,&status,0)==pid);
    assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);
}
static void write_profile(const char *path,const char *body){
    FILE *f=fopen(path,"w");assert(f);assert(fputs(body,f)>=0);assert(!fclose(f));
}
static void assert_profile_bytes(const char *path,const char *body){
    char data[256];FILE *f=fopen(path,"r");assert(f);
    size_t n=fread(data,1,sizeof data,f);assert(!ferror(f)&&feof(f));assert(!fclose(f));
    assert(n==strlen(body)&&!memcmp(data,body,n));
}
static void tab(struct RgdsSettingsMenu *m,int cat,const char *path){
    assert(cat>=0&&cat<RGDS_CAT_MENU_COUNT);
    assert(rgds_settings_menu_tap(m,RGDS_MENU_TAB_X(cat)+20,RGDS_MENU_TAB_Y+8,path,rgds_settings_validate_candidate,NULL));
    assert(m->category==cat);
}
static void choose(struct RgdsSettingsMenu *m,int option,const char *path){
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
    int n=rgds_settings_menu_rows(m,rows,RGDS_OPTION_COUNT),index=0;
    while(index<n&&rows[index].option!=option)index++;
    assert(index<n);
    rgds_settings_menu_scroll_to(m,index);
    assert(rgds_settings_menu_tap(m,270,RGDS_MENU_LIST_Y+(index-m->scroll)*RGDS_MENU_ROW_H+7,
        path,rgds_settings_validate_candidate,NULL));
}
static void restore_controls_ui(struct RgdsSettingsMenu *m,const char *path){
    tab(m,RGDS_CAT_CONTROLS,path);choose(m,RGDS_ROW_RESTORE_CONTROLS,path);
    assert(m->restore_pending);
    assert(rgds_settings_menu_nav(m,0,0,0,5,path,rgds_settings_validate_candidate,NULL));
    assert(!m->restore_pending);
}
static void apply(struct RgdsSettingsMenu *m,const char *path){
    assert(rgds_settings_menu_nav(m,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(m->open&&!m->dirty&&m->error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert(rgds_settings_menu_nav(m,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(!m->open);
}
static void test_default_deadzone(const char *exe){
    char dir[]="/tmp/rgds-deadzone-XXXXXX";assert(mkdtemp(dir));
    char path[256];assert(snprintf(path,sizeof path,"%s/options.txt",dir)>0);
    assert(access(path,F_OK)!=0);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_DEADZONE)==0&&
           rgds_settings_get(RGDS_SENSITIVITY)==100&&rgds_settings_get(RGDS_RESOLUTION)==1&&
           rgds_settings_get(RGDS_FPS)==2);
    assert_restarted(exe,path,"0","100");assert(access(path,F_OK)!=0);

    /* Existing explicit values are authoritative, not migrations. */
    const char *legacy="deadzone=12\nsensitivity=130\nresolution=2\n";
    write_profile(path,legacy);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_DEADZONE)==12&&
           rgds_settings_get(RGDS_SENSITIVITY)==130&&rgds_settings_get(RGDS_RESOLUTION)==2);
    assert_restarted(exe,path,"12","130");assert_profile_bytes(path,legacy);
    rgds_settings_capabilities(RGDS_CAP(RGDS_DEADZONE)|RGDS_CAP(RGDS_SENSITIVITY));
    struct RgdsSettingsMenu menu;struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
    rgds_settings_menu_open(&menu);
    assert(rgds_settings_menu_tap(&menu,RGDS_MENU_TAB_X(RGDS_CAT_CONTROLS)+20,RGDS_MENU_TAB_Y+8,path,rgds_settings_validate_candidate,NULL));
    assert(menu.category==RGDS_CAT_CONTROLS&&rgds_settings_menu_rows(&menu,rows,RGDS_OPTION_COUNT)==3);
    assert(rows[0].option==RGDS_DEADZONE&&rows[0].value==12);
    /* Range, 4-point steps and endpoint clamping stay unchanged. */
    for(int want=16;want<=40;want+=4){
        assert(rgds_settings_menu_nav(&menu,0,0,1,0,path,rgds_settings_validate_candidate,NULL));
        assert(menu.draft.value[RGDS_DEADZONE]==want);
    }
    assert(rgds_settings_menu_nav(&menu,0,0,1,0,path,rgds_settings_validate_candidate,NULL));
    assert(menu.draft.value[RGDS_DEADZONE]==40);
    for(int want=36;want>=0;want-=4){
        assert(rgds_settings_menu_nav(&menu,0,0,-1,0,path,rgds_settings_validate_candidate,NULL));
        assert(menu.draft.value[RGDS_DEADZONE]==want);
    }
    assert(rgds_settings_menu_nav(&menu,0,0,-1,0,path,rgds_settings_validate_candidate,NULL));
    assert(menu.draft.value[RGDS_DEADZONE]==0);
    assert(menu.draft.value[RGDS_SENSITIVITY]==130);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert(!menu.open&&rgds_settings_get(RGDS_DEADZONE)==12);
    assert_profile_bytes(path,legacy);

    /* Setting only deadzone to 0 must preserve sensitivity and other options. */
    rgds_settings_menu_open(&menu);
    assert(rgds_settings_menu_tap(&menu,RGDS_MENU_TAB_X(RGDS_CAT_CONTROLS)+20,RGDS_MENU_TAB_Y+8,path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_tap(&menu,174,RGDS_MENU_LIST_Y+2,path,rgds_settings_validate_candidate,NULL));
    assert(menu.draft.value[RGDS_DEADZONE]==0&&menu.draft.value[RGDS_SENSITIVITY]==130);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVED&&rgds_settings_get(RGDS_RESOLUTION)==2);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL)&&!menu.open);
    assert_restarted(exe,path,"0","130");
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_DEADZONE)==0&&rgds_settings_get(RGDS_RESOLUTION)==2);

    /* Actual Defaults UI: staged change, cancel, then commit and restart.
     * Reset sensitivity also uses its unchanged 100% factory default. */
    write_profile(path,legacy);assert(rgds_settings_load(path));
    rgds_settings_menu_open(&menu);
    restore_controls_ui(&menu,path);
    assert(menu.draft.value[RGDS_DEADZONE]==0&&menu.draft.value[RGDS_SENSITIVITY]==100);
    assert(rgds_settings_get(RGDS_DEADZONE)==12);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert_profile_bytes(path,legacy);
    rgds_settings_menu_open(&menu);
    restore_controls_ui(&menu,path);
    assert(menu.draft.value[RGDS_DEADZONE]==0);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert_restarted(exe,path,"0","100");
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_DEADZONE)==0);
    for(int value=0;value<=40;value++){
        assert(rgds_settings_set(RGDS_DEADZONE,value)&&rgds_settings_save(path));
        assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_DEADZONE)==value);
    }
    assert(!rgds_settings_set(RGDS_DEADZONE,-1)&&!rgds_settings_set(RGDS_DEADZONE,41));
    assert(!unlink(path)&&!rmdir(dir));
    rgds_settings_capabilities(0);
    puts("PASS: fresh/reset deadzone 0, existing 12 unchanged, 0 survives exec restart, range and sensitivity preserved");
}
#ifdef RGDS_SETTINGS_TESTING
static unsigned committed;
static int committed_value;
static int test_validate(int v){return v>=0&&v<=40;}
static void test_commit(int v){committed++;committed_value=v;}
static void assert_no_temps(const char *dir){
    DIR *d=opendir(dir);assert(d);struct dirent *e;unsigned files=0;
    while((e=readdir(d)))if(strcmp(e->d_name,".")&&strcmp(e->d_name,"..")){
        assert(!strcmp(e->d_name,"options.txt"));files++;
    }
    assert(!closedir(d)&&files==1);
}
static void test_settings_publication(const char *exe){
    char dir[]="/tmp/rgds-config-transaction-XXXXXX";assert(mkdtemp(dir));
    char path[256];assert(snprintf(path,sizeof path,"%s/options.txt",dir)>0);
    const char *old="deadzone=12\nsensitivity=130\n";
    write_profile(path,old);assert(rgds_settings_load(path));
    rgds_settings_capabilities(0);
    assert(rgds_settings_register(RGDS_DEADZONE,test_validate,test_commit));
    assert(committed==1&&committed_value==12);
    for(int fault=RGDS_SETTINGS_FAIL_CREATE;fault<=RGDS_SETTINGS_FAIL_RENAME;fault++){
        struct RgdsSettingsMenu menu;rgds_settings_menu_open(&menu);
        restore_controls_ui(&menu,path);
        assert(menu.draft.value[RGDS_DEADZONE]==0&&menu.dirty);
        rgds_settings_test_fault((enum RgdsSettingsTestFault)fault);
        assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
        assert(menu.open&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVE_FAILED&&rgds_settings_get(RGDS_DEADZONE)==12&&committed==1);
        assert_profile_bytes(path,old);assert_no_temps(dir);
        assert_restarted(exe,path,"12","130");
        rgds_settings_test_fault(RGDS_SETTINGS_FAIL_NONE);
        assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    }
    /* Once rename has succeeded, an unsupported parent sync is
     * not a failed publication. Disk and live consumer must agree. */
    struct RgdsSettingsMenu menu;rgds_settings_menu_open(&menu);
    restore_controls_ui(&menu,path);
    rgds_settings_test_fault(RGDS_SETTINGS_FAIL_DIR_SYNC);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&!menu.dirty&&menu.error==RGDS_SETTINGS_FEEDBACK_SYNC_PENDING&&rgds_settings_get(RGDS_DEADZONE)==0&&committed==2&&committed_value==0);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.error==RGDS_SETTINGS_FEEDBACK_SYNC_PENDING&&committed==2);
    rgds_settings_test_fault(RGDS_SETTINGS_FAIL_NONE);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVED&&committed==2);
    assert_no_temps(dir);assert_restarted(exe,path,"0","130");
    rgds_settings_menu_open(&menu);restore_controls_ui(&menu,path);
    /* Stage a real change, expose failure, then retry the same draft. */
    tab(&menu,RGDS_CAT_CONTROLS,path);
    assert(rgds_settings_menu_tap(&menu,180,RGDS_MENU_LIST_Y+7,path,rgds_settings_validate_candidate,NULL));
    rgds_settings_test_fault(RGDS_SETTINGS_FAIL_CREATE);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVE_FAILED&&menu.dirty);
    rgds_settings_test_fault(RGDS_SETTINGS_FAIL_NONE);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVED&&!menu.dirty);
    assert_restarted(exe,path,"4","130");
    assert(!unlink(path)&&!rmdir(dir));
    puts("PASS: settings create/partial-write/file-sync/rename rollback; post-rename sync warning keeps disk/live/consumer consistent");
}
#endif
static void test_image_presets_and_mapping(const char *exe){
    char dir[]="/tmp/rgds-release-menu-XXXXXX";assert(mkdtemp(dir));
    char path[256];assert(snprintf(path,sizeof path,"%s/options.txt",dir)>0);
    /* Old preferences and boolean detailed overlay migrate without writes. */
    const char *legacy="resolution=3\nfps=2\nfilter_mode=1\ndithering=0\nfilter_intensity=4\n"
        "deadzone=12\nsensitivity=130\nvol_music=70\noverlay=1\nenemy_hp=1\nfast_climb=1\nmap_zoom=1\n";
    write_profile(path,legacy);assert(rgds_settings_load(path));assert_profile_bytes(path,legacy);
    struct RgdsCapabilities caps;memset(caps.enabled,1,sizeof caps.enabled);rgds_settings_set_capabilities(&caps);
    struct RgdsSettingsMenu menu;rgds_settings_menu_open(&menu);
    struct RgdsSettings before=menu.draft;
    assert(before.active_preset==RGDS_PRESET_CUSTOM&&before.value[RGDS_OVERLAY]==2);
    assert(before.custom_image[0]==3&&before.custom_image[1]==2&&before.custom_image[2]==1&&before.custom_image[3]==0);
    choose(&menu,RGDS_ROW_ORIGINAL,path);
    assert(menu.draft.active_preset==RGDS_PRESET_ORIGINAL&&menu.draft.value[RGDS_FPS]==0);
    for(int k=0;k<RGDS_OPTION_COUNT;k++)
        if(k!=RGDS_RESOLUTION&&k!=RGDS_FPS&&k!=RGDS_DITHER&&k!=RGDS_FILTER_MODE)
            assert(menu.draft.value[k]==before.value[k]);
    assert(!memcmp(menu.draft.custom_image,before.custom_image,sizeof before.custom_image));
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert_profile_bytes(path,legacy);
    rgds_settings_menu_open(&menu);assert(!memcmp(&menu.draft,&before,sizeof before));
    choose(&menu,RGDS_ROW_ORIGINAL,path);apply(&menu,path);
    pid_t pid=fork();assert(pid>=0);
    if(!pid){execlp(exe,exe,"--check-original-preset",path,(char*)NULL);_exit(127);}
    int status=0;assert(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    assert(rgds_settings_load(path));rgds_settings_menu_open(&menu);
    choose(&menu,RGDS_ROW_CUSTOM,path);
    assert(!memcmp(&menu.draft,&before,sizeof before));apply(&menu,path);
    assert(rgds_settings_load(path));rgds_settings_menu_open(&menu);
    choose(&menu,RGDS_ROW_RECOMMENDED,path);apply(&menu,path);
    rgds_settings_menu_open(&menu);assert(menu.draft.active_preset==RGDS_PRESET_RECOMMENDED);
    tab(&menu,RGDS_CAT_DISPLAY,path);choose(&menu,RGDS_RESOLUTION,path);
    assert(menu.draft.active_preset==RGDS_PRESET_CUSTOM&&menu.draft.custom_image[0]==2);
    /* Failed save must leave both image and remembered custom unchanged. */
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,"/nonexistent/rgds/options.txt",rgds_settings_validate_candidate,NULL));
    assert(menu.open&&menu.error==2&&rgds_settings_get(RGDS_RESOLUTION)==1);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    rgds_settings_menu_open(&menu);
    assert(menu.draft.active_preset==RGDS_PRESET_RECOMMENDED&&menu.draft.custom_image[0]==3);
    /* Merely previewing an image and then selecting a factory preset must
     * not replace the last successfully applied My setup. */
    tab(&menu,RGDS_CAT_DISPLAY,path);choose(&menu,RGDS_RESOLUTION,path);
    tab(&menu,RGDS_CAT_PRESETS,path);choose(&menu,RGDS_ROW_ORIGINAL,path);apply(&menu,path);
    rgds_settings_menu_open(&menu);assert(menu.draft.custom_image[0]==3);
    choose(&menu,RGDS_ROW_RECOMMENDED,path);apply(&menu,path);
    rgds_settings_menu_open(&menu);
    tab(&menu,RGDS_CAT_DISPLAY,path);choose(&menu,RGDS_RESOLUTION,path);apply(&menu,path);
    assert(rgds_settings_load(path));rgds_settings_menu_open(&menu);
    assert(menu.draft.active_preset==RGDS_PRESET_CUSTOM&&menu.draft.custom_image[0]==2);
    choose(&menu,RGDS_ROW_ORIGINAL,path);apply(&menu,path);
    rgds_settings_menu_open(&menu);choose(&menu,RGDS_ROW_CUSTOM,path);apply(&menu,path);
    assert(rgds_settings_get(RGDS_RESOLUTION)==2&&rgds_settings_get(RGDS_FPS)==2);
    assert(rgds_settings_get(RGDS_VOL_MUSIC)==70&&rgds_settings_get(RGDS_DEADZONE)==12);
    /* Real chooser, conflict confirmation, cancel, swap, then persisted controls. */
    rgds_settings_menu_open(&menu);tab(&menu,RGDS_CAT_CONTROLS,path);choose(&menu,RGDS_ROW_MAPPING,path);
    assert(menu.category==RGDS_CAT_MAPPING);choose(&menu,RGDS_REMAP_A,path);
    assert(menu.mapping_active&&menu.mapping_value==RGDS_ACT_A);
    assert(rgds_settings_menu_nav(&menu,0,0,1,0,path,rgds_settings_validate_candidate,NULL));
    assert(menu.mapping_value==RGDS_ACT_B);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert(!menu.mapping_active&&menu.draft.value[RGDS_REMAP_A]==RGDS_ACT_A&&menu.draft.value[RGDS_REMAP_B]==RGDS_ACT_B);
    choose(&menu,RGDS_REMAP_A,path);
    assert(rgds_settings_menu_nav(&menu,0,0,1,0,path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_nav(&menu,0,0,0,5,path,rgds_settings_validate_candidate,NULL));
    assert(!menu.mapping_active&&menu.draft.value[RGDS_REMAP_A]==RGDS_ACT_B&&menu.draft.value[RGDS_REMAP_B]==RGDS_ACT_A);
    assert(rgds_settings_get(RGDS_REMAP_A)==RGDS_ACT_A);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL)&&menu.category==RGDS_CAT_CONTROLS&&menu.open);
    apply(&menu,path);assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_REMAP_A)==RGDS_ACT_B);
    assert(PortRgds_RightCameraEnabled()&&rgds_settings_get(RGDS_CAMERA_SENS)==100);
    rgds_settings_menu_open(&menu);tab(&menu,RGDS_CAT_CONTROLS,path);
    choose(&menu,RGDS_RIGHT_STICK_CAMERA,path);
    choose(&menu,RGDS_CAMERA_INVERT_X,path);
    choose(&menu,RGDS_CAMERA_INVERT_Y,path);
    choose(&menu,RGDS_CAMERA_SENS,path);
    assert(rgds_settings_menu_nav(&menu,0,0,1,0,path,rgds_settings_validate_candidate,NULL));
    apply(&menu,path);
    assert(rgds_settings_load(path)&&!PortRgds_RightCameraEnabled());
    assert(rgds_settings_get(RGDS_CAMERA_INVERT_X)&&rgds_settings_get(RGDS_CAMERA_INVERT_Y));
    assert(rgds_settings_get(RGDS_CAMERA_SENS)==110);
    rgds_settings_menu_open(&menu);tab(&menu,RGDS_CAT_CONTROLS,path);choose(&menu,RGDS_ROW_RESTORE_CONTROLS,path);
    assert(menu.restore_pending);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.restore_pending&&menu.open&&menu.draft.value[RGDS_REMAP_A]==RGDS_ACT_B);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert(!menu.restore_pending&&menu.open&&menu.draft.value[RGDS_REMAP_A]==RGDS_ACT_B);
    restore_controls_ui(&menu,path);apply(&menu,path);
    assert(PortRgds_RightCameraEnabled()&&rgds_settings_get(RGDS_CAMERA_SENS)==100);
    assert(!rgds_settings_get(RGDS_CAMERA_INVERT_X)&&!rgds_settings_get(RGDS_CAMERA_INVERT_Y));
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_REMAP_A)==RGDS_ACT_A&&rgds_settings_get(RGDS_REMAP_B)==RGDS_ACT_B);
    assert(rgds_settings_get(RGDS_DEADZONE)==0&&rgds_settings_get(RGDS_SENSITIVITY)==100);
    assert(rgds_settings_get(RGDS_VOL_MUSIC)==70&&rgds_settings_get(RGDS_RESOLUTION)==2&&rgds_settings_get(RGDS_OVERLAY)==2);
    /* Ambiguous duplicate mappings are not silently stolen. */
    assert(rgds_settings_set(RGDS_REMAP_X,RGDS_ACT_B));
    rgds_settings_menu_open(&menu);tab(&menu,RGDS_CAT_CONTROLS,path);choose(&menu,RGDS_ROW_MAPPING,path);choose(&menu,RGDS_REMAP_A,path);
    assert(rgds_settings_menu_nav(&menu,0,0,1,0,path,rgds_settings_validate_candidate,NULL));
    assert(rgds_settings_menu_nav(&menu,0,0,0,5,path,rgds_settings_validate_candidate,NULL));
    assert(menu.mapping_active&&menu.draft.value[RGDS_REMAP_A]==RGDS_ACT_A&&menu.draft.value[RGDS_REMAP_B]==RGDS_ACT_B&&menu.draft.value[RGDS_REMAP_X]==RGDS_ACT_B);
    /* Explicit new mode takes precedence over legacy boolean in either order;
     * malformed custom state is recovered from the active values. */
    write_profile(path,"overlay_mode=1\noverlay=1\nresolution=2\npreset=0\ncustom_resolution=99\n");
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_OVERLAY)==1);
    rgds_settings_menu_open(&menu);
    assert(menu.draft.active_preset==RGDS_PRESET_CUSTOM&&menu.draft.custom_image[0]==2);
    assert(!unlink(path)&&rgds_settings_load(path));
    rgds_settings_menu_open(&menu);choose(&menu,RGDS_ROW_CUSTOM,path);
    assert(menu.category==RGDS_CAT_DISPLAY&&!menu.dirty);
    assert(!rmdir(dir));rgds_settings_capabilities(0);
    puts("PASS: image-only profiles, remembered Custom across exec, rollback, legacy migration, remap swap/cancel and control-only reset");
}
static void test_graphics_profiles(void){
    char dir[]="/tmp/rgds-graphics-XXXXXX";assert(mkdtemp(dir));
    char path[256];assert(snprintf(path,sizeof path,"%s/options.txt",dir)>0);
    struct RgdsCapabilities caps;memset(caps.enabled,1,sizeof caps.enabled);
    rgds_settings_set_capabilities(&caps);assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==1&&rgds_settings_get(RGDS_FPS)==2);
    struct RgdsSettingsMenu menu;rgds_settings_menu_open(&menu);
    choose(&menu,RGDS_ROW_PERFORMANCE,path);
    assert(menu.draft.value[RGDS_RESOLUTION]==0&&menu.draft.value[RGDS_FPS]==2);
    apply(&menu,path);assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==0&&rgds_settings_get(RGDS_FPS)==2);
    rgds_settings_menu_open(&menu);choose(&menu,RGDS_ROW_RECOMMENDED,path);
    assert(menu.draft.value[RGDS_RESOLUTION]==1&&menu.draft.value[RGDS_FPS]==2);
    apply(&menu,path);assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==1&&rgds_settings_get(RGDS_FPS)==2);
    rgds_settings_menu_open(&menu);choose(&menu,RGDS_ROW_QUALITY,path);
    assert(menu.draft.value[RGDS_RESOLUTION]==2&&menu.draft.value[RGDS_FPS]==1);
    apply(&menu,path);assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==2&&rgds_settings_get(RGDS_FPS)==1);
    rgds_settings_menu_open(&menu);tab(&menu,RGDS_CAT_DISPLAY,path);
    choose(&menu,RGDS_RESOLUTION,path);
    assert(menu.draft.value[RGDS_RESOLUTION]==3);
    apply(&menu,path);assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==3&&rgds_settings_get(RGDS_FPS)==1);
    rgds_settings_set_resolution_mask(UINT32_C(0x07));
    assert(!rgds_settings_resolution_available(3)&&rgds_settings_resolution_available(2));
    rgds_settings_menu_open(&menu);tab(&menu,RGDS_CAT_DISPLAY,path);
    choose(&menu,RGDS_RESOLUTION,path);
    assert(menu.draft.value[RGDS_RESOLUTION]==0); /* skips unavailable native mode */
    assert(rgds_settings_set(RGDS_RESOLUTION,2));
    assert(!rgds_settings_validate_candidate(&(struct RgdsSettings){
        .value={[RGDS_RESOLUTION]=3,[RGDS_FPS]=1,[RGDS_FILTER_MODE]=0,[RGDS_DITHER]=1},
        .active_preset=RGDS_PRESET_CUSTOM,.custom_image={3,1,0,1}},NULL));
    rgds_settings_set_resolution_mask(UINT32_C(0x0f));
    const int profiles[]={RGDS_ROW_PERFORMANCE,RGDS_ROW_RECOMMENDED,RGDS_ROW_QUALITY,
        RGDS_ROW_ORIGINAL,RGDS_ROW_CUSTOM};
    for(int i=0;i<5;i++){
        rgds_settings_menu_open(&menu);choose(&menu,profiles[i],path);apply(&menu,path);
        rgds_settings_menu_open(&menu);
        struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
        int n=rgds_settings_menu_rows(&menu,rows,RGDS_OPTION_COUNT);
        assert(menu.category==RGDS_CAT_PRESETS&&menu.selected==i&&n==5&&rows[i].option==profiles[i]);
        const struct RgdsSettingsPainter painter={discard_rect,capture_text};
        active_marker_y=-1;rgds_settings_menu_draw(&menu,&painter,NULL);
        assert(active_marker_y==RGDS_MENU_LIST_Y+i*RGDS_MENU_ROW_H+1);
        assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    }
    /* Contract update: an imported Custom resolution unsupported by the
     * Original remains visible as N/A and is a route to Image editing. Merely
     * opening/closing must not replace the preference in the options file. */
    const char *unsupported_custom=
        "resolution=3\nfps=2\nfilter_mode=0\ndithering=1\npreset=2\n"
        "custom_resolution=3\ncustom_fps=2\ncustom_filter_mode=0\ncustom_dithering=1\n";
    write_profile(path,unsupported_custom);
    rgds_settings_set_resolution_mask(UINT32_C(0x07));
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==3);
    rgds_settings_menu_open(&menu);
    struct RgdsSettingsRow unsupported_rows[RGDS_OPTION_COUNT];
    int unsupported_n=rgds_settings_menu_rows(&menu,unsupported_rows,RGDS_OPTION_COUNT);
    assert(unsupported_n==5&&menu.selected==4&&unsupported_rows[4].option==RGDS_ROW_CUSTOM);
    assert(!strcmp(unsupported_rows[4].detail,"1024x768 (N/A)/60"));
    choose(&menu,RGDS_ROW_CUSTOM,path);
    assert(menu.category==RGDS_CAT_DISPLAY&&!menu.dirty&&menu.draft.value[RGDS_RESOLUTION]==3);
    assert(rgds_settings_menu_nav(&menu,0,0,0,2,path,rgds_settings_validate_candidate,NULL));
    assert_profile_bytes(path,unsupported_custom);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==3);
    rgds_settings_set_resolution_mask(UINT32_C(0x0f));
    assert(!unlink(path)&&!rmdir(dir));rgds_settings_set_capabilities(NULL);
    puts("PASS: Performance/Balanced/Quality and native Custom graphics persist independently");
}
static void test_plus_legacy_unrelated_save(void){
    char dir[]="/tmp/rgds-plus-legacy-XXXXXX";assert(mkdtemp(dir));
    char path[256];assert(snprintf(path,sizeof path,"%s/options.txt",dir)>0);
    const char *plus="resolution=0\nfps=0\ndithering=1\nfilter_mode=0\n"
        "vol_music=70\ndeadzone=12\nsensitivity=130\nremap_rt=7\n";
    write_profile(path,"resolution=0\n");
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==0&&
           rgds_settings_get(RGDS_FPS)==2);
    write_profile(path,"fps=0\n");
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==1&&
           rgds_settings_get(RGDS_FPS)==0);
    write_profile(path,plus);
    struct RgdsCapabilities caps;memset(caps.enabled,1,sizeof caps.enabled);
    rgds_settings_set_capabilities(&caps);
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==0&&rgds_settings_get(RGDS_FPS)==0);
    assert(rgds_settings_get(RGDS_DEADZONE)==12&&rgds_settings_get(RGDS_SENSITIVITY)==130&&
           rgds_settings_get(RGDS_REMAP_RT)==7);
    assert_profile_bytes(path,plus); /* Load/migration never rewrites the Plus file. */

    struct RgdsSettingsMenu menu;rgds_settings_menu_open(&menu);
    tab(&menu,RGDS_CAT_AUDIO,path);
    assert(rgds_settings_menu_tap(&menu,200,RGDS_MENU_LIST_Y+RGDS_MENU_ROW_H+7,
        path,rgds_settings_validate_candidate,NULL));
    assert(menu.dirty&&menu.draft.value[RGDS_RESOLUTION]==0&&menu.draft.value[RGDS_FPS]==0);
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(menu.open&&!menu.dirty&&menu.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    const struct RgdsSettingsPainter painter={discard_rect,capture_text};
    saw_saved_label=0;rgds_settings_menu_draw(&menu,&painter,NULL);assert(saw_saved_label);
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==0&&rgds_settings_get(RGDS_FPS)==0);
    assert(rgds_settings_get(RGDS_DEADZONE)==12&&rgds_settings_get(RGDS_SENSITIVITY)==130&&
           rgds_settings_get(RGDS_REMAP_RT)==7);
    /* A second Apply dismisses the acknowledgement without another write. */
    assert(rgds_settings_menu_nav(&menu,0,0,0,1,path,rgds_settings_validate_candidate,NULL));
    assert(!menu.open);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==0&&
           rgds_settings_get(RGDS_FPS)==0&&rgds_settings_get(RGDS_DEADZONE)==12);
    assert(!unlink(path)&&!rmdir(dir));rgds_settings_set_capabilities(NULL);
    puts("PASS: Plus Original survives unrelated edit/save; success feedback dismisses on second Apply");
}
int main(int argc,char **argv){
    if(argc==3&&!strcmp(argv[1],"--check-original-preset")){
        assert(rgds_settings_load(argv[2]));struct RgdsSettingsMenu m;rgds_settings_menu_open(&m);
        assert(m.draft.active_preset==RGDS_PRESET_ORIGINAL&&m.draft.value[RGDS_FPS]==0);
        assert(m.draft.custom_image[0]==3&&m.draft.custom_image[1]==2&&m.draft.custom_image[2]==1&&m.draft.custom_image[3]==0);
        assert(m.draft.value[RGDS_VOL_MUSIC]==70&&m.draft.value[RGDS_DEADZONE]==12&&m.draft.value[RGDS_OVERLAY]==2);
        return 0;
    }
    if(argc==5&&!strcmp(argv[1],"--check-profile")){
        assert(rgds_settings_get(RGDS_DEADZONE)==0&&rgds_settings_get(RGDS_SENSITIVITY)==100);
        assert(rgds_settings_load(argv[2]));
        assert(rgds_settings_get(RGDS_DEADZONE)==atoi(argv[3]));
        assert(rgds_settings_get(RGDS_SENSITIVITY)==atoi(argv[4]));
        return 0;
    }
    assert(argc==1);
    test_default_deadzone(argv[0]);
    test_image_presets_and_mapping(argv[0]);
    test_graphics_profiles();
    test_plus_legacy_unrelated_save();
    char dir[]="/tmp/rgds-settings-XXXXXX";assert(mkdtemp(dir));
    char path[256];snprintf(path,sizeof path,"%s/options.txt",dir);
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_RESOLUTION)==1);
    assert(rgds_settings_get(RGDS_AUTOSAVE)==0);
    assert(rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==120);
    assert(rgds_settings_get(RGDS_AUTOSAVE_ON_EXIT)==0);
    FILE *legacy=fopen(path,"w");assert(legacy);
    fputs("autosave=1\nautosave_interval_seconds=300\nautosave_on_exit=1\n",legacy);
    assert(fclose(legacy)==0);
    assert(rgds_settings_load(path));
    assert(rgds_settings_get(RGDS_AUTOSAVE)==0&&rgds_settings_get(RGDS_AUTOSAVE_ON_EXIT)==0);
    assert(rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==300);
    FILE *interval=fopen(path,"w");assert(interval);
    fputs("autosave_interval_seconds=1000\n",interval);assert(fclose(interval)==0);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==1000);
    interval=fopen(path,"w");assert(interval);
    fputs("autosave_interval_seconds=1020\n",interval);assert(fclose(interval)==0);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==1020);
    interval=fopen(path,"w");assert(interval);
    fputs("autosave_interval_seconds=3600\n",interval);assert(fclose(interval)==0);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==3600);
    interval=fopen(path,"w");assert(interval);
    fputs("autosave_interval_seconds=3601\nresolution=1001\n",interval);assert(fclose(interval)==0);
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==120);
    assert(rgds_settings_get(RGDS_RESOLUTION)==1);
    rgds_settings_capabilities(RGDS_CAP(RGDS_FAST_TEXT)|RGDS_CAP(RGDS_SKIP_CS));
    assert(!PortRgds_FastTextEnabled()&&!PortRgds_SkipCutsceneEnabled());
    assert(rgds_settings_fps(rgds_settings_get(RGDS_FPS))==60);
    assert(rgds_settings_fps(0)==20&&rgds_settings_fps(1)==30&&!rgds_settings_set(RGDS_FPS,3));
    for(int i=0;i<4;i++){int w,h;assert(rgds_settings_size(i,&w,&h));assert(w*3==h*4);}
    assert(!rgds_settings_set(RGDS_RESOLUTION,4));
    FILE *saved_resolution=fopen(path,"w");assert(saved_resolution);
    fputs("resolution=2\n",saved_resolution);assert(!fclose(saved_resolution));
    assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==2);
    assert(!unlink(path));assert(rgds_settings_load(path)&&rgds_settings_get(RGDS_RESOLUTION)==1);
    struct RgdsSettingsMenu m;struct RgdsSettingsRow rows[6];int ok=0;
    rgds_settings_menu_open(&m);
    assert(rgds_settings_menu_rows(&m,rows,6)==0); /* Presets need all four image capabilities. */
    assert(rgds_settings_menu_tap(&m,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8,path,accept,&ok)); /* Game */
    assert(rgds_settings_menu_rows(&m,rows,6)==2);
    assert(rgds_settings_menu_tap(&m,50,60,path,accept,&ok)&&!m.dirty);
    assert(rgds_settings_menu_tap(&m,270,60,path,accept,&ok));
    assert(rgds_settings_menu_tap(&m,275,225,path,accept,&ok)&&m.error==1&&!PortRgds_FastTextEnabled());
    ok=1;assert(rgds_settings_menu_tap(&m,275,225,path,accept,&ok)&&m.open&&m.error==RGDS_SETTINGS_FEEDBACK_SAVED&&PortRgds_FastTextEnabled());
    assert(rgds_settings_menu_tap(&m,275,225,path,accept,&ok)&&!m.open);
    assert(rgds_settings_set(RGDS_FAST_TEXT,0)&&rgds_settings_load(path)&&PortRgds_FastTextEnabled());
    /* Failed save and cancel must not change live state or persisted data. */
    rgds_settings_menu_open(&m);
    assert(rgds_settings_menu_tap(&m,RGDS_MENU_TAB_X(RGDS_CAT_GAME)+20,RGDS_MENU_TAB_Y+8,path,accept,&ok));
    assert(rgds_settings_menu_tap(&m,270,60,path,accept,&ok));
    assert(rgds_settings_menu_tap(&m,275,225,"/nonexistent/rgds/options.txt",accept,&ok)&&m.error==2&&PortRgds_FastTextEnabled());
    assert(rgds_settings_menu_tap(&m,40,225,path,accept,&ok)&&!m.open&&PortRgds_FastTextEnabled());
    rgds_settings_capabilities(RGDS_CAP(RGDS_RESOLUTION)|RGDS_CAP(RGDS_DITHER)|RGDS_CAP(RGDS_FILTER_MODE)|RGDS_CAP(RGDS_FPS));
    assert(!(rgds_settings_available()&RGDS_CAP(RGDS_AUTOSAVE)));
    assert(rgds_settings_set(RGDS_AUTOSAVE_INTERVAL,300));
    assert(rgds_settings_set(RGDS_AUTOSAVE_ON_EXIT,1));
    assert(rgds_settings_set(RGDS_FPS,1)&&rgds_settings_save(path));
    assert(rgds_settings_load(path)&&rgds_settings_fps(rgds_settings_get(RGDS_FPS))==30);
    assert(rgds_settings_get(RGDS_AUTOSAVE_INTERVAL)==300&&rgds_settings_get(RGDS_AUTOSAVE_ON_EXIT)==0);
    rgds_settings_menu_open(&m);
    assert(rgds_settings_menu_tap(&m,270,RGDS_MENU_LIST_Y+RGDS_MENU_ROW_H+7,path,accept,&ok)); /* Recommended */
    assert(rgds_settings_menu_tap(&m,275,225,path,accept,&ok)&&m.open&&m.error==RGDS_SETTINGS_FEEDBACK_SAVED);
    assert(rgds_settings_load(path)&&rgds_settings_fps(rgds_settings_get(RGDS_FPS))==60);
    /* Original changes the presentation target, not game preferences. */
    rgds_settings_menu_open(&m);
    assert(rgds_settings_menu_nav(&m,0,1,0,0,path,accept,&ok));
    assert(rgds_settings_menu_nav(&m,0,1,0,0,path,accept,&ok));
    assert(rgds_settings_menu_nav(&m,0,0,0,5,path,accept,&ok)&&m.dirty); /* Original */
    assert(rgds_settings_menu_nav(&m,0,0,0,1,path,accept,&ok)&&m.open&&m.error==RGDS_SETTINGS_FEEDBACK_SAVED); /* APPLY */
    assert(rgds_settings_fps(rgds_settings_get(RGDS_FPS))==20);
    const uint8_t plain[]={'A','B',2},page[]={'A',4},choice[]={0x1b,'A','B',2},wait[]={'A',0x0d,'B',2};
    const uint8_t color[]={5,4,'A',2},next[]={'A',7,0x10,0x02},timed[]={'A',0x0c,5},song[]={'A',0x10,2},unskip[]={0x1a,'A',2};
    const uint16_t wide[]={0x824f,0x81a4,0x8250,0x8170};
    assert(PortRgds_RevealText(plain,2,1,0)==3);
    assert(PortRgds_RevealText(page,1,1,0)==2);
    assert(PortRgds_RevealText(choice,3,1,0)==4);
    assert(PortRgds_RevealText(wait,3,1,0)==2&&PortRgds_RevealText(wait,3,3,0)==4);
    assert(PortRgds_RevealText(color,3,1,0)==4);
    assert(PortRgds_RevealText(next,3,1,0)==2);
    assert(!PortRgds_RevealText(timed,2,1,0)&&!PortRgds_RevealText(song,2,1,0)&&PortRgds_RevealText(unskip,2,1,0)==3);
    assert(!PortRgds_RevealText(plain,200,1,0)&&!PortRgds_RevealText(plain,2,3,0));
    assert(PortRgds_RevealText(wide,3,1,1)==2&&PortRgds_RevealText(wide,3,3,1)==4);
    assert(rgds_settings_get(RGDS_TOP_HUD)==2);
    assert(rgds_settings_set(RGDS_TOP_HUD,1)&&rgds_settings_get(RGDS_TOP_HUD)==1);
    assert(!rgds_settings_set(RGDS_TOP_HUD,3));
    assert(rgds_settings_get(RGDS_ENEMY_HP)==0&&rgds_settings_set(RGDS_ENEMY_HP,1)&&rgds_settings_set(RGDS_ENEMY_HP,0));
    assert(rgds_settings_get(RGDS_MAP_ZOOM)==0&&rgds_settings_set(RGDS_MAP_ZOOM,1));
    assert(!unlink(path)&&!rmdir(dir));
#ifdef RGDS_SETTINGS_TESTING
    test_settings_publication(argv[0]);
#endif
    puts("settings regression: pass");return 0;
}
