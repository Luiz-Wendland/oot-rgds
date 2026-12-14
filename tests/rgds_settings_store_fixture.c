#define _POSIX_C_SOURCE 200809L
#include "rgds_settings_internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
int main(void){
    char dir[]="/tmp/rgds-settings-store-XXXXXX",path[512];
    assert(mkdtemp(dir));
    snprintf(path,sizeof path,"%s/options.txt",dir);
    struct RgdsSettings candidate,out,live_before,live_after;
    rgds_settings_defaults(&candidate);
    assert(rgds_settings_load(path));
    rgds_settings_defaults(&live_before);
    assert(rgds_settings_get(RGDS_VOL_MASTER)==100);
    candidate.value[RGDS_VOL_MASTER]=37;
    assert(rgds_settings_store_save(path,&candidate));
    memset(&out,0,sizeof out);
    assert(rgds_settings_store_load(path,&out));
    assert(out.value[RGDS_VOL_MASTER]==37);
    assert(rgds_settings_get(RGDS_VOL_MASTER)==100);
    assert(!memcmp(&out,&candidate,sizeof out));
    live_after=out;
    assert(!rgds_settings_store_load(NULL,&out));
    assert(!memcmp(&out,&live_after,sizeof out));
    assert(!rgds_settings_store_load(path,NULL));
    rgds_settings_test_fault(RGDS_SETTINGS_FAIL_RENAME);
    candidate.value[RGDS_VOL_MASTER]=81;
    assert(!rgds_settings_store_save(path,&candidate));
    rgds_settings_test_fault(RGDS_SETTINGS_FAIL_NONE);
    assert(rgds_settings_store_load(path,&out)&&out.value[RGDS_VOL_MASTER]==37);
    assert(rgds_settings_get(RGDS_VOL_MASTER)==live_before.value[RGDS_VOL_MASTER]);
    assert(unlink(path)==0);
    assert(rgds_settings_store_load(path,&out)&&out.value[RGDS_VOL_MASTER]==100);
    assert(rmdir(dir)==0);
    puts("PASS: settings store explicit snapshots, isolation and atomic rename failure");
    return 0;
}
