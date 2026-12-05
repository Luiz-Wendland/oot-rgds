#define _POSIX_C_SOURCE 200809L
#include "rgds_settings.h"
#include "rgds_menu_font.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void dummy_rect(void *ctx,int x,int y,int w,int h,unsigned rgb){(void)ctx;(void)x;(void)y;(void)w;(void)h;(void)rgb;}
static void dummy_text(void *ctx,int x,int y,const char *s,unsigned rgb,int scale){
    (void)ctx;(void)x;(void)y;(void)rgb;(void)scale;
    assert(s!=NULL);
    assert(x>=0&&y>=0&&x+rgds_menu_text_width(s)*scale<=320&&y+RGDS_MENU_FONT_HGT*scale<=240);
    for(const unsigned char *p=(const unsigned char*)s;*p;p++)assert(*p>=32&&*p<=126);
}
static int allow_all(const struct RgdsSettings *s,void *ctx){(void)s;(void)ctx;return 1;}

int main(void){
    char dir[]="/tmp/rgds-phase4-test-XXXXXX";
    assert(mkdtemp(dir)!=NULL);
    char path[512];
    snprintf(path,sizeof path,"%s/options.txt",dir);

    /* 1. All new options default to 0 (vanilla preserved) */
    struct RgdsSettings def;
    rgds_settings_defaults(&def);
    for(int k=RGDS_TEXT_SPEED;k<=RGDS_FAST_FARORE;k++){
        assert(def.value[k]==0);
    }

    assert(rgds_settings_load(path));
    struct RgdsCapabilities caps;
    memset(caps.enabled,1,sizeof caps.enabled);
    rgds_settings_set_capabilities(&caps);

    assert(PortRgds_TextSpeed()==0);
    assert(!PortRgds_FastOcarinaEnabled());
    assert(!PortRgds_BetterOwlEnabled());
    assert(!PortRgds_FastSaveEnabled());
    assert(!PortRgds_FastChestsEnabled());
    assert(!PortRgds_FastPauseEnabled());
    assert(!PortRgds_FastRupeeEnabled());
    assert(!PortRgds_InstantPutawayEnabled());
    assert(!PortRgds_FastBottleEnabled());
    assert(!PortRgds_FastClimbEnabled());
    assert(!PortRgds_FastBlockPushEnabled());
    assert(!PortRgds_FastCrawlEnabled());
    assert(!PortRgds_FastKingZoraEnabled());
    assert(!PortRgds_InstantScarecrowEnabled());
    assert(!PortRgds_FastFaroreEnabled());

    /* 2. Toggle and persist all new options */

    assert(rgds_settings_set(RGDS_TEXT_SPEED,2));
    assert(rgds_settings_set(RGDS_FAST_OCARINA,1));
    assert(rgds_settings_set(RGDS_BETTER_OWL,1));
    assert(rgds_settings_set(RGDS_FAST_SAVE,1));
    assert(rgds_settings_set(RGDS_FAST_CHESTS,1));
    assert(rgds_settings_set(RGDS_FAST_PAUSE,1));
    assert(rgds_settings_set(RGDS_FAST_RUPEE,1));
    assert(rgds_settings_set(RGDS_INSTANT_PUTAWAY,1));
    assert(rgds_settings_set(RGDS_FAST_BOTTLE,1));
    assert(rgds_settings_set(RGDS_FAST_CLIMB,1));
    assert(rgds_settings_set(RGDS_FAST_BLOCK_PUSH,1));
    assert(rgds_settings_set(RGDS_FAST_CRAWL,1));
    assert(rgds_settings_set(RGDS_FAST_KING_ZORA,1));
    assert(rgds_settings_set(RGDS_INSTANT_SCARECROW,1));
    assert(rgds_settings_set(RGDS_FAST_FARORE,1));
    assert(rgds_settings_save(path));

    rgds_settings_defaults(&def);

    assert(rgds_settings_load(path));

    assert(PortRgds_TextSpeed()==2);
    const unsigned char plain[]={'A','B','C','D','E',0x02};
    const unsigned char color[]={'A',0x05,0x40,'B','C',0x02};
    const unsigned char wait[]={'A','B',0x0d,'C',0x02};
    const unsigned char choice[]={'A',0x1b,'B','C',0x02};
    assert(PortRgds_TextAdvance(plain,5,1)==5);
    assert(PortRgds_TextAdvance(color,5,1)==1);
    assert(PortRgds_TextAdvance(color,5,3)==3); /* do not mistake color arg for printable */
    assert(PortRgds_TextAdvance(color,5,4)==5);
    assert(PortRgds_TextAdvance(wait,4,1)==2);
    assert(PortRgds_TextAdvance(wait,4,3)==3);
    assert(PortRgds_TextAdvance(choice,4,1)==1);
    assert(PortRgds_TextAdvance(plain,200,1)==1);
    assert(rgds_settings_set(RGDS_TEXT_SPEED,1));
    assert(PortRgds_TextAdvance(plain,5,1)==3);
    assert(rgds_settings_set(RGDS_TEXT_SPEED,0));
    assert(PortRgds_TextAdvance(plain,5,1)==1);
    assert(rgds_settings_set(RGDS_TEXT_SPEED,2));
    assert(PortRgds_FastOcarinaEnabled());
    assert(PortRgds_BetterOwlEnabled());
    assert(PortRgds_FastSaveEnabled());
    assert(PortRgds_FastChestsEnabled());
    assert(PortRgds_FastPauseEnabled());
    assert(PortRgds_FastRupeeEnabled());
    assert(PortRgds_InstantPutawayEnabled());
    assert(PortRgds_FastBottleEnabled());
    assert(PortRgds_FastClimbEnabled());
    assert(PortRgds_FastBlockPushEnabled());
    assert(PortRgds_FastCrawlEnabled());
    assert(PortRgds_FastKingZoraEnabled());
    assert(PortRgds_InstantScarecrowEnabled());
    assert(PortRgds_FastFaroreEnabled());

    /* 3. Retired language keys are ignored and never persisted. */
    FILE *legacy=fopen(path,"a");assert(legacy);
    fputs("language=1\n",legacy);assert(fclose(legacy)==0);
    assert(rgds_settings_load(path)&&rgds_settings_save(path));
    FILE *saved=fopen(path,"r");assert(saved);
    char line[128];while(fgets(line,sizeof line,saved))assert(strncmp(line,"language=",9)!=0);
    assert(fclose(saved)==0);
    assert(RGDS_CAT_MENU_COUNT==6);
    /* All real options appear at most once; no All, Saves or duplicated
     * map zoom. Filter intensity exists only when a screen filter is on. */
    assert(rgds_settings_set(RGDS_FILTER_MODE,1));
    struct RgdsSettingsMenu m;struct RgdsSettingsPainter p={dummy_rect,dummy_text};
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
    rgds_settings_menu_open(&m);struct RgdsSettings original=m.draft;
    int seen[RGDS_OPTION_COUNT]={0};
    for(int cat=0;cat<RGDS_CAT_COUNT;cat++){
        rgds_settings_menu_open(&m);
        if(cat<RGDS_CAT_MENU_COUNT){
            assert(rgds_settings_menu_tap(&m,RGDS_MENU_TAB_X(cat)+20,RGDS_MENU_TAB_Y+8,path,allow_all,NULL));
        }else{
            int root=cat==RGDS_CAT_MAPPING?RGDS_CAT_CONTROLS:RGDS_CAT_ADVANCED;
            assert(rgds_settings_menu_tap(&m,RGDS_MENU_TAB_X(root)+20,RGDS_MENU_TAB_Y+8,path,allow_all,NULL));
            int action=cat==RGDS_CAT_MAPPING?RGDS_ROW_MAPPING:cat==RGDS_CAT_ENHANCEMENTS?RGDS_ROW_EXTRAS:
                cat==RGDS_CAT_FIX_GAMEPLAY?RGDS_ROW_FIX_GAMEPLAY:cat==RGDS_CAT_FIX_VISUAL?RGDS_ROW_FIX_VISUAL:RGDS_ROW_FIX_CAMERA;
            int n=rgds_settings_menu_rows(&m,rows,RGDS_OPTION_COUNT),i=0;
            while(i<n&&rows[i].option!=action)i++;
            assert(i<n);rgds_settings_menu_scroll_to(&m,i);
            assert(rgds_settings_menu_tap(&m,270,RGDS_MENU_LIST_Y+(i-m.scroll)*RGDS_MENU_ROW_H+7,path,allow_all,NULL));
        }
        assert(m.category==cat);
        int n=rgds_settings_menu_rows(&m,rows,RGDS_OPTION_COUNT);assert(n>0);
        for(int i=0;i<n;i++)if(rows[i].option<RGDS_OPTION_COUNT)assert(++seen[rows[i].option]==1);
        for(int i=0;i<n;i++){
            rgds_settings_menu_draw(&m,&p,NULL);
            assert(rgds_settings_menu_nav(&m,0,1,0,0,path,allow_all,NULL));
        }
        if(cat>=RGDS_CAT_MENU_COUNT){
            assert(rgds_settings_menu_nav(&m,0,0,0,2,path,allow_all,NULL)&&m.open);
            assert(m.category==(cat==RGDS_CAT_MAPPING?RGDS_CAT_CONTROLS:RGDS_CAT_ADVANCED));
        }
        assert(!memcmp(&m.draft,&original,sizeof original));
    }
    for(int k=0;k<RGDS_OPTION_COUNT;k++){
        int hidden=k==RGDS_MAP_ZOOM||(k>=RGDS_AUTOSAVE&&k<=RGDS_AUTOSAVE_ON_EXIT);
        assert(seen[k]==!hidden);
    }
    rgds_settings_menu_open(&m);m.category=RGDS_CAT_ENHANCEMENTS;
    int n=rgds_settings_menu_rows(&m,rows,RGDS_OPTION_COUNT);assert(n>RGDS_MENU_VISIBLE_ROWS);
    assert(rgds_settings_menu_tap(&m,294,170,path,allow_all,NULL)&&m.scroll==n-RGDS_MENU_VISIBLE_ROWS);
    assert(!memcmp(&m.draft,&original,sizeof original));
    assert(rgds_settings_menu_tap(&m,20,RGDS_MENU_LIST_Y+(RGDS_MENU_VISIBLE_ROWS-1)*RGDS_MENU_ROW_H+5,path,allow_all,NULL));
    assert(m.selected==n-1);
    rgds_settings_menu_draw(&m,&p,NULL);
    assert(rgds_settings_menu_tap(&m,300,78,path,allow_all,NULL)&&m.scroll==0);
    assert(rgds_settings_menu_tap(&m,20,RGDS_MENU_LIST_Y+5,path,allow_all,NULL)&&m.selected==0);
    assert(rgds_settings_menu_nav(&m,0,-1,0,0,path,allow_all,NULL)&&m.selected==n-1);
    assert(m.scroll==n-RGDS_MENU_VISIBLE_ROWS);
    int selected=m.selected,scroll=m.scroll;
    assert(rgds_settings_menu_nav(&m,0,0,0,2,path,allow_all,NULL)&&m.category==RGDS_CAT_ADVANCED);
    assert(rgds_settings_menu_tap(&m,270,RGDS_MENU_LIST_Y+RGDS_MENU_ROW_H+7,path,allow_all,NULL));
    assert(m.category==RGDS_CAT_ENHANCEMENTS&&m.selected==selected&&m.scroll==scroll);
    assert(!memcmp(&m.draft,&original,sizeof original));
    unlink(path);
    rmdir(dir);
    puts("PASS: phase4 enhancements, bugfixes config, pagination, and retired language migration");
    return 0;
}
