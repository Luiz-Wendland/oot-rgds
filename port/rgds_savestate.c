#define _POSIX_C_SOURCE 200809L
#include "rgds_savestate.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int rgds_savestate_slots_exposed(void) {
    return RGDS_SAVESTATE_PROVEN != 0;
}

void rgds_savestate_manager_init(struct RgdsSaveStateManager *mgr) {
    if (!mgr) return;
    mgr->active_quick_slot = 0;
    mgr->pending_overwrite_slot = -2;
}

uint32_t rgds_savestate_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static uint32_t crc32_update(uint32_t crc, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

void rgds_savestate_make_thumbnail_rgb565(const uint8_t *rgba, int src_w, int src_h,
                                          uint16_t *dst, int dst_w, int dst_h) {
    if (!rgba || !dst || src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return;
    for (int y = 0; y < dst_h; y++) {
        int sy = (y * src_h) / dst_h;
        for (int x = 0; x < dst_w; x++) {
            int sx = (x * src_w) / dst_w;
            const uint8_t *px = rgba + ((size_t)sy * (size_t)src_w + (size_t)sx) * 4u;
            uint16_t r = (uint16_t)(px[0] >> 3);
            uint16_t g = (uint16_t)(px[1] >> 2);
            uint16_t b = (uint16_t)(px[2] >> 3);
            dst[(size_t)y * (size_t)dst_w + (size_t)x] = (uint16_t)((r << 11) | (g << 5) | b);
        }
    }
}

static int slot_path(const char *dir, int slot, char *out, size_t cap) {
    if (!dir || !*dir) return 0;
    if (slot == RGDS_SAVESTATE_AUTO_RESUME) {
        return snprintf(out, cap, "%s/auto_resume.rgss", dir) < (int)cap;
    }
    if (slot >= 0 && slot < RGDS_SAVESTATE_SLOTS) {
        return snprintf(out, cap, "%s/slot_%02d.rgss", dir, slot) < (int)cap;
    }
    return 0;
}

static uint32_t header_crc(const struct RgdsSaveStateHeader *h) {
    return rgds_savestate_crc32(h, offsetof(struct RgdsSaveStateHeader, header_crc32));
}

static enum RgdsSaveStateResult validate_header(const struct RgdsSaveStateHeader *h,
                                                const uint8_t expected_runtime_id[32]) {
    if (h->magic != RGDS_SAVESTATE_MAGIC) return RGDS_SS_ERR_FORMAT;
    if (h->version != RGDS_SAVESTATE_VERSION) return RGDS_SS_ERR_VERSION;
    if (h->arch != RGDS_SAVESTATE_ARCH_ARM64 || h->ptr_size != 8u || h->endian != 1u)
        return RGDS_SS_ERR_ARCH;
    if (h->header_crc32 != header_crc(h)) return RGDS_SS_ERR_CORRUPT;
    if (expected_runtime_id && memcmp(h->runtime_id, expected_runtime_id, 32) != 0)
        return RGDS_SS_ERR_BUILD_MISMATCH;
    if (h->file_num >= 3) return RGDS_SS_ERR_CORRUPT;
    if (h->save_len == 0 || h->save_len > RGDS_SAVESTATE_MAX_SAVE) return RGDS_SS_ERR_CORRUPT;
    if (h->has_thumb > 1) return RGDS_SS_ERR_CORRUPT;
    if (h->has_thumb) {
        if (h->thumb_w == 0 || h->thumb_h == 0 ||
            h->thumb_w > RGDS_SAVESTATE_THUMB_W || h->thumb_h > RGDS_SAVESTATE_THUMB_H ||
            (uint32_t)h->thumb_w * (uint32_t)h->thumb_h * 2u != h->thumb_len ||
            h->thumb_len > RGDS_SAVESTATE_MAX_THUMB)
            return RGDS_SS_ERR_CORRUPT;
    } else if (h->thumb_len != 0 || h->thumb_w != 0 || h->thumb_h != 0) {
        return RGDS_SS_ERR_CORRUPT;
    }
    return RGDS_SS_OK;
}

enum RgdsSaveStateResult rgds_savestate_save(
    const char *dir, int slot, const uint8_t runtime_id[32],
    const struct RgdsSaveStateAnchor *anchor,
    const uint8_t *save_bytes, uint32_t save_len,
    const uint16_t *thumb_rgb565, uint16_t thumb_w, uint16_t thumb_h,
    int confirm_overwrite, struct RgdsSaveStateManager *mgr) {
    char path[512], tmp[512];
    if (!slot_path(dir, slot, path, sizeof path) || !runtime_id || !anchor ||
        !save_bytes || save_len == 0 || save_len > RGDS_SAVESTATE_MAX_SAVE ||
        anchor->file_num >= 3) {
        return RGDS_SS_ERR_ARG;
    }
    uint32_t thumb_len = 0;
    uint8_t has_thumb = 0;
    if (thumb_rgb565 ? (!thumb_w || !thumb_h) : (thumb_w || thumb_h)) return RGDS_SS_ERR_ARG;
    if (thumb_rgb565) {
        if (thumb_w > RGDS_SAVESTATE_THUMB_W || thumb_h > RGDS_SAVESTATE_THUMB_H) return RGDS_SS_ERR_ARG;
        uint64_t tbytes = (uint64_t)thumb_w * (uint64_t)thumb_h * 2u;
        if (tbytes > RGDS_SAVESTATE_MAX_THUMB) return RGDS_SS_ERR_ARG;
        thumb_len = (uint32_t)tbytes;
        has_thumb = 1;
    }

    struct stat st;
    if (slot >= 0 && stat(path, &st) == 0 && !confirm_overwrite) {
        if (mgr) mgr->pending_overwrite_slot = slot;
        return RGDS_SS_CONFIRM_OVERWRITE;
    }

    if (snprintf(tmp, sizeof tmp, "%s.tmp.XXXXXX", path) >= (int)sizeof tmp)
        return RGDS_SS_ERR_ARG;

    struct RgdsSaveStateHeader hdr;
    memset(&hdr, 0, sizeof hdr);
    hdr.magic = RGDS_SAVESTATE_MAGIC;
    hdr.version = RGDS_SAVESTATE_VERSION;
    hdr.arch = RGDS_SAVESTATE_ARCH_ARM64;
    hdr.ptr_size = 8u;
    hdr.endian = 1u;
    hdr.file_num = anchor->file_num;
    hdr.has_thumb = has_thumb;
    memcpy(hdr.runtime_id, runtime_id, 32);
    hdr.timestamp_utc = (uint64_t)time(NULL);
    hdr.entrance_index = anchor->entrance_index;
    hdr.scene_id = anchor->scene_id;
    hdr.room_id = anchor->room_id;
    hdr.player_x = anchor->player_x;
    hdr.player_y = anchor->player_y;
    hdr.player_z = anchor->player_z;
    hdr.player_yaw = anchor->player_yaw;
    hdr.health = anchor->health;
    hdr.day_time = anchor->day_time;
    hdr.save_len = save_len;
    hdr.thumb_w = has_thumb ? thumb_w : 0;
    hdr.thumb_h = has_thumb ? thumb_h : 0;
    hdr.thumb_len = thumb_len;
    uint32_t pcrc = rgds_savestate_crc32(save_bytes, save_len);
    if (has_thumb) pcrc = crc32_update(pcrc, thumb_rgb565, thumb_len);
    hdr.payload_crc32 = pcrc;
    hdr.header_crc32 = header_crc(&hdr);

    int fd = mkstemp(tmp);
    if (fd < 0) return RGDS_SS_ERR_IO;
    FILE *f = fdopen(fd, "wb");
    int ok = f != NULL;
    if (f) {
        if (fwrite(&hdr, sizeof hdr, 1, f) != 1) ok = 0;
        if (ok && fwrite(save_bytes, 1, save_len, f) != save_len) ok = 0;
        if (ok && has_thumb && fwrite(thumb_rgb565, 1, thumb_len, f) != thumb_len) ok = 0;
        if (ok && (fflush(f) || fsync(fd))) ok = 0;
        if (fclose(f)) ok = 0;
    } else {
        close(fd);
    }
    if (ok && rename(tmp, path)) ok = 0;
    if (!ok) {
        unlink(tmp);
        return RGDS_SS_ERR_IO;
    }
    if (mgr && mgr->pending_overwrite_slot == slot) mgr->pending_overwrite_slot = -2;
    return RGDS_SS_OK;
}

enum RgdsSaveStateResult rgds_savestate_probe(
    const char *dir, int slot, const uint8_t expected_runtime_id[32],
    struct RgdsSaveStateHeader *out_header) {
    char path[512];
    if (!slot_path(dir, slot, path, sizeof path) || !out_header) return RGDS_SS_ERR_ARG;
    FILE *f = fopen(path, "rb");
    if (!f) return errno == ENOENT ? RGDS_SS_ERR_NOT_FOUND : RGDS_SS_ERR_IO;
    struct RgdsSaveStateHeader hdr;
    size_t n = fread(&hdr, 1, sizeof hdr, f);
    fclose(f);
    if (n != sizeof hdr) return RGDS_SS_ERR_FORMAT;
    enum RgdsSaveStateResult r = validate_header(&hdr, expected_runtime_id);
    if (r == RGDS_SS_OK) *out_header = hdr;
    return r;
}

enum RgdsSaveStateResult rgds_savestate_load(
    const char *dir, int slot, const uint8_t expected_runtime_id[32],
    struct RgdsSaveStateHeader *out_header,
    uint8_t *out_save, uint32_t max_save,
    uint16_t *out_thumb, uint32_t max_thumb_bytes) {
    char path[512];
    if (!slot_path(dir, slot, path, sizeof path) || !out_header || !out_save || !expected_runtime_id)
        return RGDS_SS_ERR_ARG;
    FILE *f = fopen(path, "rb");
    if (!f) return errno == ENOENT ? RGDS_SS_ERR_NOT_FOUND : RGDS_SS_ERR_IO;

    struct stat st;
    if (fstat(fileno(f), &st) != 0) {
        fclose(f);
        return RGDS_SS_ERR_IO;
    }
    struct RgdsSaveStateHeader hdr;
    if (fread(&hdr, 1, sizeof hdr, f) != sizeof hdr) {
        fclose(f);
        return RGDS_SS_ERR_FORMAT;
    }
    enum RgdsSaveStateResult r = validate_header(&hdr, expected_runtime_id);
    if (r != RGDS_SS_OK) {
        fclose(f);
        return r;
    }
    uint64_t expected_size = (uint64_t)sizeof hdr + hdr.save_len + hdr.thumb_len;
    if (st.st_size < 0 || (uint64_t)st.st_size != expected_size) {
        fclose(f);
        return RGDS_SS_ERR_CORRUPT;
    }
    if (hdr.save_len > max_save || (hdr.has_thumb && out_thumb && max_thumb_bytes < hdr.thumb_len)) {
        fclose(f);
        return RGDS_SS_ERR_ARG;
    }

    uint8_t *save_tmp = malloc(hdr.save_len);
    uint16_t *thumb_tmp = hdr.has_thumb ? malloc(hdr.thumb_len) : NULL;
    if (!save_tmp || (hdr.has_thumb && !thumb_tmp)) {
        free(save_tmp);
        free(thumb_tmp);
        fclose(f);
        return RGDS_SS_ERR_IO;
    }
    int read_ok = fread(save_tmp, 1, hdr.save_len, f) == hdr.save_len;
    if (read_ok && hdr.has_thumb)
        read_ok = fread(thumb_tmp, 1, hdr.thumb_len, f) == hdr.thumb_len;
    fclose(f);
    if (!read_ok) {
        free(save_tmp);
        free(thumb_tmp);
        return RGDS_SS_ERR_CORRUPT;
    }

    uint32_t pcrc = rgds_savestate_crc32(save_tmp, hdr.save_len);
    if (hdr.has_thumb) pcrc = crc32_update(pcrc, thumb_tmp, hdr.thumb_len);
    if (pcrc != hdr.payload_crc32) {
        free(save_tmp);
        free(thumb_tmp);
        return RGDS_SS_ERR_CORRUPT;
    }

    *out_header = hdr;
    memcpy(out_save, save_tmp, hdr.save_len);
    if (hdr.has_thumb && out_thumb && max_thumb_bytes >= hdr.thumb_len)
        memcpy(out_thumb, thumb_tmp, hdr.thumb_len);
    free(save_tmp);
    free(thumb_tmp);
    return RGDS_SS_OK;
}

enum RgdsSaveStateResult rgds_savestate_quick_save(
    const char *dir, struct RgdsSaveStateManager *mgr, const uint8_t runtime_id[32],
    const struct RgdsSaveStateAnchor *anchor,
    const uint8_t *save_bytes, uint32_t save_len,
    const uint16_t *thumb_rgb565, uint16_t thumb_w, uint16_t thumb_h,
    int confirm_overwrite) {
    if (!mgr) return RGDS_SS_ERR_ARG;
    return rgds_savestate_save(dir, mgr->active_quick_slot, runtime_id, anchor,
                               save_bytes, save_len, thumb_rgb565, thumb_w, thumb_h,
                               confirm_overwrite, mgr);
}

enum RgdsSaveStateResult rgds_savestate_quick_load(
    const char *dir, const struct RgdsSaveStateManager *mgr,
    const uint8_t expected_runtime_id[32],
    struct RgdsSaveStateHeader *out_header,
    uint8_t *out_save, uint32_t max_save) {
    if (!mgr) return RGDS_SS_ERR_ARG;
    return rgds_savestate_load(dir, mgr->active_quick_slot, expected_runtime_id,
                               out_header, out_save, max_save, NULL, 0);
}
