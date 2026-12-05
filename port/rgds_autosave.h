#ifndef RGDS_AUTOSAVE_H
#define RGDS_AUTOSAVE_H

#include <stddef.h>
#include <stdint.h>

#define RGDS_AUTOSAVE_PERIOD_TICKS 2400u /* 120s at 20 Hz logic */
#define RGDS_AUTOSAVE_COOLDOWN_TICKS 100u /* 5s minimum between event saves */

enum RgdsAutosaveReason {
    RGDS_AUTOSAVE_NONE = 0,
    RGDS_AUTOSAVE_PERIODIC = 1,
    RGDS_AUTOSAVE_EVENT = 2,
    RGDS_AUTOSAVE_EXIT = 3
};

struct RgdsAutosaveGate {
    uint8_t enabled;
    int32_t game_mode;     /* 0 == GAMEMODE_NORMAL; do not truncate donor s32 */
    int32_t file_num;      /* 0..2 valid */
    uint8_t has_player;
    uint8_t in_cutscene;
    uint8_t in_transition;
    uint8_t is_paused;
    uint8_t in_dialogue;
    uint8_t temp_state;    /* minigame / temporary override */
    uint8_t loaded_ok;     /* valid ZELDAZ header & play_serial > 0 */
    int16_t health;
    int32_t entrance_index;
    int32_t scene_id;
    uint32_t session_id;  /* stable for a loaded file, not a frame counter */
    unsigned interval_seconds; /* 30..3600, at 20 Hz */
    uint8_t save_on_exit;
};

struct RgdsAutosaveState {
    uint64_t ticks_since_save;
    uint64_t total_saves;
    uint32_t session_id;
    int32_t file_num;
    unsigned retry_ticks;
    enum RgdsAutosaveReason pending;
    uint8_t event_latched;
    uint8_t exit_requested;
};

void rgds_autosave_init(struct RgdsAutosaveState *st);
int rgds_autosave_is_safe(const struct RgdsAutosaveGate *g);
enum RgdsAutosaveReason rgds_autosave_tick(struct RgdsAutosaveState *st,
                                           const struct RgdsAutosaveGate *g,
                                           int event_pending,
                                           int exiting);
/* Complete each granted attempt on the game owner thread. Failure does not
 * increment total_saves or consume a pending event. */
int rgds_autosave_finish(struct RgdsAutosaveState *st, int committed);
int rgds_autosave_write_backup(const char *dir, const uint8_t *sram, size_t len);

/* Canonical native SRAM file contract; never use a separate .auto image for
 * game progress. Return 2 only when the complete new file is visible but
 * directory durability is not confirmed. The previous valid backup remains. */
enum RgdsSramReadResult {
    RGDS_SRAM_READ_ERROR=-1, RGDS_SRAM_READ_NEW=0,
    RGDS_SRAM_READ_PRIMARY=1, RGDS_SRAM_READ_BACKUP=2
};
enum RgdsSramCommitResult {
    RGDS_SRAM_NOT_PUBLISHED=0, RGDS_SRAM_DURABLE=1,
    RGDS_SRAM_VISIBLE_UNSYNCED=2
};
int rgds_sram_read_image(const char *path, const char *backup, uint8_t *out, size_t len);
int rgds_sram_commit_image(const char *path, const char *backup, const uint8_t *image, size_t len);
/* Narrow C ABI for the freestanding donor's DMA shim. cwd is fixed by main;
 * acquire an exclusive lifetime lock before reading or writing SRAM. */
int PortRgds_SramLoad(void *image, unsigned len);
int PortRgds_SramCommit(const void *image, unsigned len);

#ifdef RGDS_AUTOSAVE_TESTING
enum RgdsAutosaveTestFailure {
    RGDS_AUTOSAVE_FAIL_CREATE,
    RGDS_AUTOSAVE_FAIL_PARTIAL_WRITE,
    RGDS_AUTOSAVE_FAIL_FILE_FSYNC,
    RGDS_AUTOSAVE_FAIL_RENAME,
    RGDS_AUTOSAVE_FAIL_DIR_SYNC
};
void rgds_autosave_test_fail(enum RgdsAutosaveTestFailure point, unsigned occurrence);
#endif

#endif
