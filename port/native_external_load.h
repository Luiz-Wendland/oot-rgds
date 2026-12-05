#ifndef RGDS_NATIVE_EXTERNAL_LOAD_H
#define RGDS_NATIVE_EXTERNAL_LOAD_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    void *destination;
    size_t size;
} RgdsExternalRange;

typedef enum {
    RGDS_EXTERNAL_OK = 0,
    RGDS_EXTERNAL_ARGUMENT,
    RGDS_EXTERNAL_IDENTITY,
    RGDS_EXTERNAL_RANGE,
    RGDS_EXTERNAL_LENGTH,
    RGDS_EXTERNAL_PROVENANCE,
    RGDS_EXTERNAL_IO,
    RGDS_EXTERNAL_MEMORY,
} RgdsExternalResult;

/* Must verify all bytes against a trusted expected file digest (or equivalent
 * trust decision), not against digests supplied by the same input buffer. */
typedef int (*RgdsExternalAuthenticate)(const void *data, size_t length, void *context);

/* Use a trusted linker-derived list, ordered by increasing address. Returns
 * 0 for an invalid table; otherwise the exact required staging buffer size. */
size_t PortRgds_ExternalBytes(const RgdsExternalRange *ranges, size_t count);

/* Run once before game threads start. The caller owns
 * immutable, privately staged source bytes and writable, non-executable
 * linker reservations. No address supplied by the file is used for writes.
 * All validation, including provenance, precedes the first destination write. */
RgdsExternalResult PortRgds_ExternalRestore(const void *data, size_t length,
    uint32_t page_size, const unsigned char runtime_id[32],
    const RgdsExternalRange *ranges, size_t count,
    RgdsExternalAuthenticate authenticate, void *context);

/* After admitting/changing to the data directory, before initializing the
 * game or platform. Returns 1 for an authenticated restore or a resident link. */
int PortRgds_ExternalBoot(void);
int PortRgds_ExternalBootRequired(void);

#endif
