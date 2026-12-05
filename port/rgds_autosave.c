#define _POSIX_C_SOURCE 200809L
#include "rgds_autosave.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/file.h>
#include <sys/stat.h>

#ifdef RGDS_AUTOSAVE_TESTING
static enum RgdsAutosaveTestFailure test_failure;
static unsigned test_failure_occurrence;
static int test_fail(enum RgdsAutosaveTestFailure point) {
    if (test_failure != point || !test_failure_occurrence) return 0;
    if (--test_failure_occurrence) return 0;
    test_failure = (enum RgdsAutosaveTestFailure)-1;
    return 1;
}
void rgds_autosave_test_fail(enum RgdsAutosaveTestFailure point, unsigned occurrence) {
    test_failure = point;
    test_failure_occurrence = occurrence ? occurrence : 1;
}
#else
#define test_fail(point) 0
#endif

static int create_temp(char *path) {
    return test_fail(RGDS_AUTOSAVE_FAIL_CREATE) ? -1 : mkstemp(path);
}
static size_t write_bytes(const void *data, size_t size, size_t count, FILE *out) {
    if (test_fail(RGDS_AUTOSAVE_FAIL_PARTIAL_WRITE)) {
        size_t partial = count ? count - 1 : 0;
        if (partial) (void)fwrite(data, size, partial, out);
        return partial;
    }
    return fwrite(data, size, count, out);
}
static int sync_file(int fd) {
    return test_fail(RGDS_AUTOSAVE_FAIL_FILE_FSYNC) ? -1 : fsync(fd);
}
static int rename_file(const char *from, const char *to) {
    return test_fail(RGDS_AUTOSAVE_FAIL_RENAME) ? -1 : rename(from, to);
}

void rgds_autosave_init(struct RgdsAutosaveState *st) {
    if (!st) return;
    memset(st, 0, sizeof *st);
}

int rgds_autosave_is_safe(const struct RgdsAutosaveGate *g) {
    if (!g || !g->enabled || !g->loaded_ok || !g->session_id) return 0;
    if (g->interval_seconds < 30 || g->interval_seconds > 3600) return 0;
    if (g->game_mode != 0 || g->file_num < 0 || g->file_num >= 3) return 0;
    if (!g->has_player || g->health <= 0) return 0;
    if (g->entrance_index < 0 || g->entrance_index >= 0xFFFF ||
        g->scene_id < 0 || g->scene_id > 0xFF) return 0;
    if (g->in_cutscene || g->in_transition || g->is_paused || g->in_dialogue || g->temp_state)
        return 0;
    return 1;
}

enum RgdsAutosaveReason rgds_autosave_tick(struct RgdsAutosaveState *st,
                                           const struct RgdsAutosaveGate *g,
                                           int event_pending,
                                           int exiting) {
    if (!st) return RGDS_AUTOSAVE_NONE;
    if (!g || !g->enabled || !g->loaded_ok || !g->session_id ||
        g->file_num < 0 || g->file_num >= 3) {
        rgds_autosave_init(st);
        return RGDS_AUTOSAVE_NONE;
    }
    if (st->session_id != g->session_id || st->file_num != g->file_num) {
        rgds_autosave_init(st);
        st->session_id = g->session_id;
        st->file_num = g->file_num;
    }
    /* No cached permission, even at exit. A pending attempt is synchronous:
     * its owner must report the actual persistence outcome before retrying. */
    if (!rgds_autosave_is_safe(g) || st->pending != RGDS_AUTOSAVE_NONE)
        return RGDS_AUTOSAVE_NONE;

    if (exiting) {
        if (!g->save_on_exit || st->exit_requested) return RGDS_AUTOSAVE_NONE;
        st->exit_requested = 1;
        return st->pending = RGDS_AUTOSAVE_EXIT;
    }
    if (event_pending) st->event_latched = 1;
    /* Bounded counters; changing interval must not wrap or save every tick. */
    if (st->ticks_since_save < 3600u * 20u) st->ticks_since_save++;
    if (st->retry_ticks && --st->retry_ticks) return RGDS_AUTOSAVE_NONE;
    if (st->event_latched && st->ticks_since_save >= RGDS_AUTOSAVE_COOLDOWN_TICKS)
        return st->pending = RGDS_AUTOSAVE_EVENT;
    if (st->ticks_since_save >= (uint64_t)g->interval_seconds * 20u)
        return st->pending = RGDS_AUTOSAVE_PERIODIC;
    return RGDS_AUTOSAVE_NONE;
}

