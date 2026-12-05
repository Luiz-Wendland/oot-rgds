/* The N64 formatting callbacks are native-width in the Linux build.
 * Use the real hosted libc formatter, not the old silent 3DS link stub
 * or the big-endian N64 floating-point formatter. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "ultra64/xstdio.h"

int _Printf(PrintCallback callback, void *context, const char *fmt, va_list ap) {
    char *text = NULL;
    va_list copy;
    int n;
    if (!callback || !fmt) return -1;
    va_copy(copy, ap);
    n = vasprintf(&text, fmt, copy);
    va_end(copy);
    if (n < 0) return -1;
    /* The donor's sprintf and GfxPrint callbacks accept arbitrary sized
     * spans and return the next context. They consume all bytes or stop. */
    if (n != 0 && !callback(context, text, (size_t)n)) n = 0;
    free(text);
    return n;
}
