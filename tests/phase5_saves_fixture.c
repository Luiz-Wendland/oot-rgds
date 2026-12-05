#define _POSIX_C_SOURCE 200809L
#include "rgds_autosave.h"
#include "rgds_savestate.h"
#include "rgds_settings.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void test_autosave(const char *dir, const char *executable) {
    struct RgdsAutosaveState st;
    rgds_autosave_init(&st);

    struct RgdsAutosaveGate g = {
        .enabled = 0,
        .game_mode = 0,
        .file_num = 0,
        .has_player = 1,
        .loaded_ok = 1,
        .health = 48,
        .entrance_index = 0x00BB,
        .scene_id = 0x55,
        .session_id = 1,
        .interval_seconds = 120,
        .save_on_exit = 1,
    };

    /* Vanilla preserved when disabled */
    assert(!rgds_autosave_is_safe(&g));
    assert(rgds_autosave_tick(&st, &g, 1, 1) == RGDS_AUTOSAVE_NONE);

    g.enabled = 1;
    assert(rgds_autosave_is_safe(&g));

    /* Unsafe states must never save */
    g.health = 0; assert(!rgds_autosave_is_safe(&g)); g.health = 48;
    g.in_cutscene = 1; assert(!rgds_autosave_is_safe(&g)); g.in_cutscene = 0;
    g.in_transition = 1; assert(!rgds_autosave_is_safe(&g)); g.in_transition = 0;
    g.is_paused = 1; assert(!rgds_autosave_is_safe(&g)); g.is_paused = 0;
    g.in_dialogue = 1; assert(!rgds_autosave_is_safe(&g)); g.in_dialogue = 0;
    g.temp_state = 1; assert(!rgds_autosave_is_safe(&g)); g.temp_state = 0;
    g.loaded_ok = 0; assert(!rgds_autosave_is_safe(&g)); g.loaded_ok = 1;
    g.file_num = 3; assert(!rgds_autosave_is_safe(&g)); g.file_num = 0;
    g.game_mode = 1; assert(!rgds_autosave_is_safe(&g)); g.game_mode = 0;
    g.has_player = 0; assert(!rgds_autosave_is_safe(&g)); g.has_player = 1;

    /* Every trigger, including exit, must use the complete current gate.
     * In particular, prior safe state must never be used as a fallback. */
    for (int gate = 0; gate < 11; gate++) {
        struct RgdsAutosaveGate unsafe = g;
        switch (gate) {
        case 0: unsafe.loaded_ok = 0; break;
        case 1: unsafe.game_mode = 1; break;
        case 2: unsafe.file_num = 3; break;
        case 3: unsafe.has_player = 0; break;
        case 4: unsafe.health = 0; break;
        case 5: unsafe.entrance_index = 0xFFFFu; break;
        case 6: unsafe.in_cutscene = 1; break;
        case 7: unsafe.in_transition = 1; break;
        case 8: unsafe.is_paused = 1; break;
        case 9: unsafe.in_dialogue = 1; break;
        case 10: unsafe.temp_state = 1; break;
        }

        struct RgdsAutosaveState periodic;
        rgds_autosave_init(&periodic);
        for (unsigned i = 0; i < RGDS_AUTOSAVE_PERIOD_TICKS; i++)
            assert(rgds_autosave_tick(&periodic, &unsafe, 0, 0) == RGDS_AUTOSAVE_NONE);
        periodic.ticks_since_save = RGDS_AUTOSAVE_COOLDOWN_TICKS;
        assert(rgds_autosave_tick(&periodic, &unsafe, 1, 0) == RGDS_AUTOSAVE_NONE);

        struct RgdsAutosaveState exit;
        rgds_autosave_init(&exit);
        assert(rgds_autosave_tick(&exit, &g, 0, 0) == RGDS_AUTOSAVE_NONE);
        assert(rgds_autosave_tick(&exit, &unsafe, 0, 1) == RGDS_AUTOSAVE_NONE);
        assert(exit.total_saves == 0);
    }

    /* Event cooldown + periodic + exit triggers */
    for (unsigned i = 0; i < RGDS_AUTOSAVE_COOLDOWN_TICKS - 1; i++) {
        assert(rgds_autosave_tick(&st, &g, 1, 0) == RGDS_AUTOSAVE_NONE);
    }
    assert(rgds_autosave_tick(&st, &g, 1, 0) == RGDS_AUTOSAVE_EVENT);
    assert(rgds_autosave_finish(&st, 1));
    for (unsigned i = 0; i < RGDS_AUTOSAVE_PERIOD_TICKS - 1; i++) {
        assert(rgds_autosave_tick(&st, &g, 0, 0) == RGDS_AUTOSAVE_NONE);
    }
    assert(rgds_autosave_tick(&st, &g, 0, 0) == RGDS_AUTOSAVE_PERIODIC);
    assert(rgds_autosave_finish(&st, 1));
    assert(rgds_autosave_tick(&st, &g, 0, 1) == RGDS_AUTOSAVE_EXIT);
    assert(rgds_autosave_finish(&st, 1));

    /* Never save on exit during death */
    g.health = 0;
    assert(rgds_autosave_tick(&st, &g, 0, 1) == RGDS_AUTOSAVE_NONE);

    /* Backup write & rotation */
    uint8_t sram1[64], sram2[64], sram3[64], chk[64];
    memset(sram1, 0xA1, sizeof sram1);
    memset(sram2, 0xB2, sizeof sram2);
    memset(sram3, 0xC3, sizeof sram3);
    assert(rgds_autosave_write_backup(dir, sram1, sizeof sram1));
    assert(rgds_autosave_write_backup(dir, sram2, sizeof sram2));

    char p_auto[256], p_bak[256];
    snprintf(p_auto, sizeof p_auto, "%s/oot-native.sram.auto", dir);
    snprintf(p_bak, sizeof p_bak, "%s/oot-native.sram.auto.bak", dir);
    FILE *f = fopen(p_auto, "rb");
    assert(f && fread(chk, 1, sizeof chk, f) == sizeof chk);
    fclose(f);
    assert(memcmp(chk, sram2, sizeof sram2) == 0);
    f = fopen(p_bak, "rb");
    assert(f && fread(chk, 1, sizeof chk, f) == sizeof chk);
    fclose(f);
    assert(memcmp(chk, sram1, sizeof sram1) == 0);

    /* Force rotation to fail (bak path is a directory). The current
     * autosave remains byte-identical; after the failure is removed, a fresh
     * call, equivalent to retry after process restart, commits successfully. */
    assert(unlink(p_bak) == 0);
    assert(mkdir(p_bak, 0700) == 0);
    assert(!rgds_autosave_write_backup(dir, sram3, sizeof sram3));
    f = fopen(p_auto, "rb");
    assert(f && fread(chk, 1, sizeof chk, f) == sizeof chk);
    fclose(f);
    assert(memcmp(chk, sram2, sizeof sram2) == 0);
    assert(rmdir(p_bak) == 0);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        execlp(executable, executable, "--retry", dir, (char *)NULL);
        _exit(127);
    }
    int status = 0;
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    f = fopen(p_auto, "rb");
    assert(f && fread(chk, 1, sizeof chk, f) == sizeof chk);
    fclose(f);
    assert(memcmp(chk, sram3, sizeof sram3) == 0);
    f = fopen(p_bak, "rb");
    assert(f && fread(chk, 1, sizeof chk, f) == sizeof chk);
    fclose(f);
    assert(memcmp(chk, sram2, sizeof sram2) == 0);
    unlink(p_auto);
    unlink(p_bak);
}