int rgds_autosave_finish(struct RgdsAutosaveState *st, int committed) {
    if (!st || st->pending == RGDS_AUTOSAVE_NONE) return 0;
    st->pending = RGDS_AUTOSAVE_NONE;
    if (committed) {
        st->ticks_since_save = 0;
        st->event_latched = 0;
        st->retry_ticks = 0;
        if (st->total_saves != UINT64_MAX) st->total_saves++;
    } else {
        /* Do not count a failed attempt as a save or retry on every frame. */
        st->retry_ticks = RGDS_AUTOSAVE_COOLDOWN_TICKS;
    }
    return 1;
}

static int sync_parent(const char *path) {
    char parent[512];
    size_t len = strlen(path);
    if (len >= sizeof parent) return 0;
    memcpy(parent, path, len + 1);
    char *slash = strrchr(parent, '/');
    if (!slash) {
        strcpy(parent, ".");
    } else if (slash == parent) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    int fd = open(parent, O_RDONLY);
    if (fd < 0) return 0;
    int ok = !test_fail(RGDS_AUTOSAVE_FAIL_DIR_SYNC) && fsync(fd) == 0;
    if (close(fd) != 0) ok = 0;
    return ok;
}

/* Read only complete regular images. A failed read never mutates the caller's
 * SRAM; the original game's per-slot checksums are verified by its own loader. */
static int read_exact(const char *path, uint8_t *out, size_t len) {
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return errno==ENOENT?RGDS_SRAM_READ_NEW:RGDS_SRAM_READ_ERROR;
    struct stat st;
    if (fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<0||
        (uintmax_t)st.st_size!=(uintmax_t)len) {
        close(fd);
        return RGDS_SRAM_READ_ERROR;
    }
    FILE *f=fdopen(fd,"rb");
    if(!f){close(fd);return RGDS_SRAM_READ_ERROR;}
    int ok=fread(out,1,len,f)==len&&fgetc(f)==EOF&&!ferror(f);
    if(fclose(f))ok=0;
    return ok?RGDS_SRAM_READ_PRIMARY:RGDS_SRAM_READ_ERROR;
}

int rgds_sram_read_image(const char *path,const char *backup,uint8_t *out,size_t len) {
    if(!path||!backup||!out||!len||!strcmp(path,backup))return RGDS_SRAM_READ_ERROR;
    uint8_t *tmp=malloc(len);
    if(!tmp)return RGDS_SRAM_READ_ERROR;
    int primary=read_exact(path,tmp,len),result=primary;
    if(primary!=RGDS_SRAM_READ_PRIMARY){
        int old=read_exact(backup,tmp,len);
        if(old==RGDS_SRAM_READ_PRIMARY)result=RGDS_SRAM_READ_BACKUP;
        else if(primary==RGDS_SRAM_READ_NEW&&old==RGDS_SRAM_READ_NEW)
            result=RGDS_SRAM_READ_NEW;
        else result=RGDS_SRAM_READ_ERROR;
    }
    if(result==RGDS_SRAM_READ_PRIMARY||result==RGDS_SRAM_READ_BACKUP)memcpy(out,tmp,len);
    else if(result==RGDS_SRAM_READ_NEW)memset(out,0xFF,len);
    free(tmp);
    return result;
}

/* Same-directory temp + fsync + rename. A post-rename sync error is not the
 * same as a failed write: the complete new primary can already be visible. */
