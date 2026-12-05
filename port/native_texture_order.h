#ifndef RGDS_NATIVE_TEXTURE_ORDER_H
#define RGDS_NATIVE_TEXTURE_ORDER_H
#include <stddef.h>
#include <stdint.h>
/* Native u64 textures use ^7; donor-listed u32 arrays use ^3. */
uintptr_t PortRgds_TextureSwizzle(const void *p);
void PortRgds_ForgetTextureRange(void *p,size_t n);
void PortRgds_TrackTextureCopy(void *dst,const void *src,size_t n);
#endif