static void test_savestate(const char *dir) {
    assert(!rgds_savestate_slots_exposed());

    struct RgdsSaveStateManager mgr;
    rgds_savestate_manager_init(&mgr);

    uint8_t runtime_id[32], other_id[32];
    for (int i = 0; i < 32; i++) {
        runtime_id[i] = (uint8_t)(0x10 + i);
        other_id[i] = (uint8_t)(0x80 + i);
    }

    struct RgdsSaveStateAnchor anchor = {
        .file_num = 1,
        .entrance_index = 0x00BB,
        .scene_id = 0x55,
        .room_id = 2,
        .player_x = 1234,
        .player_y = 56,
        .player_z = -789,
        .player_yaw = 16384,
        .health = 64,
        .day_time = 0x8000u,
    };

    uint8_t save_in[256];
    for (size_t i = 0; i < sizeof save_in; i++) save_in[i] = (uint8_t)(i ^ 0x5A);

    uint8_t rgba[8 * 8 * 4];
    for (size_t i = 0; i < sizeof rgba; i++) rgba[i] = (uint8_t)(i & 0xFF);
    uint16_t thumb_in[4 * 4];
    rgds_savestate_make_thumbnail_rgb565(rgba, 8, 8, thumb_in, 4, 4);

    /* Quick save + overwrite confirmation */
    assert(rgds_savestate_quick_save(dir, &mgr, runtime_id, &anchor, save_in, sizeof save_in,
                                     thumb_in, 4, 4, 0) == RGDS_SS_OK);
    assert(rgds_savestate_quick_save(dir, &mgr, runtime_id, &anchor, save_in, sizeof save_in,
                                     thumb_in, 4, 4, 0) == RGDS_SS_CONFIRM_OVERWRITE);
    assert(mgr.pending_overwrite_slot == 0);
    assert(rgds_savestate_quick_save(dir, &mgr, runtime_id, &anchor, save_in, sizeof save_in,
                                     thumb_in, 4, 4, 1) == RGDS_SS_OK);
    assert(mgr.pending_overwrite_slot == -2);

    /* Quick load & thumbnail verification */
    struct RgdsSaveStateHeader hdr;
    uint8_t save_out[256];
    uint16_t thumb_out[4 * 4];
    assert(rgds_savestate_load(dir, 0, runtime_id, &hdr, save_out, sizeof save_out,
                               thumb_out, sizeof thumb_out) == RGDS_SS_OK);
    assert(hdr.entrance_index == anchor.entrance_index && hdr.scene_id == anchor.scene_id);
    assert(hdr.player_x == anchor.player_x && hdr.health == anchor.health);
    assert(memcmp(save_in, save_out, sizeof save_in) == 0);
    assert(memcmp(thumb_in, thumb_out, sizeof thumb_in) == 0);
    /* Malformed dimensions and undersized outputs must never be silently
     * accepted. A failed load must not publish partially decoded state. */
    memset(save_out, 0xA5, sizeof save_out);
    memset(thumb_out, 0xA5, sizeof thumb_out);
    assert(rgds_savestate_load(dir, 0, runtime_id, &hdr, save_out, sizeof save_out,
                               thumb_out, 2) == RGDS_SS_ERR_ARG);
    for (size_t i = 0; i < sizeof save_out; i++) assert(save_out[i] == 0xA5);
    assert(rgds_savestate_load(dir, 0, NULL, &hdr, save_out, sizeof save_out,
                               NULL, 0) == RGDS_SS_ERR_ARG);
    assert(rgds_savestate_save(dir, 0, runtime_id, &anchor, save_in, sizeof save_in,
                               thumb_in, 161, 1, 1, &mgr) == RGDS_SS_ERR_ARG);
    assert(rgds_savestate_save(dir, 0, runtime_id, &anchor, save_in, sizeof save_in,
                               NULL, 1, 1, 1, &mgr) == RGDS_SS_ERR_ARG);


    /* Auto-resume slot */
    assert(rgds_savestate_save(dir, RGDS_SAVESTATE_AUTO_RESUME, runtime_id, &anchor,
                               save_in, sizeof save_in, NULL, 0, 0, 1, &mgr) == RGDS_SS_OK);
    assert(rgds_savestate_probe(dir, RGDS_SAVESTATE_AUTO_RESUME, runtime_id, &hdr) == RGDS_SS_OK);
    assert(!hdr.has_thumb);

    /* Build mismatch rejection without touching out buffer */
    memset(save_out, 0xCC, sizeof save_out);
    assert(rgds_savestate_quick_load(dir, &mgr, other_id, &hdr, save_out, sizeof save_out) ==
           RGDS_SS_ERR_BUILD_MISMATCH);
    assert(save_out[0] == 0xCC);

    /* Corrupt payload rejection */
    char p_slot[256];
    snprintf(p_slot, sizeof p_slot, "%s/slot_00.rgss", dir);
    FILE *f = fopen(p_slot, "r+b");
    assert(f && fseek(f, -1, SEEK_END) == 0);
    int ch = fgetc(f);
    assert(ch != EOF && fseek(f, -1, SEEK_END) == 0);
    fputc(ch ^ 0xFF, f);
    fclose(f);
    assert(rgds_savestate_quick_load(dir, &mgr, runtime_id, &hdr, save_out, sizeof save_out) ==
           RGDS_SS_ERR_CORRUPT);

    unlink(p_slot);
    snprintf(p_slot, sizeof p_slot, "%s/auto_resume.rgss", dir);
    unlink(p_slot);
}