static int publish_image(const char *path,const uint8_t *image,size_t len) {
    char tmp[512];
    int n=snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",path);
    if(n<0||n>=(int)sizeof tmp)return RGDS_SRAM_NOT_PUBLISHED;
    int fd=create_temp(tmp);
    if(fd<0)return RGDS_SRAM_NOT_PUBLISHED;
    FILE *f=fdopen(fd,"wb");
    int ok=f!=NULL;
    if(f){
        if(write_bytes(image,1,len,f)!=len)ok=0;
        if(fflush(f)||sync_file(fd))ok=0;
        if(fclose(f))ok=0;
    }else close(fd);
    if(!ok||rename_file(tmp,path)){
        unlink(tmp);
        return RGDS_SRAM_NOT_PUBLISHED;
    }
    return sync_parent(path)?RGDS_SRAM_DURABLE:RGDS_SRAM_VISIBLE_UNSYNCED;
}

int rgds_sram_commit_image(const char *path,const char *backup,const uint8_t *image,size_t len) {
    if(!path||!backup||!image||!len||!strcmp(path,backup))return RGDS_SRAM_NOT_PUBLISHED;
    uint8_t *old=malloc(len);
    if(!old)return RGDS_SRAM_NOT_PUBLISHED;
    int primary=read_exact(path,old,len),ok=0;
    if(primary==RGDS_SRAM_READ_PRIMARY){
        if(!memcmp(old,image,len)){
            /* A retry after a post-publication failure must not replace the
             * previous backup with the new primary. */
            int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
            int synced=fd>=0&&sync_file(fd)==0;
            if(fd>=0&&close(fd))synced=0;
            free(old);
            return synced&&sync_parent(path)?RGDS_SRAM_DURABLE:RGDS_SRAM_VISIBLE_UNSYNCED;
        }
        ok=publish_image(backup,old,len)==RGDS_SRAM_DURABLE;
    }else{
        int previous=read_exact(backup,old,len);
        /* Preserve a recovered backup, never rotate a truncated primary
         * over it. A corrupt pair is a hard error, not a blank cartridge. */
        ok=previous==RGDS_SRAM_READ_PRIMARY||
            (primary==RGDS_SRAM_READ_NEW&&previous==RGDS_SRAM_READ_NEW);
    }
    free(old);
    return ok?publish_image(path,image,len):RGDS_SRAM_NOT_PUBLISHED;
}

/* The production game owns one writable SRAM session. Lock the stable inode
 * until process exit; do not unlink a lock file or break another owner. */
static int sram_lock=-1;
int PortRgds_SramLoad(void *image,unsigned len) {
    if(!image||len!=0x8000u)return RGDS_SRAM_READ_ERROR;
    if(sram_lock<0){
        int fd=open(".oot-native.sram.lock",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0)return RGDS_SRAM_READ_ERROR;
        if(flock(fd,LOCK_EX|LOCK_NB)){close(fd);return RGDS_SRAM_READ_ERROR;}
        sram_lock=fd;
    }
    return rgds_sram_read_image("oot-native.sram","oot-native.sram.bak",image,len);
}
int PortRgds_SramCommit(const void *image,unsigned len) {
    if(sram_lock<0||len!=0x8000u)return RGDS_SRAM_NOT_PUBLISHED;
    return rgds_sram_commit_image("oot-native.sram","oot-native.sram.bak",image,len);
}

/* Retained for older host fixtures; not the game's persistence route. */
int rgds_autosave_write_backup(const char *dir,const uint8_t *sram,size_t len) {
    if(!dir||!*dir||!sram||!len)return 0;
    char path[512],bak[512];
    int a=snprintf(path,sizeof path,"%s/oot-native.sram.auto",dir);
    int b=snprintf(bak,sizeof bak,"%s/oot-native.sram.auto.bak",dir);
    if(a<0||b<0||a>=(int)sizeof path||b>=(int)sizeof bak)return 0;
    return rgds_sram_commit_image(path,bak,sram,len)==RGDS_SRAM_DURABLE;
}
