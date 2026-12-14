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
    /* BananaOS 0.7.0 run-port launches every port with
     * "one_panel_dark top follow": the dark panel's DRM connector
     * (DSI-1) follows on a second line for bananad's panel_follow.
     * The connector identifies the panel; the released backlight
     * still comes from the first line alone. */
    put(marker,"/sys/class/backlight/backlight-lower\nDSI-1\n");
    assert(rgds_banana_enable_panels(marker,root));
    check_power(power,'0');assert(access(marker,F_OK)!=0);
    put(power,"4\n");
    put(marker,"/sys/class/backlight/backlight-lower\nDSI-2\n");
    assert(rgds_banana_enable_panels(marker,root));
    check_power(power,'0');assert(access(marker,F_OK)!=0);
    put(power,"4\n");
    /* A second line must be one bounded connector token: empty,
     * unterminated, separator-bearing or trailing extra lines stay
     * invalid, exactly as 0.6.0 corruption cases do. */
    static const char *const bad[]={
        "/sys/class/backlight/backlight-lower\n\n",
        "/sys/class/backlight/backlight-lower\nDSI-1",
        "/sys/class/backlight/backlight-lower\nDSI 1\n",
        "/sys/class/backlight/backlight-lower\nDSI/1\n",
        "/sys/class/backlight/backlight-lower\nDSI-1\nDSI-2\n",
        "/sys/class/backlight/backlight-lower\nDSI-1\n\n",
        "/sys/class/backlight/backlight-lower\nHDMI-A-1 extra\n",
    };
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++){
        put(marker,bad[i]);
        assert(!rgds_banana_enable_panels(marker,root));
        check_power(power,'4');assert(access(marker,F_OK)==0);
    }
    {
        char overlong[512];
        assert(snprintf(overlong,sizeof overlong,
            "/sys/class/backlight/backlight-lower\n%063d\n",0)<(int)sizeof overlong);
        put(marker,overlong);
        assert(!rgds_banana_enable_panels(marker,root));
        check_power(power,'4');assert(access(marker,F_OK)==0);
    }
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
    puts("PASS: BananaOS launcher backlight marker, follow connector, restore, invalid and missing paths");
    return 0;
}
