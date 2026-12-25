#ifndef RGDS_NATIVE_CARTRIDGE_H
#define RGDS_NATIVE_CARTRIDGE_H
/* Shared with the freestanding game ABI. Caller owns the returned allocation. */
int rgds_cartridge_load(const char *path, unsigned char **image, unsigned int *size);
#endif