static int retry_child(const char *dir) {
    char path[256];
    uint8_t check[64], old[64], next[64];
    memset(old, 0xB2, sizeof old);
    memset(next, 0xC3, sizeof next);
    snprintf(path, sizeof path, "%s/oot-native.sram.auto", dir);
    FILE *f = fopen(path, "rb");
    if (!f || fread(check, 1, sizeof check, f) != sizeof check) return 1;
    fclose(f);
    if (memcmp(check, old, sizeof check)) return 2;
    if (!rgds_autosave_write_backup(dir, next, sizeof next)) return 3;
    f = fopen(path, "rb");
    if (!f || fread(check, 1, sizeof check, f) != sizeof check) return 4;
    fclose(f);
    if (memcmp(check, next, sizeof check)) return 5;
    snprintf(path, sizeof path, "%s/oot-native.sram.auto.bak", dir);
    f = fopen(path, "rb");
    if (!f || fread(check, 1, sizeof check, f) != sizeof check) return 6;
    fclose(f);
    return memcmp(check, old, sizeof check) ? 7 : 0;
}

static void test_transaction_failures(void) {
    for (int point = RGDS_AUTOSAVE_FAIL_CREATE;
         point <= RGDS_AUTOSAVE_FAIL_DIR_SYNC; point++) {
        char dir[] = "/tmp/rgds-save-fault-XXXXXX";
        assert(mkdtemp(dir));
        uint8_t old[64], next[64], check[64];
        memset(old, 0x4D, sizeof old);
        memset(next, 0xE2, sizeof next);
        assert(rgds_autosave_write_backup(dir, old, sizeof old));
        rgds_autosave_test_fail((enum RgdsAutosaveTestFailure)point, 1);
        assert(!rgds_autosave_write_backup(dir, next, sizeof next));
        char path[256];
        snprintf(path, sizeof path, "%s/oot-native.sram.auto", dir);
        FILE *f = fopen(path, "rb");
        assert(f && fread(check, 1, sizeof check, f) == sizeof check);
        fclose(f);
        assert(memcmp(check, old, sizeof check) == 0);
        snprintf(path, sizeof path, "%s/oot-native.sram.auto.bak", dir);
        unlink(path);
        snprintf(path, sizeof path, "%s/oot-native.sram.auto", dir);
        unlink(path);
        assert(rmdir(dir) == 0);
    }

    /* A directory-sync failure after publication may report failure with the
     * new primary visible, but the durable backup must still be the old one. */
    char dir[] = "/tmp/rgds-save-postsync-XXXXXX";
    assert(mkdtemp(dir));
    uint8_t old[64], next[64], check[64];
    memset(old, 0x31, sizeof old);
    memset(next, 0x72, sizeof next);
    assert(rgds_autosave_write_backup(dir, old, sizeof old));
    rgds_autosave_test_fail(RGDS_AUTOSAVE_FAIL_DIR_SYNC, 2);
    assert(!rgds_autosave_write_backup(dir, next, sizeof next));
    char path[256];
    snprintf(path, sizeof path, "%s/oot-native.sram.auto.bak", dir);
    FILE *f = fopen(path, "rb");
    assert(f && fread(check, 1, sizeof check, f) == sizeof check);
    fclose(f);
    assert(memcmp(check, old, sizeof check) == 0);
    snprintf(path, sizeof path, "%s/oot-native.sram.auto", dir);
    unlink(path);
    snprintf(path, sizeof path, "%s/oot-native.sram.auto.bak", dir);
    unlink(path);
    assert(rmdir(dir) == 0);
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--retry")) return retry_child(argv[2]);
    assert(argc == 1);
    char dir[] = "/tmp/rgds-phase5-XXXXXX";
    assert(mkdtemp(dir));
    assert(rgds_settings_get(RGDS_AUTOSAVE) == 0);
    test_transaction_failures();
    test_autosave(dir, "build/phase5_saves_fixture");
    test_savestate(dir);
    assert(rmdir(dir) == 0);
    puts("phase5 saves regression: pass");
    return 0;
}
