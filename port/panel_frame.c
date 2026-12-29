#include "panel_frame.h"
#include <limits.h>

/* First-party dual-panel module; see panel_frame.h for provenance. */
static int layer_valid(const PanelLayer *l)
{
    return l && l->image && l->aspect_w > 0 && l->aspect_h > 0 &&
        (l->linear == 0 || l->linear == 1);
}
static int fit(const PanelLayer *l, PanelRect r, PanelRect *out)
{
    if (!layer_valid(l)) return 0;
    int w = r.w, h = r.h;
    if ((int64_t)w*l->aspect_h > (int64_t)h*l->aspect_w)
        w = (int)((int64_t)h*l->aspect_w/l->aspect_h);
    else
        h = (int)((int64_t)w*l->aspect_h/l->aspect_w);
    if (!w || !h) return 0;
    *out = (PanelRect){r.x+(r.w-w)/2,r.y+(r.h-h)/2,w,h};
    return 1;
}
int panel_layout(int w, int h, int tw, int th, const PanelLayer *a,
    const PanelLayer *b, PanelLayout *out)
{
    PanelLayout l = {0};
    if (!out || tw <= 0 || th <= 0 || tw > w || th >= h ||
        !fit(a,(PanelRect){0,0,tw,th},&l.upper) ||
        (b && !fit(b,(PanelRect){0,th,w,h-th},&l.lower))) return 0;
    l.has_lower = b != 0;
    *out = l;
    return 1;
}
static uint64_t add_sat(uint64_t a, uint64_t b)
{
    return b > UINT64_MAX-a ? UINT64_MAX : a+b;
}
int panel_frame_due(const PanelFrame *p, uint64_t now)
{
    return p && (!p->valid || p->dirty || (p->interval_ns && now >= p->next_ns));
}
int panel_frame_publish(PanelFrame *p, const PanelLayer *l, uint64_t now)
{
    if (!p || !layer_valid(l)) return 0;
    /* Periodic updates stay on the original phase instead of accumulating
     * render/sleep jitter. An explicit early update starts a new period. */
    uint64_t wait = p->interval_ns;
    if (p->valid && wait && now >= p->next_ns)
        wait -= (now-p->next_ns)%wait;
    p->layer = *l;
    p->valid = 1;
    p->dirty = 0;
    p->next_ns = add_sat(now,wait);
    return 1;
}
void panel_frame_mark_dirty(PanelFrame *p) { if (p) p->dirty = 1; }
void panel_frame_clear(PanelFrame *p)
{
    if (p) { p->valid = 0; p->dirty = 1; p->layer = (PanelLayer){0}; }
}
const PanelLayer *panel_frame_layer(const PanelFrame *p)
{
    return p && p->valid ? &p->layer : 0;
}
int panel_pacer_init(PanelPacer *p, unsigned hz)
{
    if (!p || hz < 1 || hz > 1000) return 0;
    *p = (PanelPacer){.period_ns=(UINT64_C(1000000000)+hz/2)/hz};
    return 1;
}
uint64_t panel_pacer_wait_ns(const PanelPacer *p, uint64_t now)
{
    return p && p->started && p->next_ns > now ? p->next_ns-now : 0;
}
int panel_pacer_take(PanelPacer *p, uint64_t now)
{
    if (!p || !p->period_ns || panel_pacer_wait_ns(p,now)) return 0;
    if (!p->started) {
        p->started = 1;
        p->next_ns = add_sat(now,p->period_ns);
    } else {
        uint64_t elapsed = now-p->next_ns, missed = elapsed/p->period_ns;
        p->missed = add_sat(p->missed,missed);
        p->next_ns = add_sat(now,p->period_ns-elapsed%p->period_ns);
    }
    return 1;
}
static int rect_valid(PanelRect r)
{
    return r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 &&
        r.x <= INT_MAX-r.w && r.y <= INT_MAX-r.h;
}
static int scale(int v, int span, int size)
{
    return (int)((int64_t)v*size/span);
}
int panel_touch_map(PanelRect r, int x, int y, int lw, int lh,
    unsigned rotation, int *lx, int *ly)
{
    if (!lx || !ly || lw <= 0 || lh <= 0 || !rect_valid(r) ||
        x < r.x || y < r.y || x >= r.x+r.w || y >= r.y+r.h) return 0;
    x -= r.x; y -= r.y;
    int a, b;
    switch (rotation) {
    case 0: a=scale(x,r.w,lw); b=scale(y,r.h,lh); break;
    case 90: a=scale(y,r.h,lw); b=lh-1-scale(x,r.w,lh); break;
    case 180: a=lw-1-scale(x,r.w,lw); b=lh-1-scale(y,r.h,lh); break;
    case 270: a=lw-1-scale(y,r.h,lw); b=scale(x,r.w,lh); break;
    default: return 0;
    }
    *lx=a; *ly=b;
    return 1;
}
int panel_touch_pixel(PanelRect r, double u, double v, int *x, int *y)
{
    if (!x || !y || !rect_valid(r) || !(u>=0 && u<=1 && v>=0 && v<=1)) return 0;
    int a=(int)(u*r.w), b=(int)(v*r.h);
    *x=r.x+(a<r.w?a:r.w-1); *y=r.y+(b<r.h?b:r.h-1);
    return 1;
}
