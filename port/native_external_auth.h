#ifndef RGDS_NATIVE_EXTERNAL_AUTH_H
#define RGDS_NATIVE_EXTERNAL_AUTH_H
#include <stddef.h>
#include <stdint.h>

/* Trusted digest is supplied by the sealed executable, not the file.
 * Both callbacks observe immutable staged bytes only. They never write
 * into destination ranges. The v2 verifier checks every rebased word,
 * reverses it in a private scratch range and checks the canonical hash. */
#define RGDS_ROMFREE_FLAG UINT32_C(0x80000000)
#define RGDS_EXTERNAL_MAX_MANIFEST (16u * 1024u * 1024u)
typedef struct {
    const unsigned char *manifest;
    size_t manifest_len;
    const unsigned char *trusted_digest;
    size_t count;
} RgdsPortableTrust;
int rgds_external_authenticate(const void *data,size_t length,void *context);
int rgds_external_authenticate_portable(const void *data,size_t length,void *opaque);
#endif
