#define _POSIX_C_SOURCE 200809L
#include "native_external_load.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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

static uint32_t rotate(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32 - n));
}

static void sha256_block(uint32_t state[8], const unsigned char block[64]) {
    static const uint32_t constants[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    };
    uint32_t words[64];
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned char *p = block + 4 * i;
        words[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    }
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t x = words[i - 15], y = words[i - 2];
        uint32_t low = rotate(x, 7) ^ rotate(x, 18) ^ (x >> 3);
        uint32_t high = rotate(y, 17) ^ rotate(y, 19) ^ (y >> 10);
        words[i] = words[i - 16] + low + words[i - 7] + high;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t choose = (e & f) ^ (~e & g);
        uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t1 = h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) + choose + constants[i] + words[i];
        uint32_t t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) + majority;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

static int authenticate(const void *data, size_t length, void *context) {
    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
    };
    uint64_t bits = (uint64_t)length * 8;
    const unsigned char *p = data;
    while (length >= 64) {
        sha256_block(state, p);
        p += 64;
        length -= 64;
    }
    unsigned char tail[128] = {0};
    memcpy(tail, p, length);
    tail[length] = 0x80;
    size_t end = length < 56 ? 64 : 128;
    for (unsigned i = 0; i < 8; ++i)
        tail[end - 1 - i] = (unsigned char)(bits >> (i * 8));
    sha256_block(state, tail);
    if (end == 128) sha256_block(state, tail + 64);

    unsigned char digest[32];
    for (unsigned i = 0; i < sizeof(digest); ++i)
        digest[i] = (unsigned char)(state[i / 4] >> (24 - 8 * (i % 4)));
    return memcmp(digest, context, sizeof(digest)) == 0;
}

/* Source-only v2 uses the same trusted range table and staging buffer
 * as v1. The suffix is authenticated by the read-only ELF trust digest.
 * Each actual pointer must equal its trusted rebased word. Only then
 * undo the pointer changes in a scratch buffer and check the original
 * full-range digest. The prefix/entry table is also validated by the
 * loader; no writes to game memory occur before this callback succeeds. */
#define ROMFREE_FLAG UINT32_C(0x80000000)
#define MAX_MANIFEST (16u * 1024u * 1024u)
#define AUTH_HEADER 44u
#define AUTH_RANGE 56u
#define AUTH_FIX 32u
#define BUNDLE_HEADER 48u
#define BUNDLE_ENTRY 48u

typedef struct {
    const unsigned char *manifest;
    size_t manifest_len;
    unsigned char *trusted_digest;
    size_t count;
} PortableTrust;

static uint64_t read_little(const unsigned char *p, unsigned width) {
    uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i) value |= (uint64_t)p[i] << (8*i);
    return value;
}

static int authenticate_portable(const void *data, size_t length, void *opaque) {
    PortableTrust *ctx = opaque;
    static const unsigned char magic[8] = { 'R','G','D','S','R','P','2',0 };
    const unsigned char *p = ctx->manifest;
    size_t remaining = ctx->manifest_len;
    if (remaining < AUTH_HEADER || remaining > MAX_MANIFEST ||
        !authenticate(p, remaining, ctx->trusted_digest) ||
        memcmp(p, magic, 8) || read_little(p+8,4) != ctx->count ||
        ctx->count > (SIZE_MAX-BUNDLE_HEADER)/BUNDLE_ENTRY)
        return 0;
    size_t offset = BUNDLE_HEADER + ctx->count*BUNDLE_ENTRY;
    if (offset > length) return 0;
    const unsigned char *bytes = data;
    p += AUTH_HEADER;
    remaining -= AUTH_HEADER;
    for (size_t i=0; i<ctx->count; ++i) {
        const unsigned char *entry = bytes+BUNDLE_HEADER+i*BUNDLE_ENTRY;
        if (remaining < AUTH_RANGE || memcmp(p,entry,16)) return 0;
        uint64_t size64=read_little(p+8,8), count64=read_little(p+48,8);
        if (!size64 || size64>MAX_MANIFEST || size64>length-offset ||
            count64>size64/4 || count64>(remaining-AUTH_RANGE)/AUTH_FIX)
            return 0;
        size_t size=(size_t)size64, n=(size_t)count64;
        const unsigned char *payload=bytes+offset;
        unsigned char canonical_digest[32], actual_digest[32];
        memcpy(canonical_digest,p+16,32);
        memcpy(actual_digest,entry+16,32);
        p += AUTH_RANGE;
        remaining -= AUTH_RANGE;
        if (!n) {
            if (memcmp(canonical_digest,actual_digest,32) ||
                !authenticate(payload,size,canonical_digest)) return 0;
        } else {
            if (!authenticate(payload,size,actual_digest)) return 0;
            unsigned char *copy=malloc(size);
            if (!copy) return 0;
            memcpy(copy,payload,size);
            size_t end=0;
            int valid=1;
            for (size_t j=0; j<n; ++j) {
                uint64_t site=read_little(p,8), width=read_little(p+8,8);
                uint64_t old=read_little(p+16,8), value=read_little(p+24,8);
                if ((width!=4 && width!=8) || width>size || site<end ||
                    site>size-width || site%8!=8-width ||
                    old<UINT64_C(0x20000000) || old>=UINT64_C(0x40000000) ||
                    value<UINT64_C(0x20000000) || value>=UINT64_C(0x40000000) ||
                    read_little(copy+(size_t)site,(unsigned)width)!=value) {
                    valid=0;
                    break;
                }
                for (unsigned k=0;k<(unsigned)width;++k)
                    copy[(size_t)site+k]=(unsigned char)(old>>(8*k));
                end=(size_t)(site+width);
                p+=AUTH_FIX;
                remaining-=AUTH_FIX;
            }
            if (valid) valid=authenticate(copy,size,canonical_digest);
            free(copy);
            if (!valid) return 0;
        }
        offset+=size;
    }
    return remaining==0 && offset==length;
}

