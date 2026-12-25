#define _POSIX_C_SOURCE 200809L
#include "platform_identity.h"
#include <stdlib.h>
#include "banana_physical_input.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

struct Fake {
    const char *values[5];
    unsigned reads;
};
static int fake_read(void *context, const char *path, char *value, size_t capacity)
{
    static const char *const paths[] = {
        "/etc/banana/board", "/proc/device-tree/model",
        "/sys/firmware/devicetree/base/model", "/proc/cmdline",
        "/etc/banana/version"
    };
    struct Fake *f = context;
    for (unsigned i = 0; i < sizeof paths / sizeof paths[0]; ++i) {
        if (strcmp(paths[i], path)) continue;
        f->reads |= 1u << i;
        if (!f->values[i]) return 0;
        size_t n = strlen(f->values[i]);
        assert(n < capacity);
        memcpy(value, f->values[i], n + 1);
        return n != 0;
    }
    assert(!"unexpected identity path");
    return 0;
}
int main(void)
{
    struct Fake f = { .values = { "rgds", "Anbernic RG DS Plus", NULL,
                                  "banana.board=rgds-plus", "0.6.0.1" } };
    assert(!setenv("BANANA_BOARD","rgds-plus",1));
    assert(rgds_platform_identity_detect()==RGDS_BOARD_PLUS);
    assert(!setenv("BANANA_BOARD","rgds",1));
    assert(rgds_platform_identity_detect()==RGDS_BOARD_ORIGINAL);
    assert(!unsetenv("BANANA_BOARD"));
    assert(rgds_identity_detect(fake_read, &f) == RGDS_BOARD_ORIGINAL);
    assert(f.reads == 1u);
    f.values[0] = "unknown"; f.reads = 0;
    assert(rgds_identity_detect(fake_read, &f) == RGDS_BOARD_PLUS);
    assert(f.reads == 3u);
    f.values[1] = NULL; f.values[2] = "Anbernic RG DS"; f.reads = 0;
    assert(rgds_identity_detect(fake_read, &f) == RGDS_BOARD_ORIGINAL);
    assert(f.reads == 7u);
    f.values[2] = NULL; f.reads = 0;
    assert(rgds_identity_detect(fake_read, &f) == RGDS_BOARD_PLUS);
    assert(f.reads == 15u);
    f.values[3] = "banana.board=unrelated";
    assert(rgds_identity_detect(fake_read, &f) == RGDS_BOARD_UNKNOWN);
    assert(rgds_identity_detect(NULL, NULL) == RGDS_BOARD_UNKNOWN);
    assert(rgds_identity_firmware_ok(fake_read, &f, RGDS_BOARD_PLUS));
    assert(!rgds_identity_firmware_ok(fake_read, &f, RGDS_BOARD_UNKNOWN));
    f.values[4] = "0.6.0";
    assert(rgds_identity_firmware_ok(fake_read, &f, RGDS_BOARD_ORIGINAL));
    static const char *const recognized[]={"0.7.0","0.7.1","0.7.0.1","0.8.0","0.8.2-rc2"};
    for(unsigned i=0;i<sizeof recognized/sizeof *recognized;i++){
        f.values[4]=recognized[i];
        assert(rgds_identity_firmware_ok(fake_read,&f,RGDS_BOARD_ORIGINAL));
        assert(!rgds_identity_firmware_ok(fake_read,&f,RGDS_BOARD_UNKNOWN));
    }
    static const char *const unknown[]={"0.7.","0.7.0garbage","0.7.0.","0.6.0.x","0.9.0","1.0.0"};
    for(unsigned i=0;i<sizeof unknown/sizeof *unknown;i++){
        f.values[4]=unknown[i];
        assert(!rgds_identity_firmware_ok(fake_read,&f,RGDS_BOARD_PLUS));
    }
    f.values[4] = NULL;
    assert(!rgds_identity_firmware_ok(fake_read, &f, RGDS_BOARD_PLUS));
    puts("PASS: platform identity precedence and firmware policy");
    return 0;
}
