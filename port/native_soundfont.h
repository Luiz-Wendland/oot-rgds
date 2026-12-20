#ifndef RGDS_NATIVE_SOUNDFONT_H
#define RGDS_NATIVE_SOUNDFONT_H
#include "audio.h"
#include "font64_cache.h"
void PortRgds_AudioCancelPreload(AudioPreloadReq *preload);
void PortRgds_AudioForgetFont(s32 id);
void PortRgds_AudioForgetTransientFonts(void);
void rgds_font_reset_owners(void);
Font64Bank rgds_font_bank(s32 id, s32 base, u32 medium);
void rgds_font_publish(s32 id, void *allocation, const Font64Bank banks[2]);
#endif
