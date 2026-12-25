#include "native_cartridge.h"
#include <stdio.h>
#include <stdlib.h>

/* Keep raw audio reads independent of SD latency. Publish only complete images. */
int rgds_cartridge_load(const char *path, unsigned char **image, unsigned int *size)
{
    if (!path || !image || !size || *image) {
        fprintf(stderr, "[dma] invalid or repeated native ROM initialization\n");
        return 0;
    }
    FILE *file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "[dma] cannot open %s\n", path);
        return 0;
    }
    long length;
    if (fseek(file, 0, SEEK_END) || (length = ftell(file)) <= 0 ||
        length > 0x10000000L || fseek(file, 0, SEEK_SET)) {
        fclose(file);
        fprintf(stderr, "[dma] invalid native ROM length or seek: %s\n", path);
        return 0;
    }
    unsigned char *data = malloc((size_t)length);
    if (!data) {
        fclose(file);
        fprintf(stderr, "[dma] cannot allocate native ROM image: %ld bytes\n", length);
        return 0;
    }
    size_t got = fread(data, 1, (size_t)length, file);
    if (fclose(file) || got != (size_t)length) {
        free(data);
        fprintf(stderr, "[dma] incomplete native ROM read: %s\n", path);
        return 0;
    }
    *size = (unsigned int)length;
    *image = data;
    return 1;
}
