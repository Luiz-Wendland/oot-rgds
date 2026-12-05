#include "dobra_frame.h"
#include <limits.h>

static int layer_valid(const DobraLayer *l)
{
    return l && l->image && l->aspect_w > 0 && l->aspect_h > 0 &&
        (l->linear == 0 || l->linear == 1);
}
static int fit(const DobraLayer *l, DobraRect r, DobraRect *out)
{
    if (!layer_valid(l)) return 0;
    int w = r.w, h = r.h;
    if ((int64_t)w*l->aspect_h > (int64_t)h*l->aspect_w)
        w = (int)((int64_t)h*l->aspect_w/l->aspect_h);
    else
        h = (int)((int64_t)w*l->aspect_h/l->aspect_w);
    if (!w || !h) return 0;
    *out = (DobraRect){r.x+(r.w-w)/2,r.y+(r.h-h)/2,w,h};
    return 1;
}
int dobra_layout(int w, int h, int tw, int th, const DobraLayer *a,
    const DobraLayer *b, DobraLayout *out)
{
    DobraLayout l = {0};
    if (!out || tw <= 0 || th <= 0 || tw > w || th >= h ||
        !fit(a,(DobraRect){0,0,tw,th},&l.upper) ||
        (b && !fit(b,(DobraRect){0,th,w,h-th},&l.lower))) return 0;
    l.has_lower = b != 0;
    *out = l;
    return 1;
}
static uint64_t add_sat(uint64_t a, uint64_t b)
{
    return b > UINT64_MAX-a ? UINT64_MAX : a+b;
}
int dobra_panel_due(const DobraPanel *p, uint64_t now)
{
    return p && (!p->valid || p->dirty || (p->interval_ns && now >= p->next_ns));
}
int dobra_panel_publish(DobraPanel *p, const DobraLayer *l, uint64_t now)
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
void dobra_panel_dirty(DobraPanel *p) { if (p) p->dirty = 1; }
void dobra_panel_clear(DobraPanel *p)
{
    if (p) { p->valid = 0; p->dirty = 1; p->layer = (DobraLayer){0}; }
}
const DobraLayer *dobra_panel_layer(const DobraPanel *p)
{
    return p && p->valid ? &p->layer : 0;
}
int dobra_pacer_init(DobraPacer *p, unsigned hz)
{
    if (!p || hz < 1 || hz > 1000) return 0;
    *p = (DobraPacer){.period_ns=(UINT64_C(1000000000)+hz/2)/hz};
    return 1;
}
uint64_t dobra_pacer_wait_ns(const DobraPacer *p, uint64_t now)
{
    return p && p->started && p->next_ns > now ? p->next_ns-now : 0;
}
int dobra_pacer_take(DobraPacer *p, uint64_t now)
{
    if (!p || !p->period_ns || dobra_pacer_wait_ns(p,now)) return 0;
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
static int rect_valid(DobraRect r)
{
    return r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 &&
        r.x <= INT_MAX-r.w && r.y <= INT_MAX-r.h;
}
static int scale(int v, int span, int size)
{
    return (int)((int64_t)v*size/span);
}
int dobra_touch_map(DobraRect r, int x, int y, int lw, int lh,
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
int dobra_touch_pixel(DobraRect r, double u, double v, int *x, int *y)
{
    if (!x || !y || !rect_valid(r) || !(u>=0 && u<=1 && v>=0 && v<=1)) return 0;
    int a=(int)(u*r.w), b=(int)(v*r.h);
    *x=r.x+(a<r.w?a:r.w-1); *y=r.y+(b<r.h?b:r.h-1);
    return 1;
}
