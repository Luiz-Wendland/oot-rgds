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
 * or override the firmware's subsequent lid/suspend policy. */
static inline int rgds_banana_enable_panels(const char *marker,const char *classdir){
    const char prefix[]="/sys/class/backlight/";
    char line[256],path[512];
    FILE *f=fopen(marker,"r");
    if(!f){
        if(errno==ENOENT)return 1;
        perror("[platform] open panel-off");
        return 0;
    }
    int ok=fgets(line,sizeof line,f)!=NULL;
    if(ok){
        size_t len=strlen(line);
        ok=len>0&&line[len-1]=='\n'&&fgetc(f)==EOF&&!ferror(f);
        if(ok)line[len-1]=0;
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
    fprintf(stderr,"[platform] released single-panel policy: %s\n",name);
    return 1;
invalid:
    fprintf(stderr,"[platform] invalid BananaOS panel-off marker\n");
    return 0;
}
#endif
