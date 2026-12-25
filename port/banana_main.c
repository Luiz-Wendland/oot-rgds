#define _XOPEN_SOURCE 700
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include <PR/gbi.h>
#include "gfx_pc.h"
#include "banana_platform.h"
#include "gfx_rgds_gles.h"
#include "native_lowmem.h"
#include "native_diag.h"
#include "native_external_load.h"
#include "rgds_settings.h"
#include "p3_diag.h"
#include "p3_profile.h"

extern void PortDma_Init(const char*),Locale_Init(void),Main(void*),Graph_ThreadEntry(void*);
extern void Audio_ResetSfx(void),Audio_PortInitTables(void),Audio_Init(void),Audio_InitSound(void);
extern void PortOverlayStatics_Init(void);
#include "native_sram.h"
extern unsigned char gViConfigModeType;
extern unsigned char gAudioHeap[];
extern int PortRgds_ExitStatus(void);
extern int PortRgds_AddDesktopCapture(unsigned tick);
extern const char gRgdsBuildIdentity[];
static int port_debug_trace(void){
    static int checked,enabled;
    if(!checked){
        const char *trace=getenv("RGDS_INPUT_TRACE");
        enabled=trace&&!strcmp(trace,"1");
        checked=1;
    }
    return enabled;
}
void PortDbg(const char *s){if(port_debug_trace())fprintf(stderr,"[game] %s\n",s);}
void PortDbgX(const char *s,unsigned v){
    /* Keep an unexpected graph-init target visible even in normal runs. */
    if(port_debug_trace()||(s&&!strcmp(s,"graph: unknown next init")))
        fprintf(stderr,"[game] %s %08x\n",s?s:"(null)",v);
}

