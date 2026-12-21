#ifndef RGDS_NATIVE_PLAY_BIND_H
#define RGDS_NATIVE_PLAY_BIND_H
/* Mark donor Play_LoadFile weak so port/native_play_load.c supplies the
 * strong bounds-checked wrapper. */
#pragma weak Play_LoadFile
#endif
