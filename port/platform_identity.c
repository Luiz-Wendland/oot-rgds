#include "platform_identity.h"
#include "banana_physical_input.h"

#include <stdio.h>
#include <string.h>

static int read_file(void *context, const char *path, char *value, size_t capacity)
{
    (void)context;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(value, 1, capacity - 1, f);
    int ok = !ferror(f);
    fclose(f);
    value[n] = 0;
    value[strcspn(value, "\r\n")] = 0;
    return ok && n > 0;
}

int rgds_identity_detect(RgdsIdentityRead read, void *context)
{
    char value[4096];
    int board;
    if (!read) return RGDS_BOARD_UNKNOWN;
    if (read(context, "/etc/banana/board", value, sizeof value) &&
        (board = rgds_board_from_token(value)) != RGDS_BOARD_UNKNOWN)
        return board;
    if (read(context, "/proc/device-tree/model", value, sizeof value) &&
        (board = rgds_board_from_model(value)) != RGDS_BOARD_UNKNOWN)
        return board;
    if (read(context, "/sys/firmware/devicetree/base/model", value, sizeof value) &&
        (board = rgds_board_from_model(value)) != RGDS_BOARD_UNKNOWN)
        return board;
    if (read(context, "/proc/cmdline", value, sizeof value))
        return rgds_board_from_cmdline(value);
    return RGDS_BOARD_UNKNOWN;
}

int rgds_identity_firmware_ok(RgdsIdentityRead read, void *context, int board)
{
    char value[64];
    return read && read(context, "/etc/banana/version", value, sizeof value) &&
        (!strcmp(value, "0.6.0") || !strncmp(value, "0.6.0.", 6)) &&
        board != RGDS_BOARD_UNKNOWN;
}

int rgds_platform_identity_detect(void)
{
    return rgds_identity_detect(read_file, NULL);
}

int rgds_platform_identity_firmware_ok(int board)
{
    return rgds_identity_firmware_ok(read_file, NULL, board);
}
