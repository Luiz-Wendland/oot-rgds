#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stddef.h>
#include "ultra64/xstdio.h"

extern int PrintUtils_Printf(PrintCallback *callback,const char *fmt,...);
struct Collector {PrintCallback callback; char out[128]; size_t used;};
static void *append(void *ctx,const char *data,size_t n) {
    struct Collector *c=ctx;
    if(n>sizeof c->out-1-c->used)return NULL;
    memcpy(c->out+c->used,data,n);
    c->used+=n;c->out[c->used]=0;return c;
}
static void *stop(void *ctx,const char *data,size_t n) {
    (void)ctx;(void)data;(void)n;return NULL;
}
static int via_vsprintf(char *out,const char *fmt,...) {
    va_list ap;va_start(ap,fmt);int n=vsprintf(out,fmt,ap);va_end(ap);return n;
}
int main(void) {
    char out[128];
    const char *expected="link:001a -7 2.50 4294967296 %";
    int n=sprintf(out,"%s:%04x %d %.2f %llu %%","link",26u,-7,2.5,4294967296ULL);
    if(n!=(int)strlen(expected)||strcmp(out,expected))return 1;
    if(via_vsprintf(out,"[%s] %d","oot",23)!=8||strcmp(out,"[oot] 23"))return 2;
    struct Collector c={.callback=append};
    if(PrintUtils_Printf(&c.callback,"%s %02d","Kokiri",3)!=9||strcmp(c.out,"Kokiri 03"))return 3;
    c.callback=stop;
    if(PrintUtils_Printf(&c.callback,"%s","stop")!=0)return 4;
    if(sprintf(out,"%s","")!=0||out[0])return 5;
    return 0;
}
