#ifndef RGDS_TITLE_H
#define RGDS_TITLE_H
#include "console_logo_state.h"
#include "gfx.h"
#include "sram.h"
extern void PortRgds_LogoWatch(const void *, int);
extern void PortDbg(const char *);
static inline void rgds_title_sram(struct GameState *state, SramContext *ctx) {
    PortDbg("logo: SRAM init enter");
    Sram_InitSram(state, ctx);
    PortDbg("logo: SRAM init done");
}
#define Sram_InitSram rgds_title_sram
/* The title overlay submits one display list. Register its actual address
 * before dispatch so the renderer can reject the out-of-range LookAt. */
#undef gSPDisplayList
#define gSPDisplayList(pkt,dl) do { \
    const Gfx *rgds_logo = (dl); \
    PortRgds_LogoWatch(rgds_logo, this->coverAlpha == 0); \
    gDma1p(pkt,G_DL,rgds_logo,0,G_DL_PUSH); \
} while (0)
#endif
