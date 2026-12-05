#define _POSIX_C_SOURCE 200809L
#include "banana_backlight.h"
#include <assert.h>
#include <stdlib.h>
#include <sys/stat.h>

static void put(const char *p,const char *s){
    FILE *f=fopen(p,"w");assert(f);
    assert(fputs(s,f)>=0);assert(fclose(f)==0);
}
static void check_power(const char *p,int expected){
    FILE *f=fopen(p,"r");assert(f);
    assert(fgetc(f)==expected);assert(fclose(f)==0);
}
int main(void){
    char root[]="/tmp/rgds-backlight-XXXXXX";
    assert(mkdtemp(root));
    char marker[256],dev[256],power[256];
    assert(snprintf(marker,sizeof marker,"%s/panel-off",root)>0);
    assert(snprintf(dev,sizeof dev,"%s/backlight-lower",root)>0);
    assert(snprintf(power,sizeof power,"%s/backlight-lower/bl_power",root)>0);
    assert(mkdir(dev,0700)==0);
    put(power,"4\n");
    assert(rgds_banana_enable_panels(marker,root));
    check_power(power,'4');
    put(marker,"/sys/class/backlight/../elsewhere\n");
    assert(!rgds_banana_enable_panels(marker,root));
    check_power(power,'4');assert(access(marker,F_OK)==0);
    put(marker,"/sys/class/backlight/backlight-lower\nextra\n");
    assert(!rgds_banana_enable_panels(marker,root));
    check_power(power,'4');assert(access(marker,F_OK)==0);
    put(marker,"/sys/class/backlight/missing\n");
    assert(!rgds_banana_enable_panels(marker,root));
    assert(access(marker,F_OK)==0);
    put(marker,"/sys/class/backlight/backlight-lower\n");
    assert(rgds_banana_enable_panels(marker,root));
    check_power(power,'0');
    assert(access(marker,F_OK)!=0&&errno==ENOENT);
    assert(rgds_banana_enable_panels(marker,root));
    check_power(power,'0');
    assert(unlink(power)==0);assert(rmdir(dev)==0);assert(rmdir(root)==0);
    puts("PASS: BananaOS launcher backlight marker, restore, invalid and missing paths");
    return 0;
}
