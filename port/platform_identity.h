#ifndef RGDS_PLATFORM_IDENTITY_H
#define RGDS_PLATFORM_IDENTITY_H

#include <stddef.h>

/* A reader returns nonzero only for a nonempty, NUL-terminated value.
 * Paths and precedence mirror BananaOS 0.6.x. No SDL or game dependency. */
typedef int (*RgdsIdentityRead)(void *context, const char *path,
                                char *value, size_t capacity);

int rgds_identity_detect(RgdsIdentityRead read, void *context);
/* Known firmware family and board only; does not certify device support. */
int rgds_identity_firmware_ok(RgdsIdentityRead read, void *context, int board);

/* Production filesystem adapters. The renderer and gameplay never call these. */
int rgds_platform_identity_detect(void);
int rgds_platform_identity_firmware_ok(int board);

#endif
