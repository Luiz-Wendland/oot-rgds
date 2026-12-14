#define _POSIX_C_SOURCE 200809L
#include "native_external_file.h"
#include "native_external_auth.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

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

RgdsExternalResult rgds_external_restore_file(uint32_t page_size, unsigned char trust[68],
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
              (uintmax_t)st.st_size-length <= RGDS_EXTERNAL_MAX_MANIFEST))) {
            size_t total=(size_t)st.st_size;
            unsigned char *data = malloc(total);
            result = RGDS_EXTERNAL_MEMORY;
            if (data) {
                result = RGDS_EXTERNAL_IO;
                if (read_exact(fd, data, total)) {
                    if (portable) {
                        RgdsPortableTrust ctx={data+length,total-length,trust+36,count};
                        result=PortRgds_ExternalRestore(data,length,page_size,trust+4,
                            ranges,count,rgds_external_authenticate_portable,&ctx);
                    } else {
                        result = PortRgds_ExternalRestore(data, length, page_size, trust + 4,
                            ranges, count, rgds_external_authenticate, trust + 36);
                    }
                }
                free(data);
            }
        }
    }
    close(fd);
    return result;
}

