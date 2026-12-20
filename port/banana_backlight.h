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
 * BananaOS after v0.7.0 (dae0cb4a) uses "one_panel_dark top follow",
 * which appends the dark panel's DRM connector (DSI-1) on a second
 * line for bananad's panel_follow. The connector only identifies the
 * panel; it never selects the released backlight. */
static inline int rgds_banana_enable_panels(const char *marker,const char *classdir){
    const char prefix[]="/sys/class/backlight/";
    char line[256],path[512];
    FILE *f=fopen(marker,"r");
    if(!f){
        if(errno==ENOENT)return 1;
        perror("[platform] open panel-off");
        return 0;
    }
    /* One byte beyond the common 255-byte limit detects oversize input.
     * Reject embedded NULs before using C string operations. Keep the
     * preparation UI parser and these exact limits in sync. */
    size_t len=fread(line,1,sizeof line,f);
    int ok=!ferror(f)&&feof(f)&&len>0&&len<sizeof line;
    if(fclose(f)!=0)ok=0;
    if(!ok||memchr(line,0,len))goto invalid;
    line[len]=0;
    char *end=strchr(line,'\n');
    if(!end)goto invalid;
    *end++=0;
    const char *connector=end;
    if(*end){
        char *last=strchr(end,'\n');
        if(!last||last[1]||last==end||(size_t)(last-end)>62)goto invalid;
        *last=0;
        if(strspn(end,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")!=strlen(end))
            goto invalid;
    }
    if(strncmp(line,prefix,sizeof prefix-1)!=0)goto invalid;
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
