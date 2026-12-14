#ifndef RGDS_BANANA_BACKLIGHT_H
#define RGDS_BANANA_BACKLIGHT_H
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* BananaOS 0.6.0 run-port calls one_panel_dark top before launching.
 * The marker is also consumed by bananad on wake. Release the one-panel
 * policy once, after both outputs have opened; never force brightness
 * or override the firmware's subsequent lid/suspend policy.
 * BananaOS 0.7.0 launches every port with "one_panel_dark top follow",
 * which appends the dark panel's DRM connector (DSI-1) on a second
 * line for bananad's panel_follow. The connector only identifies the
 * panel; it never selects the released backlight. */
static inline int rgds_banana_enable_panels(const char *marker,const char *classdir){
    const char prefix[]="/sys/class/backlight/";
    char line[256],connector[64],path[512];
    FILE *f=fopen(marker,"r");
    if(!f){
        if(errno==ENOENT)return 1;
        perror("[platform] open panel-off");
        return 0;
    }
    *connector=0;
    int ok=fgets(line,sizeof line,f)!=NULL;
    if(ok){
        size_t len=strlen(line);
        ok=len>0&&line[len-1]=='\n'&&!ferror(f);
        if(ok)line[len-1]=0;
    }
    if(ok){
        /* 0.6.0 writes the backlight path alone; 0.7.0 may append one
         * connector line. Both formats release the same backlight. */
        int c=fgetc(f);
        if(c!=EOF&&ungetc(c,f)==c){
            ok=fgets(connector,sizeof connector,f)!=NULL;
            if(ok){
                size_t len=strlen(connector);
                ok=len>1&&connector[len-1]=='\n';
                if(ok){
                    connector[len-1]=0;
                    ok=strspn(connector,
                        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")==strlen(connector);
                }
            }
        }
        if(ok)ok=fgetc(f)==EOF&&!ferror(f);
    }
    if(fclose(f)!=0)ok=0;
    if(!ok||strncmp(line,prefix,sizeof prefix-1)!=0)goto invalid;
    const char *name=line+sizeof prefix-1;
    if(!*name||!strcmp(name,".")||!strcmp(name,"..")||
       strspn(name,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")!=strlen(name))
        goto invalid;
    int n=snprintf(path,sizeof path,"%s/%s/bl_power",classdir,name);
    if(n<0||(size_t)n>=sizeof path)goto invalid;
    int fd=open(path,O_WRONLY);
    if(fd<0){perror("[platform] open backlight power");return 0;}
    if(unlink(marker)!=0){
        perror("[platform] release panel-off");
        close(fd);
        return 0;
    }
    /* A single sysfs write, not a framebuffer or DRM mode change. */
    ssize_t written=write(fd,"0\n",2);
    int closed=close(fd);
    if(written!=2||closed!=0){
        fprintf(stderr,"[platform] could not restore %s\n",path);
        return 0;
    }
    if(*connector)
        fprintf(stderr,"[platform] released single-panel policy: %s connector=%s\n",name,connector);
    else
        fprintf(stderr,"[platform] released single-panel policy: %s\n",name);
    return 1;
invalid:
    fprintf(stderr,"[platform] invalid BananaOS panel-off marker\n");
    return 0;
}
#endif
