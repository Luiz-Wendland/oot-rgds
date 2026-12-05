#ifndef RGDS_SAVESTATE_H
#define RGDS_SAVESTATE_H

#include <stddef.h>
#include <stdint.h>

#define RGDS_SAVESTATE_MAGIC 0x53534752u /* "RGSS" */
#define RGDS_SAVESTATE_VERSION 1u
#define RGDS_SAVESTATE_ARCH_ARM64 1u
#define RGDS_SAVESTATE_SLOTS 10
#define RGDS_SAVESTATE_AUTO_RESUME (-1)
#define RGDS_SAVESTATE_THUMB_W 160
#define RGDS_SAVESTATE_THUMB_H 120
#define RGDS_SAVESTATE_MAX_SAVE 65536u
#define RGDS_SAVESTATE_MAX_THUMB (RGDS_SAVESTATE_THUMB_W * RGDS_SAVESTATE_THUMB_H * 2u)

#ifndef RGDS_SAVESTATE_PROVEN
#define RGDS_SAVESTATE_PROVEN 0
#endif

enum RgdsSaveStateResult {
    RGDS_SS_OK = 0,
    RGDS_SS_CONFIRM_OVERWRITE = 1,
    RGDS_SS_ERR_NOT_FOUND = -1,
    RGDS_SS_ERR_IO = -2,
    RGDS_SS_ERR_FORMAT = -3,
    RGDS_SS_ERR_VERSION = -4,
    RGDS_SS_ERR_ARCH = -5,
    RGDS_SS_ERR_BUILD_MISMATCH = -6,
    RGDS_SS_ERR_CORRUPT = -7,
    RGDS_SS_ERR_ARG = -8
};

struct RgdsSaveStateAnchor {
    uint8_t file_num;
    uint32_t entrance_index;
    uint16_t scene_id;
    uint16_t room_id;
    int32_t player_x;
    int32_t player_y;
    int32_t player_z;
    int16_t player_yaw;
    int16_t health;
    uint32_t day_time;
};

struct RgdsSaveStateHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t arch;
    uint8_t ptr_size;
    uint8_t endian;
    uint8_t file_num;
    uint8_t has_thumb;
    uint8_t runtime_id[32];
    uint64_t timestamp_utc;
    uint32_t entrance_index;
    uint16_t scene_id;
    uint16_t room_id;
    int32_t player_x;
    int32_t player_y;
    int32_t player_z;
    int16_t player_yaw;
    int16_t health;
    uint32_t day_time;
    uint32_t save_len;
    uint16_t thumb_w;
    uint16_t thumb_h;
    uint32_t thumb_len;
    uint32_t payload_crc32;
    uint32_t header_crc32;
};

struct RgdsSaveStateManager {
    int active_quick_slot;
    int pending_overwrite_slot;
};

int rgds_savestate_slots_exposed(void);
void rgds_savestate_manager_init(struct RgdsSaveStateManager *mgr);
uint32_t rgds_savestate_crc32(const void *data, size_t len);

void rgds_savestate_make_thumbnail_rgb565(const uint8_t *rgba, int src_w, int src_h,
                                          uint16_t *dst, int dst_w, int dst_h);

enum RgdsSaveStateResult rgds_savestate_save(
    const char *dir, int slot, const uint8_t runtime_id[32],
    const struct RgdsSaveStateAnchor *anchor,
    const uint8_t *save_bytes, uint32_t save_len,
    const uint16_t *thumb_rgb565, uint16_t thumb_w, uint16_t thumb_h,
    int confirm_overwrite, struct RgdsSaveStateManager *mgr);

enum RgdsSaveStateResult rgds_savestate_load(
    const char *dir, int slot, const uint8_t expected_runtime_id[32],
    struct RgdsSaveStateHeader *out_header,
    uint8_t *out_save, uint32_t max_save,
    uint16_t *out_thumb, uint32_t max_thumb_bytes);

enum RgdsSaveStateResult rgds_savestate_probe(
    const char *dir, int slot, const uint8_t expected_runtime_id[32],
    struct RgdsSaveStateHeader *out_header);

enum RgdsSaveStateResult rgds_savestate_quick_save(
    const char *dir, struct RgdsSaveStateManager *mgr, const uint8_t runtime_id[32],
    const struct RgdsSaveStateAnchor *anchor,
    const uint8_t *save_bytes, uint32_t save_len,
    const uint16_t *thumb_rgb565, uint16_t thumb_w, uint16_t thumb_h,
    int confirm_overwrite);

enum RgdsSaveStateResult rgds_savestate_quick_load(
    const char *dir, const struct RgdsSaveStateManager *mgr,
    const uint8_t expected_runtime_id[32],
    struct RgdsSaveStateHeader *out_header,
    uint8_t *out_save, uint32_t max_save);

#endif