static ssize_t read_retry(int fd, void *data, size_t length) {
    ssize_t n;
    do {
        n = read(fd, data, length);
    } while (n < 0 && errno == EINTR);
    return n;
}

static int read_exact(int fd, unsigned char *data, size_t length) {
    while (length) {
        ssize_t n = read_retry(fd, data, length < 65536 ? length : 65536);
        if (n <= 0) return 0;
        data += n;
        length -= (size_t)n;
    }
    unsigned char extra;
    return read_retry(fd, &extra, 1) == 0;
}

static RgdsExternalResult restore(uint32_t page_size, unsigned char trust[68],
                                  const RgdsExternalRange *ranges, size_t count, int portable) {
    size_t length = PortRgds_ExternalBytes(ranges, count);
    if (!length) return RGDS_EXTERNAL_RANGE;
    int fd = open("cache/external-data.bin", O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0 && errno == ENOENT)
        fd = open("external-data.bin", O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return RGDS_EXTERNAL_IO;
    struct stat st;
    RgdsExternalResult result = RGDS_EXTERNAL_IO;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) {
        result = RGDS_EXTERNAL_LENGTH;
        if (st.st_size >= 0 && (uintmax_t)st.st_size <= SIZE_MAX &&
            ((!portable && (uintmax_t)st.st_size == length) ||
             (portable && (uintmax_t)st.st_size > length &&
              (uintmax_t)st.st_size-length <= MAX_MANIFEST))) {
            size_t total=(size_t)st.st_size;
            unsigned char *data = malloc(total);
            result = RGDS_EXTERNAL_MEMORY;
            if (data) {
                result = RGDS_EXTERNAL_IO;
                if (read_exact(fd, data, total)) {
                    if (portable) {
                        PortableTrust ctx={data+length,total-length,trust+36,count};
                        result=PortRgds_ExternalRestore(data,length,page_size,trust+4,
                            ranges,count,authenticate_portable,&ctx);
                    } else {
                        result = PortRgds_ExternalRestore(data, length, page_size, trust + 4,
                            ranges, count, authenticate, trust + 36);
                    }
                }
                free(data);
            }
        }
    }
    close(fd);
    return result;
}

int PortRgds_ExternalBootRequired(void) {
    return __rgds_external_boot != NULL;
}

int PortRgds_ExternalBoot(void) {
    if (!PortRgds_ExternalBootRequired()) return 1; /* Private resident-data link. */
    unsigned char trust[68];
    memcpy(trust, __rgds_external_boot, sizeof(trust));
    uint32_t page_size = (uint32_t)trust[0] | (uint32_t)trust[1] << 8 |
                         (uint32_t)trust[2] << 16 | (uint32_t)trust[3] << 24;
    int portable=(page_size & ROMFREE_FLAG)!=0;
    page_size &= ~ROMFREE_FLAG;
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
    RgdsExternalResult result = restore(page_size, trust, ranges, count, portable);
    free(merged);
    if (result != RGDS_EXTERNAL_OK) {
        fprintf(stderr, "[boot] external-data.bin rejected (loader error %d)\n", (int)result);
        return 0;
    }
    fprintf(stderr, "[boot] restored %zu verified external data ranges\n", count);
    return 1;
}
