#ifndef RGDS_BANANA_HOTKEYS_H
#define RGDS_BANANA_HOTKEYS_H
#include <stdint.h>
/* Standard BananaOS port chords. Backend supplies selected controller's
 * mapped SDL button index (0..31), not Linux KEY_F1/F2 or GPIO numbering.
 * F alone is deliberately inert so F+volume remains a system hotkey.
 * No repeat or game input leakage when a chord is released out of order. */
enum { RGDS_HOTKEY_SETTINGS=1, RGDS_HOTKEY_QUIT=2 };
struct RgdsBananaHotkeys { uint32_t down, blocked; unsigned pending; int f1,f2; };
static inline void rgds_hotkeys_reset(struct RgdsBananaHotkeys *s){*s=(struct RgdsBananaHotkeys){0};}
static inline void rgds_hotkeys_event(struct RgdsBananaHotkeys *s,unsigned button,int down,
                                    unsigned f1,unsigned start){
    if(button>=32)return;
    uint32_t bit=UINT32_C(1)<<button;
    int was=(s->down&bit)!=0;
    if(!down){s->down&=~bit;s->blocked&=~bit;if(button==f1)s->f1=0;return;}
    s->down|=bit;
    if(button==f1){s->f1=1;s->blocked|=s->down&~bit;return;}
    if(s->f1){s->blocked|=bit;if(!was){
        if(button==start)s->pending|=RGDS_HOTKEY_QUIT;
    }}
}
static inline void rgds_hotkeys_f2_event(struct RgdsBananaHotkeys *s,int down,
                                        unsigned start,int start_down){
    s->f2=down;
    if(down){
        if(start_down&&start<32)s->blocked|=UINT32_C(1)<<start;
        if(start_down)s->pending|=RGDS_HOTKEY_SETTINGS;
    }else if(!start_down&&start<32)s->blocked&=~(UINT32_C(1)<<start);
}
static inline int rgds_hotkeys_blocks(const struct RgdsBananaHotkeys *s,unsigned button){
    return s->f1||s->f2||(button<32&&(s->blocked&(UINT32_C(1)<<button))!=0);
}
/* A settings request may become a presentation owner between game
 * updates. Quit keeps its existing logic-boundary handling and
 * precedence; never consume it in the presentation-only path. */
static inline int rgds_hotkeys_take_settings(struct RgdsBananaHotkeys *s){
    if(s->pending&RGDS_HOTKEY_QUIT)return 0;
    unsigned a=s->pending&RGDS_HOTKEY_SETTINGS;
    s->pending&=~RGDS_HOTKEY_SETTINGS;
    return a!=0;
}
static inline unsigned rgds_hotkeys_take(struct RgdsBananaHotkeys *s){unsigned a=s->pending;s->pending=0;return a;}
#endif
