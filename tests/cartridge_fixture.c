#define _POSIX_C_SOURCE 200809L
#include "native_cartridge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char path[] = "build/cart-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    unsigned char *image = NULL;
    unsigned int size = 777;
    assert(!rgds_cartridge_load(path, &image, &size));
    assert(!ftruncate(fd, 0x10000001));
    assert(!rgds_cartridge_load(path, &image, &size));
    assert(!image && size == 777);
    const unsigned char sample[] = {0, 1, 127, 128, 255};
    assert(!ftruncate(fd, 0));
    assert(write(fd, sample, sizeof sample) == (ssize_t)sizeof sample);
    assert(!close(fd));
    assert(rgds_cartridge_load(path, &image, &size));
    unsigned char *original = image;
    assert(!rgds_cartridge_load(path, &image, &size));
    assert(image == original && size == sizeof sample && !memcmp(image, sample, size));
    free(image);
    image = NULL;
    assert(!unlink(path));
    assert(!rgds_cartridge_load(path, &image, &size));
    assert(!image && size == sizeof sample);
    puts("PASS: bounded cartridge I/O and atomic publication");
    return 0;
}
