#define _POSIX_C_SOURCE 200809L
#include "platform_evdev.h"
#include "platform_lifecycle.h"
#include "platform_controller.h"
#include "rgds_settings.h"
#include <assert.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <unistd.h>

int rgds_settings_get(enum RgdsOption option){(void)option;return 0;}
static void send_event(int fd,unsigned type,unsigned code,int value){
    struct input_event e={0};
    e.type=type;e.code=code;e.value=value;
    assert(write(fd,&e,sizeof e)==(ssize_t)sizeof e);
}
static void nonblocking_pipe(int fds[2]){
    assert(pipe(fds)==0);
    assert(fcntl(fds[0],F_SETFL,O_NONBLOCK)==0);
}
int main(void){
    struct RgdsController c={0};
    struct RgdsF2Device f={.fd=-1};
    struct RgdsLifecycle s={.lid_fd=-1,.boot_mono_valid=1,.boot_mono_delta_ns=1000};
    int fd[2];
    assert(!rgds_lifecycle_suspended(&s)&&!rgds_lifecycle_blocked(&s));
    assert(rgds_lifecycle_lid_event(&s,1)&&rgds_lifecycle_blocked(&s));
    assert(!rgds_lifecycle_lid_event(&s,1));
    assert(rgds_lifecycle_resume_event(&s,1000,1)&&!s.resumed);
    assert(rgds_lifecycle_lid_event(&s,0)&&!rgds_lifecycle_suspended(&s));
    assert(rgds_lifecycle_blocked(&s)&&rgds_lifecycle_take_resumed(&s));
    assert(!rgds_lifecycle_blocked(&s)&&!rgds_lifecycle_take_resumed(&s));
    assert(!rgds_lifecycle_resume_event(&s,500001000,0));
    assert(rgds_lifecycle_resume_event(&s,500001001,0));
    assert(rgds_lifecycle_take_resumed(&s));
    assert(!rgds_lifecycle_resume_event(&s,500001001,0));
    /* Zero is a legitimate sampled baseline, not an uninitialized one. */
    struct RgdsLifecycle zero={.lid_fd=-1,.boot_mono_valid=1};
    assert(!rgds_lifecycle_resume_event(&zero,500000000,0));
    assert(rgds_lifecycle_resume_event(&zero,500000001,0));
    assert(rgds_lifecycle_take_resumed(&zero));
    assert(!rgds_lifecycle_resume_event(&zero,500000001,0));
    struct RgdsLifecycle unknown={.lid_fd=-1};
    assert(!rgds_lifecycle_resume_event(&unknown,900000000,0));
    assert(unknown.boot_mono_valid&&unknown.boot_mono_delta_ns==900000000);
    assert(rgds_lifecycle_resume_event(&unknown,900000000,1));
    assert(rgds_lifecycle_take_resumed(&unknown));
    struct RgdsLifecycle near_max={.lid_fd=-1,.boot_mono_valid=1,.boot_mono_delta_ns=UINT64_MAX-100};
    assert(!rgds_lifecycle_resume_event(&near_max,UINT64_MAX,0));
    assert(!rgds_lifecycle_resume_event(&near_max,0,0));
    rgds_lifecycle_mark_resumed(&s);
    assert(rgds_lifecycle_take_resumed(&s));
    nonblocking_pipe(fd);s.lid_fd=fd[0];
    send_event(fd[1],EV_SW,SW_LID,1);
    send_event(fd[1],EV_SYN,SYN_DROPPED,0); /* ioctl failure preserves state */
    rgds_lifecycle_poll(&s);
    assert(rgds_lifecycle_suspended(&s));
    send_event(fd[1],EV_SW,SW_LID,0);
    rgds_lifecycle_poll(&s);
    assert(!rgds_lifecycle_suspended(&s)&&rgds_lifecycle_take_resumed(&s));
    close(fd[1]);rgds_lifecycle_poll(&s);assert(s.lid_fd==-1);
    rgds_lifecycle_close(&s);

    nonblocking_pipe(fd);f.fd=fd[0];f.available=1;
    send_event(fd[1],EV_KEY,BTN_Z,1);
    rgds_f2_poll(&f,&c,1,0);assert(f.down&&rgds_controller_hotkey_held(&c));
    rgds_physical_latch_bind(&c.latch,1,42);
    rgds_physical_latch_down(&c.latch,42,RGDS_PHYSICAL_START);
    rgds_f2_observe_chord(&f,&c,1);
    assert(rgds_controller_take_settings(&c)&&!c.latch.pending);
    rgds_f2_observe_chord(&f,&c,1);assert(!rgds_controller_take_settings(&c));
    send_event(fd[1],EV_KEY,BTN_Z,2);
    rgds_f2_poll(&f,&c,1,0);assert(f.down);
    send_event(fd[1],EV_KEY,BTN_Z,0);
    rgds_f2_poll(&f,&c,1,0);assert(!f.down&&!rgds_controller_hotkey_held(&c));
    close(fd[1]);rgds_f2_poll(&f,&c,1,0);
    assert(f.fd==-1&&!f.available&&!f.down);
    rgds_f2_close(&f);
    assert(rgds_evdev_touch_source(-1)==RGDS_TOUCH_SOURCE_UNKNOWN);
    assert(rgds_evdev_touch_source(INT64_MAX)==RGDS_TOUCH_SOURCE_UNKNOWN);
    puts("PASS: F2 evdev, lid transitions, clock resume and disconnect ownership");
    return 0;
}
