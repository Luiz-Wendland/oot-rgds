#define _POSIX_C_SOURCE 200809L
#include "platform_evdev.h"
#include "platform_controller.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/input.h>

void rgds_f2_reset(struct RgdsF2Device *f){
    f->available=f->down=f->chord_seen=f->sync_dropping=0;
}
void rgds_f2_close(struct RgdsF2Device *f){
    if(f->fd>=0)close(f->fd);
    f->fd=-1;f->available=f->down=f->chord_seen=f->sync_dropping=0;
}
void rgds_f2_sync_chord(struct RgdsF2Device *f,const struct RgdsController *c){
    f->chord_seen=f->down&&rgds_controller_start_down(c);
}
void rgds_f2_observe_chord(struct RgdsF2Device *f,struct RgdsController *c,int start_down){
    int chord=f->down&&start_down;
    if(chord&&!f->chord_seen){
        rgds_controller_f2_event(c,1,1);
        rgds_controller_clear_latch(c);
    }
    f->chord_seen=chord;
}
void rgds_f2_resync(struct RgdsF2Device *f,struct RgdsController *c,int down,int start_down,int allow_chord){
    f->down=!!down;
    /* For a held F2, let the edge tracker below decide whether this is a
     * new chord. Passing start_down here would enqueue SETTINGS on every
     * SYN_DROPPED recovery, even when the chord was already observed. */
    rgds_controller_f2_event(c,f->down,f->down?0:!!start_down);
    rgds_f2_observe_chord(f,c,f->down&&allow_chord&&start_down);
}
void rgds_f2_scan(struct RgdsF2Device *f){
    DIR *d=opendir("/dev/input");if(!d)return;struct dirent *de;
    while((de=readdir(d))){if(strncmp(de->d_name,"event",5))continue;
        char path[512],name[256]={0};snprintf(path,sizeof path,"/dev/input/%s",de->d_name);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
        unsigned long keys[(KEY_MAX+sizeof(long)*8)/(sizeof(long)*8)];
        memset(keys,0,sizeof keys);
        if(ioctl(fd,EVIOCGNAME(sizeof name),name)<0||
           ioctl(fd,EVIOCGBIT(EV_KEY,sizeof keys),keys)<0||
           !rgds_physical_is_f2_device(name,!!((keys[BTN_Z/(sizeof(long)*8)]>>(BTN_Z%(sizeof(long)*8)))&1))){close(fd);continue;}
        f->fd=fd;f->available=1;f->sync_dropping=0;
        fprintf(stderr,"[physical-input] F2/Home/Back device=%s path=%s\n",name,path);
        unsigned long state[(KEY_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
        if(ioctl(fd,EVIOCGKEY(sizeof state),state)>=0)
            f->down=!!((state[BTN_Z/(sizeof(long)*8)]>>(BTN_Z%(sizeof(long)*8)))&1);
        break;
    }closedir(d);
}
void rgds_f2_poll(struct RgdsF2Device *f,struct RgdsController *c,int handheld,int suspended){
    if(!handheld)return;
    if(f->fd<0){
        struct timespec now;if(!clock_gettime(CLOCK_MONOTONIC,&now)){
            uint64_t ns=(uint64_t)now.tv_sec*1000000000u+(uint64_t)now.tv_nsec;
            if(ns>=f->rescan_after){
                f->rescan_after=ns+1000000000u;rgds_f2_scan(f);
                if(f->fd>=0){
                    rgds_controller_f2_event(c,f->down,0);
                    f->chord_seen=f->down&&rgds_controller_start_down(c);
                }
            }
        }
        if(f->fd<0)return;
    }
    struct input_event e;ssize_t n;
    while((n=read(f->fd,&e,sizeof e))==(ssize_t)sizeof e){
        if(f->sync_dropping){
            if(e.type==EV_SYN&&e.code==SYN_REPORT){
                unsigned long state[(KEY_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
                if(ioctl(f->fd,EVIOCGKEY(sizeof state),state)>=0){
                    int down=!!((state[BTN_Z/(sizeof(long)*8)]>>(BTN_Z%(sizeof(long)*8)))&1);
                    f->sync_dropping=0;
                    rgds_f2_resync(f,c,down,rgds_controller_start_down(c),!suspended);
                }
            }
            continue;
        }
        if(e.type==EV_SYN&&e.code==SYN_DROPPED){
            f->sync_dropping=1;
        }else if(e.type==EV_KEY&&e.code==BTN_Z&&e.value!=2){
            f->down=e.value!=0;
            rgds_controller_f2_event(c,f->down,
                !suspended&&rgds_controller_start_down(c));
        }
    }
    if(n==0||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)){
        close(f->fd);f->fd=-1;f->available=0;f->down=0;f->chord_seen=0;
        f->sync_dropping=0;f->rescan_after=0;
        rgds_controller_f2_event(c,0,rgds_controller_start_down(c));
        fprintf(stderr,"[input] F2 evdev unavailable; touch SETTINGS enabled\n");
    }
    rgds_f2_observe_chord(f,c,!suspended&&f->down&&rgds_controller_start_down(c));
}

/* BananaOS maps both evdev touches onto the lower stacked rectangle.
 * Reject only the proven upper I2C3 device; unknown/non-evdev IDs retain
 * the existing SDL behavior rather than disabling the lower panel. */
int rgds_evdev_touch_source(int64_t id){
    if(id<0||id>INT_MAX)return RGDS_TOUCH_SOURCE_UNKNOWN;
    char link[128],target[1024];
    snprintf(link,sizeof link,"/proc/self/fd/%d",(int)id);
    ssize_t n=readlink(link,target,sizeof target-1);
    if(n<=0||(size_t)n>=sizeof target-1)return RGDS_TOUCH_SOURCE_UNKNOWN;
    target[n]=0;
    const char *name=rgds_physical_event_name(target);
    if(!name)return RGDS_TOUCH_SOURCE_UNKNOWN;
    int len=snprintf(link,sizeof link,"/sys/class/input/%s",name);
    if(len<0||(size_t)len>=sizeof link)return RGDS_TOUCH_SOURCE_UNKNOWN;
    n=readlink(link,target,sizeof target-1);
    if(n<=0||(size_t)n>=sizeof target-1)return RGDS_TOUCH_SOURCE_UNKNOWN;
    target[n]=0;
    return rgds_physical_touch_source(target);
}