static int panel_probe(void){
    rgds_diag_stage(DIAG_PROBE);
    if(!rgds_platform_open(0))return 1;
    fprintf(stderr,"[panel-probe] upper red/green blue/yellow; lower cyan/magenta orange/violet; touch corners\n");
    struct timespec begin,now,delay={0,50000000};
    if(clock_gettime(CLOCK_MONOTONIC,&begin)){rgds_platform_close();return 1;}
    int ok=1;
    do {
        if(!rgds_platform_probe_frame()){ok=!rgds_platform_failed();break;}
        nanosleep(&delay,NULL);
        if(clock_gettime(CLOCK_MONOTONIC,&now)){ok=0;break;}
    }while(now.tv_sec-begin.tv_sec<15);
    fprintf(stderr,"[panel-probe] swap requests=%llu status=%d\n",(unsigned long long)rgds_platform_swap_requests(),ok?0:1);
    rgds_platform_close();return ok?0:1;
}
int main(int argc,char **argv){
    setvbuf(stderr,NULL,_IONBF,0);
    if(!rgds_diag_install()){fprintf(stderr,"[boot] cannot install crash diagnostics\n");return 1;}
    rgds_diag_stage(DIAG_BOOT);
    fprintf(stderr,"[native-build] %s\n",gRgdsBuildIdentity);
    if(argc==2&&!strcmp(argv[1],"--panel-probe")&&!PortRgds_ExternalBootRequired())return panel_probe();
    /* Explicit desktop development mode uses the real native game and
     * renderer, without physical panel controls. Default admission is unchanged. */
    int arg=1,desktop=0;
    if(arg<argc&&!strcmp(argv[arg],"--desktop")){
        desktop=1;arg++;
        while(arg<argc&&!strcmp(argv[arg],"--capture-tick")){
            if(arg+1>=argc)return 2;
            char *end=NULL;
            const char *value=argv[arg+1];
            errno=0;
            unsigned long n=strtoul(value,&end,10);
            if(*value<'0'||*value>'9'||errno||!end||*end||!n||n>UINT_MAX){
                fprintf(stderr,"[desktop] invalid capture tick\n");return 2;
            }
            if(!PortRgds_AddDesktopCapture((unsigned)n)){
                fprintf(stderr,"[desktop] capture ticks must be strictly increasing (max 64)\n");return 2;
            }
            arg+=2;
        }
    }
    if(argc-arg!=4||strcmp(argv[arg],"--rom")||strcmp(argv[arg+2],"--data-dir")){
        fprintf(stderr,"usage: %s [--desktop [--capture-tick N]...] --rom /absolute/baserom-decompressed.z64 --data-dir /new/oot-rgds-native\n",argv[0]);return 2;
    }
    char *rom=realpath(argv[arg+1],NULL),*dir=realpath(argv[arg+3],NULL);
    if(!rom||!dir){fprintf(stderr,"[boot] ROM and existing private data directory required\n");free(rom);free(dir);return 2;}
    const char *leaf=strrchr(dir,'/');
    struct stat st;
    if(!leaf||strcmp(leaf+1,"oot-rgds-native")||stat(dir,&st)||!S_ISDIR(st.st_mode)||chdir(dir)){
        fprintf(stderr,"[boot] refuse non-isolated data directory\n");free(rom);free(dir);return 2;
    }
    free(dir);
    FILE *f=fopen(rom,"rb");unsigned char head[64];
    if(!f||fread(head,1,sizeof head,f)!=sizeof head||memcmp(head,"\x80\x37\x12\x40",4)||head[0x3e]!='E'||head[0x3f]!=0){
        fprintf(stderr,"[boot] require verified USA 1.0 decompressed ROM\n");if(f)fclose(f);free(rom);return 2;
    }
    fclose(f);
    if (!PortRgds_ExternalBoot()) { free(rom); return 2; }
    if((uintptr_t)gAudioHeap<0x10000000u||(uintptr_t)gAudioHeap>=0x80000000u){
        fprintf(stderr,"[boot] static audio heap is outside native 32-bit command address window\n");free(rom);return 2;
    }
    if (!PortRgds_LowInit()) { fprintf(stderr,"[boot] cannot reserve low native game arena\n"); free(rom); return 2; }
    umask(077);
    /* Only the two independently implemented donor hooks are registered.
     * Renderer, panel and telemetry consumers belong to separate agents. */
    rgds_settings_capabilities(RGDS_CAP(RGDS_FAST_TEXT)|RGDS_CAP(RGDS_SKIP_CS)|RGDS_CAP(RGDS_FPS)|RGDS_CAP(RGDS_FILTER_MODE)|RGDS_CAP(RGDS_FILTER_INTENSITY));
    const char *options_path=rgds_settings_default_path();
    if(!rgds_settings_load(options_path)){fprintf(stderr,"[settings] cannot read %s; using defaults\n",options_path);}
    if(getenv("RGDS_P3_PROFILE")||getenv("RGDS_P3_NATIVE_DEFAULT")){
        struct RgdsP3Resolved resolved;
        rgds_p3_profile_resolve_env(&resolved);
        char line[768];
        if(rgds_p3_profile_format(&resolved,line,sizeof line))fprintf(stderr,"%s\n",line);
    }
    fprintf(stderr,"[settings] options=%s data_dir=oot-rgds-native capabilities=%016llx fast_text=%d skip_cutscenes=%d deadzone=%d sensitivity=%d\n",
            options_path,(unsigned long long)rgds_settings_available(),PortRgds_FastTextEnabled(),PortRgds_SkipCutsceneEnabled(),
            rgds_settings_get(RGDS_DEADZONE),rgds_settings_get(RGDS_SENSITIVITY));
    if(desktop){
        fprintf(stderr,"[desktop] development SDL/GLES mode; not a physical BananaOS validation\n");
    }
    int diag_active=rgds_p3_diag_start(NULL,gRgdsBuildIdentity,NULL);
    if(!rgds_platform_install_shutdown()||!rgds_platform_open(desktop)){
        const char *kms_req=getenv("RGDS_DISPLAY_KMS");
        int rc=(kms_req&&!strcmp(kms_req,"1"))?77:1;
        if(diag_active){rgds_p3_diag_error("platform open failed");rgds_p3_diag_stop(rc);}
        free(rom);return rc;
    }
    if(diag_active){
        const char *actual_backend=NULL,*actual_reason=NULL;
        int win_w=0,win_h=0;
        rgds_platform_display_info(&actual_backend,&actual_reason,&win_w,&win_h);
        const char *requested=getenv("RGDS_P3_BACKEND");
        if(!requested){
            const char *kms=getenv("RGDS_DISPLAY_KMS");
            requested=(kms&&!strcmp(kms,"1"))?"kms":desktop?"sdl-desktop":"sdl-handheld";
        }
        const char *effective=actual_backend?actual_backend:"unavailable";
        const char *fallback=(!strcmp(effective,"sdl")&&!strcmp(requested,"kms"))?
            (actual_reason&&*actual_reason?actual_reason:"kms fallback to sdl"):NULL;
        rgds_p3_diag_set_backend(requested,effective,fallback);
        struct RgdsDisplayGeometry geometry=rgds_platform_display_geometry();
        rgds_p3_diag_set_platform(desktop,rgds_gles_renderer(),
                                  win_w,win_h,geometry.width,geometry.height,
                                  geometry.panel_width,geometry.panel_height,
                                  geometry.stacked_4_3);
    }
    fprintf(stderr,"[settings] runtime capabilities=%02x overlay=%d\n",rgds_settings_available(),rgds_settings_get(RGDS_OVERLAY));
    gfx_init(&gfx_rgds_window_api,&gfx_rgds_gles_api);
    Port3ds_AudioInit();
    if(!Port3ds_AudioReady()){
        if(diag_active){rgds_p3_diag_error("audio init failed");rgds_p3_diag_stop(1);}
        rgds_platform_close();free(rom);return 1;
    }
    PortOverlayStatics_Init();
    PortDma_Init(rom);free(rom);
    Locale_Init();gViConfigModeType=0;
    rgds_diag_stage(DIAG_MAIN);fprintf(stderr,"[boot] Main enter\n");Main(NULL);
    rgds_diag_stage(DIAG_AUDIO_INIT);fprintf(stderr,"[boot] audio init enter\n");
    Audio_ResetSfx();Audio_PortInitTables();Audio_Init();Audio_InitSound();
    rgds_diag_stage(DIAG_GRAPH);fprintf(stderr,"[boot] graph enter\n");Graph_ThreadEntry(NULL);
    rgds_diag_stage(DIAG_SHUTDOWN);fprintf(stderr,"[boot] graph returned status=%d platform_quit=%d\n",PortRgds_ExitStatus(),rgds_platform_should_quit());
    int save_ok=PortSram_FlushVerified();
    rgds_platform_close();
    PortRgds_LowShutdown();
    int status=PortRgds_ExitStatus();if(!save_ok&&status==0)status=1;fprintf(stderr,"[boot] process exit status=%d\n",status);
    if(diag_active)rgds_p3_diag_stop(status);
    return status;
}
