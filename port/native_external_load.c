#include "native_external_load.h"

#include <string.h>

enum { HEADER = 48, ENTRY = 48 };
static const uintptr_t window_start = 0x20000000u, window_end = 0x40000000u;

static uint64_t little(const unsigned char *p, unsigned n) {
    uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value |= (uint64_t)p[i] << (8 * i);
    return value;
}

size_t PortRgds_ExternalBytes(const RgdsExternalRange *ranges, size_t count) {
    if (!ranges || !count || count > UINT32_MAX || count > (SIZE_MAX - HEADER) / ENTRY)
        return 0;
    uintptr_t end = window_start;
    size_t total = HEADER + count * ENTRY;
    for (size_t i = 0; i < count; ++i) {
        uintptr_t pos = (uintptr_t)ranges[i].destination;
        size_t len = ranges[i].size;
        if (!len || pos < end || pos >= window_end || len > window_end - pos || len > SIZE_MAX - total)
            return 0;
        end = pos + len;
        total += len;
    }
    return total;
}

static int overlaps(uintptr_t dest, size_t size, const void *other, size_t length) {
    uintptr_t src = (uintptr_t)other;
    return dest <= src ? src - dest < size : dest - src < length;
}

RgdsExternalResult PortRgds_ExternalRestore(const void *data, size_t length,
    uint32_t page_size, const unsigned char runtime_id[32],
    const RgdsExternalRange *ranges, size_t count,
    RgdsExternalAuthenticate authenticate, void *context) {
    static const unsigned char magic[8] = { 'R','G','D','S','X','P','1',0 };
    const unsigned char *bytes = data;
    if (!bytes || !runtime_id || !authenticate ||
        (page_size != 4096 && page_size != 16384 && page_size != 65536))
        return RGDS_EXTERNAL_ARGUMENT;
    size_t wanted = PortRgds_ExternalBytes(ranges, count);
    if (!wanted) return RGDS_EXTERNAL_RANGE;
    if (length != wanted) return RGDS_EXTERNAL_LENGTH;
    if (memcmp(bytes, magic, 8) || little(bytes + 8, 4) != page_size ||
        little(bytes + 12, 4) != count || memcmp(bytes + 16, runtime_id, 32))
        return RGDS_EXTERNAL_IDENTITY;
    for (size_t i = 0; i < count; ++i) {
        const unsigned char *record = bytes + HEADER + i * ENTRY;
        uintptr_t dest = (uintptr_t)ranges[i].destination;
        size_t size = ranges[i].size;
        if (little(record, 8) != dest || little(record + 8, 8) != size ||
            overlaps(dest, size, data, length) ||
            overlaps(dest, size, ranges, count * sizeof(*ranges)))
            return RGDS_EXTERNAL_RANGE;
    }
    if (authenticate(data, length, context) != 1) return RGDS_EXTERNAL_PROVENANCE;
    const unsigned char *payload = bytes + HEADER + ENTRY * count;
    for (size_t i = 0; i < count; ++i) {
        memcpy(ranges[i].destination, payload, ranges[i].size);
        payload += ranges[i].size;
    }
    return RGDS_EXTERNAL_OK;
}
