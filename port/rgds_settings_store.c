#define _POSIX_C_SOURCE 200809L
#include "rgds_settings_internal.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

static const char *const keys[RGDS_OPTION_COUNT]={
    "resolution","dithering","fast_text","skip_cutscenes","overlay","top_hud","fps",
    "enemy_hp","map_zoom",
    "vol_master","vol_music","vol_sfx",
    "deadzone","sensitivity","invert_aim_y","bow_reticle","hookshot_range",
    "low_health_alarm","crit_health_shake",
    "remap_a","remap_b","remap_x","remap_y","remap_l","remap_r","remap_back","remap_rt","remap_lt",
    "text_speed","fast_ocarina","better_owl","fast_save",
    "fast_chests","fast_pause","fast_rupee","instant_putaway",
    "fast_bottle","fast_climb","fast_block_push","fast_crawl",
    "fast_king_zora","instant_scarecrow","fast_farore",
    "autosave","autosave_interval_seconds","autosave_on_exit",
    "filter_mode","filter_intensity",
    "fix_zora_hint","fix_water_spawns","fix_pause_lr","fix_entrance_icons","fix_gerudo_clothes","fix_two_handed_idle",
    "fix_deku_nut_upgrade","fix_floor_switches","fix_darunia_dance","fix_eyes_open_sleeping",
    "fix_camera_drift","fix_camera_swing","fix_ledge_swing_rate","fix_vine_fall",
    "fix_camera_surface_hop",
    "fix_gravedigging_tour",
    "fix_vanishing_paths",
    "right_stick_camera","camera_invert_x","camera_invert_y","camera_sensitivity"
};
static const char *const custom_keys[RGDS_IMAGE_FIELDS]={"custom_resolution","custom_fps","custom_filter_mode","custom_dithering"};
const char *rgds_settings_default_path(void){
    struct stat st;
    return (stat("config",&st)==0&&S_ISDIR(st.st_mode))?"config/options.txt":"options.txt";
}

