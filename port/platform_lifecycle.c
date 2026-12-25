#define _POSIX_C_SOURCE 200809L
#include "platform_lifecycle.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <linux/input.h>

/* SIGCONT is process-wide; its handler never touches instance state. */
static volatile sig_atomic_t sigcont_seen;
/* Zero is a valid delta on a freshly booted system. Clock failure is
 * distinct from a zero baseline; SIGCONT remains an independent signal. */
static int sample_clock_delta(uint64_t *delta){
#ifdef CLOCK_BOOTTIME
    struct timespec bt,mt;
    if(clock_gettime(CLOCK_BOOTTIME,&bt)||clock_gettime(CLOCK_MONOTONIC,&mt))return 0;
    uint64_t b=(uint64_t)bt.tv_sec*1000000000u+(uint64_t)bt.tv_nsec;
    uint64_t m=(uint64_t)mt.tv_sec*1000000000u+(uint64_t)mt.tv_nsec;
    *delta=b>=m?b-m:0;
    return 1;
#else
    (void)delta;
    return 0;
#endif
}
static void on_sigcont(int sig){(void)sig;sigcont_seen=1;}

void rgds_lifecycle_init(struct RgdsLifecycle *s){
    s->lid_fd=-1;
    s->lid_closed=s->suspended=s->resumed=0;
    sigcont_seen=0;
    if(!s->sigcont_installed){
        struct sigaction sa={0};
        sa.sa_handler=on_sigcont;
        sa.sa_flags=SA_RESTART;
        sigemptyset(&sa.sa_mask);
        if(!sigaction(SIGCONT,&sa,&s->previous_sigcont))s->sigcont_installed=1;
    }
    rgds_lifecycle_rebase(s);
}
void rgds_lifecycle_close(struct RgdsLifecycle *s){
    if(s->lid_fd>=0)close(s->lid_fd);
    s->lid_fd=-1;s->lid_closed=s->suspended=s->resumed=0;
    s->boot_mono_valid=0;s->boot_mono_delta_ns=0;
    if(s->sigcont_installed){
        struct sigaction current;
        int released=0;
        /* Do not overwrite a handler installed by another owner after us. */
        if(!sigaction(SIGCONT,NULL,&current)){
            if((current.sa_flags&SA_SIGINFO)||current.sa_handler!=on_sigcont)
                released=1;
            else if(!sigaction(SIGCONT,&s->previous_sigcont,NULL))
                released=1;
        }
        if(released)s->sigcont_installed=0;
    }
}
void rgds_lifecycle_rebase(struct RgdsLifecycle *s){
    s->boot_mono_valid=sample_clock_delta(&s->boot_mono_delta_ns);
    if(!s->boot_mono_valid)s->boot_mono_delta_ns=0;
}
int rgds_lifecycle_suspended(const struct RgdsLifecycle *s){return s->lid_closed||s->suspended;}
int rgds_lifecycle_blocked(const struct RgdsLifecycle *s){return rgds_lifecycle_suspended(s)||s->resumed;}
int rgds_lifecycle_take_resumed(struct RgdsLifecycle *s){int r=s->resumed;s->resumed=0;return r;}
void rgds_lifecycle_mark_resumed(struct RgdsLifecycle *s){s->resumed=1;}
int rgds_lifecycle_lid_event(struct RgdsLifecycle *s,int closed){
    closed=!!closed;
    if(closed==s->lid_closed)return 0;
    s->lid_closed=closed;
    if(closed)s->suspended=1;
    else{s->suspended=0;s->resumed=1;}
    return 1;
}
static int clock_jumped(const struct RgdsLifecycle *s,uint64_t delta){
    return s->boot_mono_valid&&delta>s->boot_mono_delta_ns&&
        delta-s->boot_mono_delta_ns>500000000ULL;
}
static int mark_system_resume(struct RgdsLifecycle *s,int jumped){
    if(!s->lid_closed){
        s->suspended=0;s->resumed=1;
        fprintf(stderr,"[platform] system resume detected (jumped=%d)\n",jumped);
    }
    return 1;
}
int rgds_lifecycle_resume_event(struct RgdsLifecycle *s,uint64_t delta,int signal_seen){
    int jumped=clock_jumped(s,delta);
    if(!s->boot_mono_valid||signal_seen||jumped){
        s->boot_mono_delta_ns=delta;s->boot_mono_valid=1;
    }
    if(!signal_seen&&!jumped)return 0;
    return mark_system_resume(s,jumped);
}
void rgds_lifecycle_check_resume(struct RgdsLifecycle *s){
    uint64_t delta;
    int seen=sigcont_seen;
    if(seen)sigcont_seen=0;
    if(sample_clock_delta(&delta))
        (void)rgds_lifecycle_resume_event(s,delta,seen);
    else if(seen)
        (void)mark_system_resume(s,0);
}
void rgds_lifecycle_scan(struct RgdsLifecycle *s,int handheld){
    if(!handheld||s->lid_fd>=0)return;
    DIR *d=opendir("/dev/input");if(!d)return;struct dirent *de;
    while((de=readdir(d))){if(strncmp(de->d_name,"event",5))continue;
        char path[512];snprintf(path,sizeof path,"/dev/input/%s",de->d_name);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
        unsigned long sws[(SW_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
        if(ioctl(fd,EVIOCGBIT(EV_SW,sizeof sws),sws)<0||
           !((sws[SW_LID/(sizeof(long)*8)]>>(SW_LID%(sizeof(long)*8)))&1)){close(fd);continue;}
        s->lid_fd=fd;
        unsigned long state[(SW_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
        if(ioctl(fd,EVIOCGSW(sizeof state),state)>=0)
            s->lid_closed=!!((state[SW_LID/(sizeof(long)*8)]>>(SW_LID%(sizeof(long)*8)))&1);
        s->suspended=s->lid_closed;
        fprintf(stderr,"[platform] lid switch detected on %s (closed=%d)\n",path,s->lid_closed);
        break;
    }closedir(d);
}
void rgds_lifecycle_poll(struct RgdsLifecycle *s){
    if(s->lid_fd<0)return;
    struct input_event e;ssize_t n;
    while((n=read(s->lid_fd,&e,sizeof e))==(ssize_t)sizeof e){
        if(e.type==EV_SW&&e.code==SW_LID){
            int closed=e.value!=0;
            if(rgds_lifecycle_lid_event(s,closed)){
                if(closed)fprintf(stderr,"[platform] lid closed; suspending\n");
                else fprintf(stderr,"[platform] lid opened; resuming\n");
            }
        }else if(e.type==EV_SYN&&e.code==SYN_DROPPED){
            unsigned long state[(SW_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
            if(ioctl(s->lid_fd,EVIOCGSW(sizeof state),state)>=0){
                int closed=!!((state[SW_LID/(sizeof(long)*8)]>>(SW_LID%(sizeof(long)*8)))&1);
                (void)rgds_lifecycle_lid_event(s,closed);
            }
        }
    }
    if(n==0||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)){close(s->lid_fd);s->lid_fd=-1;}
}
