#define _POSIX_C_SOURCE 200809L
#include "rgds_autosave.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#define N 32768u
static uint8_t old[N], next[N], got[N];
static void expect(const char *p,const char *b,int status,const uint8_t *bytes) {
    memset(got,0xCC,sizeof got);
    assert(rgds_sram_read_image(p,b,got,sizeof got)==status);
    assert(!memcmp(got,bytes,sizeof got));
}
static void write_short(const char *path){
    FILE *f=fopen(path,"wb");
    assert(f&&fputc(1,f)==1&&!fclose(f));
}
int main(void){
    char dir[]="/tmp/rgds-sram-store-XXXXXX";
    assert(mkdtemp(dir)&&!chdir(dir));
    const char *p="oot-native.sram",*b="oot-native.sram.bak";
    memset(old,0xFF,N);expect(p,b,RGDS_SRAM_READ_NEW,old);
    memset(old,0xA5,N);memset(next,0x67,N);
    assert(rgds_sram_commit_image(p,b,old,N)==RGDS_SRAM_DURABLE);
    for(int point=RGDS_AUTOSAVE_FAIL_CREATE;point<=RGDS_AUTOSAVE_FAIL_DIR_SYNC;point++){
        rgds_autosave_test_fail((enum RgdsAutosaveTestFailure)point,1);
        assert(rgds_sram_commit_image(p,b,next,N)==RGDS_SRAM_NOT_PUBLISHED);
        expect(p,b,RGDS_SRAM_READ_PRIMARY,old);
    }
    rgds_autosave_test_fail(RGDS_AUTOSAVE_FAIL_DIR_SYNC,2);
    assert(rgds_sram_commit_image(p,b,next,N)==RGDS_SRAM_VISIBLE_UNSYNCED);
    expect(p,b,RGDS_SRAM_READ_PRIMARY,next);
    expect(b,p,RGDS_SRAM_READ_PRIMARY,old);
    assert(rgds_sram_commit_image(p,b,next,N)==RGDS_SRAM_DURABLE);
    expect(b,p,RGDS_SRAM_READ_PRIMARY,old); /* retry must not destroy recovery */
    write_short(p);
    expect(p,b,RGDS_SRAM_READ_BACKUP,old);
    assert(rgds_sram_commit_image(p,b,next,N)==RGDS_SRAM_DURABLE);
    expect(b,p,RGDS_SRAM_READ_PRIMARY,old);
    write_short(p);write_short(b);
    memset(got,0xCC,N);
    assert(rgds_sram_read_image(p,b,got,N)==RGDS_SRAM_READ_ERROR);
    for(unsigned i=0;i<N;i++)assert(got[i]==0xCC);
    assert(rgds_sram_commit_image(p,b,next,N)==RGDS_SRAM_NOT_PUBLISHED);
    assert(!unlink(p)&&!unlink(b));
    /* Exercise the actual production lock/load/commit wrappers in an isolated
     * working directory. An independent process owns the lock first. */
    int ready[2],release[2];assert(!pipe(ready)&&!pipe(release));
    pid_t child=fork();assert(child>=0);
    if(child==0){
        close(ready[0]);close(release[1]);
        assert(PortRgds_SramLoad(got,N)==RGDS_SRAM_READ_NEW);
        assert(write(ready[1],"R",1)==1);
        char ch;assert(read(release[0],&ch,1)==1);
        _exit(0);
    }
    close(ready[1]);close(release[0]);
    char ch;assert(read(ready[0],&ch,1)==1);close(ready[0]);
    memset(got,0xCC,N);
    assert(PortRgds_SramLoad(got,N)==RGDS_SRAM_READ_ERROR);
    assert(PortRgds_SramCommit(next,N)==RGDS_SRAM_NOT_PUBLISHED);
    for(unsigned i=0;i<N;i++)assert(got[i]==0xCC);
    assert(write(release[1],"X",1)==1);close(release[1]);
    int status;assert(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    assert(PortRgds_SramLoad(got,N)==RGDS_SRAM_READ_NEW);
    for(unsigned i=0;i<N;i++)old[i]=(uint8_t)(i/4096);
    memcpy(next,old,N);memset(next+4096,0x81,4096);
    assert(PortRgds_SramCommit(old,N)==RGDS_SRAM_DURABLE);
    assert(PortRgds_SramCommit(next,N)==RGDS_SRAM_DURABLE);
    assert(PortRgds_SramLoad(got,N)==RGDS_SRAM_READ_PRIMARY);
    assert(!memcmp(got,next,N));
    expect(b,p,RGDS_SRAM_READ_PRIMARY,old);
    assert(!unlink(p)&&!unlink(b)&&!unlink(".oot-native.sram.lock")&&!chdir("/")&&!rmdir(dir));
    puts("canonical SRAM store: failures, backup recovery, retry PASS");
    return 0;
}
