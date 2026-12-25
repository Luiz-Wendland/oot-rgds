#define _POSIX_C_SOURCE 200809L
#include "platform_evdev.h"
#include "platform_lifecycle.h"
#include "platform_controller.h"
#include "rgds_settings.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

int rgds_settings_get(enum RgdsOption option){(void)option;return 0;}
static int mock_f2_down,mock_key_queries,mock_key_query_fail;
int ioctl(int fd,unsigned long request,...){
    (void)fd;
    enum { KEY_WORDS=(KEY_MAX+sizeof(unsigned long)*8)/(sizeof(unsigned long)*8) };
    if(request==EVIOCGKEY(sizeof(unsigned long)*KEY_WORDS)){
        va_list args;va_start(args,request);
        unsigned long *state=va_arg(args,unsigned long *);
        va_end(args);
        mock_key_queries++;
        if(mock_key_query_fail){errno=EIO;return -1;}
        memset(state,0,sizeof(unsigned long)*KEY_WORDS);
        if(mock_f2_down)
            state[BTN_Z/(sizeof(unsigned long)*8)]|=1ul<<(BTN_Z%(sizeof(unsigned long)*8));
        return 0;
    }
    errno=ENOTTY;return -1;
}
static void send_event(int fd,unsigned type,unsigned code,int value){
    struct input_event e={0};
    e.type=type;e.code=code;e.value=value;
    assert(write(fd,&e,sizeof e)==(ssize_t)sizeof e);
}
static void nonblocking_pipe(int fds[2]){
    assert(pipe(fds)==0);
    assert(fcntl(fds[0],F_SETFL,O_NONBLOCK)==0);
}
static void prior_sigcont(int sig){(void)sig;}
static void replacement_sigcont(int sig){(void)sig;}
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
    /* Lifecycle restores the disposition it displaced, but not a newer
     * handler installed by another process owner while it was active. */
    struct sigaction original,prior={0},replacement={0},current;
    assert(sigaction(SIGCONT,NULL,&original)==0);
    prior.sa_handler=prior_sigcont;sigemptyset(&prior.sa_mask);
    assert(sigaction(SIGCONT,&prior,NULL)==0);
    struct RgdsLifecycle signal_owner={.lid_fd=-1};
    rgds_lifecycle_init(&signal_owner);
    assert(signal_owner.sigcont_installed);
    rgds_lifecycle_close(&signal_owner);
    assert(sigaction(SIGCONT,NULL,&current)==0&&current.sa_handler==prior_sigcont);
    rgds_lifecycle_init(&signal_owner);
    replacement.sa_handler=replacement_sigcont;sigemptyset(&replacement.sa_mask);
    assert(sigaction(SIGCONT,&replacement,NULL)==0);
    rgds_lifecycle_close(&signal_owner);
    assert(sigaction(SIGCONT,NULL,&current)==0&&current.sa_handler==replacement_sigcont);
    assert(sigaction(SIGCONT,&original,NULL)==0);

    /* Zero-init is the public construction contract; repeated close and
     * re-init must not close stdin or retain a stale SIGCONT observation. */
    struct RgdsLifecycle cycle={0};
    rgds_lifecycle_init(&cycle);
    assert(cycle.lid_fd==-1&&cycle.sigcont_installed);
    rgds_lifecycle_close(&cycle);
    rgds_lifecycle_close(&cycle);
    rgds_lifecycle_init(&cycle);
    assert(cycle.lid_fd==-1&&cycle.sigcont_installed);
    assert(kill(getpid(),SIGCONT)==0);
    rgds_lifecycle_check_resume(&cycle);
    assert(rgds_lifecycle_take_resumed(&cycle));
    rgds_lifecycle_check_resume(&cycle);
    assert(!rgds_lifecycle_take_resumed(&cycle));
    rgds_lifecycle_close(&cycle);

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
    /* Lost-event recovery must not replay settings for a chord already seen. */
    f.down=1;f.chord_seen=1;
    rgds_controller_f2_event(&c,1,0);
    rgds_f2_resync(&f,&c,1,1,1);
    assert(!rgds_controller_take_settings(&c)&&f.chord_seen);
    /* But a chord that becomes true across the lost-event gap is still seen. */
    f.down=0;f.chord_seen=0;
    rgds_f2_resync(&f,&c,1,1,1);
    assert(rgds_controller_take_settings(&c)&&f.chord_seen);
    /* Releasing F2 does not leak a held Start; Start release clears the gate. */
    rgds_f2_resync(&f,&c,0,1,1);
    assert(!rgds_controller_hotkey_held(&c)&&
           rgds_hotkeys_blocks(&c.hotkeys,SDL_CONTROLLER_BUTTON_START));
    rgds_f2_resync(&f,&c,0,0,1);
    assert(!rgds_hotkeys_blocks(&c.hotkeys,SDL_CONTROLLER_BUTTON_START));
    /* SYN_DROPPED spans reads: discard every event through SYN_REPORT,
     * then trust the queried kernel state rather than stale queued keys. */
    int queries=mock_key_queries;
    send_event(fd[1],EV_SYN,SYN_DROPPED,0);
    rgds_f2_poll(&f,&c,1,0);
    assert(f.sync_dropping&&!f.down&&mock_key_queries==queries);
    send_event(fd[1],EV_KEY,BTN_Z,0); /* stale release, must be ignored */
    rgds_f2_poll(&f,&c,1,0);
    assert(f.sync_dropping&&!f.down&&mock_key_queries==queries);
    mock_key_query_fail=1;
    send_event(fd[1],EV_SYN,SYN_REPORT,0);
    rgds_f2_poll(&f,&c,1,0);
    assert(f.sync_dropping&&!f.down&&mock_key_queries==queries+1);
    mock_key_query_fail=0;mock_f2_down=1;
    send_event(fd[1],EV_KEY,BTN_Z,0); /* stale release before sync boundary */
    send_event(fd[1],EV_SYN,SYN_REPORT,0);
    rgds_f2_poll(&f,&c,1,0);
    assert(!f.sync_dropping&&f.down&&rgds_controller_hotkey_held(&c));
    assert(mock_key_queries==queries+2);
    send_event(fd[1],EV_KEY,BTN_Z,0);
    rgds_f2_poll(&f,&c,1,0);
    assert(!f.down&&!rgds_controller_hotkey_held(&c));
    mock_f2_down=0;
    send_event(fd[1],EV_SYN,SYN_DROPPED,0);
    rgds_f2_poll(&f,&c,1,0);
    assert(f.sync_dropping);
    close(fd[1]);rgds_f2_poll(&f,&c,1,0);
    assert(f.fd==-1&&!f.available&&!f.down&&!f.sync_dropping);
    rgds_f2_close(&f);
    assert(rgds_evdev_touch_source(-1)==RGDS_TOUCH_SOURCE_UNKNOWN);
    assert(rgds_evdev_touch_source(INT64_MAX)==RGDS_TOUCH_SOURCE_UNKNOWN);
    puts("PASS: F2 evdev, lid transitions, clock resume and disconnect ownership");
    return 0;
}
