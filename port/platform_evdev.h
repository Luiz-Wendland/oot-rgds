#ifndef RGDS_PLATFORM_EVDEV_H
#define RGDS_PLATFORM_EVDEV_H
#include <stdint.h>

struct RgdsController;
/* Owner thread only. The descriptor is initialized to -1. */
struct RgdsF2Device {
    int fd,available,down,chord_seen,sync_dropping;
    uint64_t rescan_after;
};
void rgds_f2_reset(struct RgdsF2Device *f);
void rgds_f2_close(struct RgdsF2Device *f);
void rgds_f2_scan(struct RgdsF2Device *f);
void rgds_f2_poll(struct RgdsF2Device *f,struct RgdsController *c,int handheld,int suspended);
void rgds_f2_sync_chord(struct RgdsF2Device *f,const struct RgdsController *c);
/* Edge processing is independent of physical event delivery. */
void rgds_f2_observe_chord(struct RgdsF2Device *f,struct RgdsController *c,int start_down);
/* Resynchronize kernel key state without replaying an already-held chord. */
void rgds_f2_resync(struct RgdsF2Device *f,struct RgdsController *c,int down,int start_down,int allow_chord);
int rgds_evdev_touch_source(int64_t id);
#endif