int rgds_settings_store_load(const char *path,struct RgdsSettings *out){
    struct RgdsSettings next;rgds_settings_defaults(&next);
    if(!path||!out)return 0;
    FILE *f=fopen(path,"r");
    if(!f){if(errno==ENOENT){*out=next;return 1;}return 0;}
    int saved_preset=-1,custom_mask=0,overlay_mode=-1,legacy_overlay=-1;
    char line[128];
    while(fgets(line,sizeof line,f)){
        size_t n=strlen(line);
        if(n&&line[n-1]!='\n'&&!feof(f)){int ch;while((ch=fgetc(f))!=EOF&&ch!='\n'){}continue;}
        line[strcspn(line,"\r\n")]=0;
        char *eq=strchr(line,'=');if(!eq)continue;*eq++=0;
        if(eq[0]<'0'||eq[0]>'9')continue;
        char *end=NULL;errno=0;
        long v=strtol(eq,&end,10);
        if(errno||!end||*end||v<0||v>3600)continue;
        if(!strcmp(line,"preset")){if(v<RGDS_PRESET_COUNT)saved_preset=(int)v;continue;}
        if(!strcmp(line,"overlay_mode")){if(v<=2)overlay_mode=(int)v;continue;}
        if(!strcmp(line,"overlay")){if(v<=1)legacy_overlay=(int)v;continue;}
        int image_key=0;
        for(int i=0;i<RGDS_IMAGE_FIELDS;i++)if(!strcmp(line,custom_keys[i])){
            image_key=1;
            if(rgds_settings_value_valid(rgds_settings_image_keys[i],(int)v)){next.custom_image[i]=(int)v;custom_mask|=1<<i;}
            else custom_mask&=~(1<<i);
            break;
        }
        if(image_key)continue;
        for(int k=0;k<RGDS_OPTION_COUNT;k++)if(!strcmp(line,keys[k])&&
            v<=(k==RGDS_AUTOSAVE_INTERVAL?3600:1000)&&rgds_settings_value_valid(k,(int)v))next.value[k]=(int)v;
    }
    int ok=!ferror(f);if(fclose(f))ok=0;
#ifndef RGDS_PRIVATE_AUTOSAVE
    /* Older builds exposed a placeholder toggle. Never let that stale value
     * silently enable the experimental writer in a newer normal build. */
    next.value[RGDS_AUTOSAVE]=0;
    next.value[RGDS_AUTOSAVE_ON_EXIT]=0;
#endif
    /* Old boolean overlay=1 meant the full overlay. New explicit mode wins
     * independent of line order; keep the legacy boolean on write. */
    if(overlay_mode>=0)next.value[RGDS_OVERLAY]=overlay_mode;
    else if(legacy_overlay>=0)next.value[RGDS_OVERLAY]=legacy_overlay?2:0;
    int complete_custom=custom_mask==(1<<RGDS_IMAGE_FIELDS)-1;
    if(!complete_custom)rgds_settings_remember_image(&next);
    if(saved_preset>=RGDS_PRESET_PERFORMANCE&&saved_preset<=RGDS_PRESET_QUALITY&&
       rgds_settings_image_matches(&next,saved_preset))next.active_preset=saved_preset;
    else if(rgds_settings_image_matches(&next,RGDS_PRESET_ORIGINAL))next.active_preset=RGDS_PRESET_ORIGINAL;
    else if(rgds_settings_image_matches(&next,RGDS_PRESET_RECOMMENDED))next.active_preset=RGDS_PRESET_RECOMMENDED;
    else if(complete_custom&&saved_preset==RGDS_PRESET_CUSTOM&&rgds_settings_image_matches(&next,saved_preset))
        next.active_preset=saved_preset;
    else{next.active_preset=RGDS_PRESET_CUSTOM;rgds_settings_remember_image(&next);}
    if(ok)*out=next;
    return ok;
}
#ifdef RGDS_SETTINGS_TESTING
static enum RgdsSettingsTestFault injected_fault;
void rgds_settings_test_fault(enum RgdsSettingsTestFault fault){injected_fault=fault;}
static int settings_fail(enum RgdsSettingsTestFault fault){return fault==injected_fault;}
#else
#define settings_fail(fault) 0
#endif
int rgds_settings_sync_parent(const char *path){
    char *parent=strdup(path);if(!parent)return 0;
    char *slash=strrchr(parent,'/');
    if(slash==parent)slash[1]=0;
    else if(slash)*slash=0;
    int fd=open(slash?parent:".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    free(parent);
    if(fd<0)return 0;
    int ok=!settings_fail(RGDS_SETTINGS_FAIL_DIR_SYNC)&&fsync(fd)==0;
    if(close(fd))ok=0;
    return ok;
}
int rgds_settings_store_save(const char *path,const struct RgdsSettings *candidate){
    if(!path||!*path||!candidate||!rgds_settings_valid_image_state(candidate))return 0;
    size_t n=strlen(path);if(n>4096)return 0;
    char *tmp=malloc(n+12);if(!tmp)return 0;
    snprintf(tmp,n+12,"%s.tmp.XXXXXX",path);
    int fd=settings_fail(RGDS_SETTINGS_FAIL_CREATE)?-1:mkstemp(tmp);
    if(fd<0){free(tmp);return 0;}
    FILE *f=fdopen(fd,"w");int ok=f!=NULL;
    if(f){
        for(int k=0;k<RGDS_OPTION_COUNT&&ok;k++){
            if((k==RGDS_OPTION_COUNT/2&&settings_fail(RGDS_SETTINGS_FAIL_WRITE))||
               fprintf(f,"%s=%d\n",keys[k],k==RGDS_OVERLAY?!!candidate->value[k]:candidate->value[k])<0)ok=0;
        }
        if(ok&&fprintf(f,"overlay_mode=%d\npreset=%d\n",candidate->value[RGDS_OVERLAY],candidate->active_preset)<0)ok=0;
        for(int i=0;i<RGDS_IMAGE_FIELDS&&ok;i++)
            if(fprintf(f,"%s=%d\n",custom_keys[i],candidate->custom_image[i])<0)ok=0;
        if(ok&&(fflush(f)||settings_fail(RGDS_SETTINGS_FAIL_FILE_SYNC)||fsync(fd)))ok=0;
        if(fclose(f))ok=0;
    }else close(fd);
    if(ok&&(settings_fail(RGDS_SETTINGS_FAIL_RENAME)||rename(tmp,path)))ok=0;
    if(!ok)unlink(tmp);
    else if(!rgds_settings_sync_parent(path)){
        fprintf(stderr,"[settings] published options; parent directory sync unconfirmed\n");
        free(tmp);return RGDS_STORE_PUBLISHED;
    }
    free(tmp);return ok;
}
