#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "rgds_kaleido_policy.h"

static void test_anim_session(void) {
    RgdsKaleidoAnimSession s;

    rgds_kaleido_anim_session_init(&s);
    assert(rgds_kaleido_anim_session_begin(&s, 8, 0) == 8);
    assert(s.saved_duration == 0);
    assert(rgds_kaleido_anim_session_end(&s, 8) == 8);

    rgds_kaleido_anim_session_init(&s);
    assert(rgds_kaleido_anim_session_begin(&s, 8, 1) == 4);
    assert(s.saved_duration == 8);
    assert(rgds_kaleido_anim_session_end(&s, 4) == 8);
    assert(s.saved_duration == 0);
    assert(rgds_kaleido_anim_session_end(&s, 8) == 8);

    rgds_kaleido_anim_session_init(&s);
    assert(rgds_kaleido_anim_session_begin(&s, 0, 1) == 0);
    assert(s.saved_duration == 0);
    assert(rgds_kaleido_anim_session_end(&s, 0) == 0);

    rgds_kaleido_anim_session_init(&s);
    assert(rgds_kaleido_anim_session_begin(&s, 1, 1) == 4);
    assert(rgds_kaleido_anim_session_end(&s, 4) == 1);

    rgds_kaleido_anim_session_init(&s);
    assert(rgds_kaleido_anim_session_begin(&s, 20, 0) == 20);
    assert(rgds_kaleido_anim_session_end(&s, 20) == 20);
}

static void test_save_delay(void) {
    assert(rgds_kaleido_save_delay_value(0) == 90);
    assert(rgds_kaleido_save_delay_value(1) == 3);
}

static void test_lr_color(void) {
    RgdsKaleidoRgba c;

    c = rgds_kaleido_lr_default_color(0, 0);
    assert(c.r == 90 && c.g == 100 && c.b == 130 && c.a == 255);
    c = rgds_kaleido_lr_default_color(0, 1);
    assert(c.r == 180 && c.g == 210 && c.b == 255 && c.a == 220);
    c = rgds_kaleido_lr_default_color(1, 0);
    assert(c.r == 180 && c.g == 210 && c.b == 255 && c.a == 220);
    c = rgds_kaleido_lr_default_color(1, 1);
    assert(c.r == 180 && c.g == 210 && c.b == 255 && c.a == 220);
}

int main(void) {
    test_anim_session();
    test_save_delay();
    test_lr_color();
    puts("PASS: kaleido policy pause session, save delay and L/R default colors");
    return 0;
}
