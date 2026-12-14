#define _POSIX_C_SOURCE 200809L
#include "native_external_load.h"
#include "native_external_auth.h"
#include "native_external_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define OVERLAY_RANGE_LIMIT 256
#define STRINGIFY_(value) #value
#define STRINGIFY(value) STRINGIFY_(value)

/* The player link defines __rgds_external_boot as an alias for this object.
 * A packager fills it after verification without changing the linked layout.
 * Keep the initializer in assembly so the compiler cannot fold its reads. */
__asm__(
    ".pushsection .rgds_boot_trust,\"a\",%progbits\n"
    ".balign 4\n"
    ".global gRgdsExternalBootTrust\n"
    ".type gRgdsExternalBootTrust,%object\n"
    "gRgdsExternalBootTrust:\n"
    ".zero 68\n"
    ".size gRgdsExternalBootTrust,.-gRgdsExternalBootTrust\n"
    ".popsection\n"
    ".pushsection .rgds_overlay_restore,\"a\",%progbits\n"
    ".balign 8\n"
    ".global gRgdsOverlayRestore\n"
    ".type gRgdsOverlayRestore,%object\n"
    "gRgdsOverlayRestore:\n"
    ".zero 8 + 16 * " STRINGIFY(OVERLAY_RANGE_LIMIT) "\n"
    ".size gRgdsOverlayRestore,.-gRgdsOverlayRestore\n"
    ".popsection\n"
);
extern const unsigned char __rgds_external_boot[68] __attribute__((weak, visibility("hidden")));
extern const RgdsExternalRange gRgdsExternalRanges[];
extern const size_t gRgdsExternalRangeCount;
extern const struct {
    size_t count;
    RgdsExternalRange ranges[OVERLAY_RANGE_LIMIT];
} gRgdsOverlayRestore;

int PortRgds_ExternalBootRequired(void) {
    return __rgds_external_boot != NULL;
}

int PortRgds_ExternalBoot(void) {
    if (!PortRgds_ExternalBootRequired()) return 1; /* Private resident-data link. */
    unsigned char trust[68];
    memcpy(trust, __rgds_external_boot, sizeof(trust));
    uint32_t page_size = (uint32_t)trust[0] | (uint32_t)trust[1] << 8 |
                         (uint32_t)trust[2] << 16 | (uint32_t)trust[3] << 24;
    int portable=(page_size & RGDS_ROMFREE_FLAG)!=0;
    page_size &= ~RGDS_ROMFREE_FLAG;
    static const unsigned char zero_digest[32];
    if ((page_size != 4096 && page_size != 16384 && page_size != 65536) ||
        !memcmp(trust + 4, zero_digest, 32) || !memcmp(trust + 36, zero_digest, 32)) {
        fprintf(stderr, "[boot] external data trust record is not sealed\n");
        return 0;
    }
    if (sysconf(_SC_PAGESIZE) != (long)page_size) {
        fprintf(stderr, "[boot] kernel page size differs from verified external data layout\n");
        return 0;
    }
    const size_t overlay_count = gRgdsOverlayRestore.count;
    if (overlay_count > OVERLAY_RANGE_LIMIT ||
        gRgdsExternalRangeCount > SIZE_MAX / sizeof(RgdsExternalRange) - overlay_count) {
        fprintf(stderr, "[boot] invalid overlay restore table\n");
        return 0;
    }
    size_t count = overlay_count + gRgdsExternalRangeCount;
    const RgdsExternalRange *ranges = gRgdsExternalRanges;
    RgdsExternalRange *merged = NULL;
    if (overlay_count) {
        /* The seal admits only writable overlay data before the reserved
         * payload. Restore it in place before overlay snapshots are taken. */
        merged = malloc(count * sizeof(*merged));
        if (!merged) return 0;
        memcpy(merged, gRgdsOverlayRestore.ranges, overlay_count * sizeof(*merged));
        memcpy(merged + overlay_count, ranges, gRgdsExternalRangeCount * sizeof(*merged));
        ranges = merged;
    }
    RgdsExternalResult result = rgds_external_restore_file(page_size, trust, ranges, count, portable);
    free(merged);
    if (result != RGDS_EXTERNAL_OK) {
        fprintf(stderr, "[boot] external-data.bin rejected (loader error %d)\n", (int)result);
        return 0;
    }
    fprintf(stderr, "[boot] restored %zu verified external data ranges\n", count);
    return 1;
}
