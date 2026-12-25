#define _POSIX_C_SOURCE 200809L
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include <SDL.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

extern void rgds_p3_audio_telemetry_reload(void);

static long file_size(const char *path){
    struct stat st;return stat(path,&st)==0?(long)st.st_size:0;
}
static void capture_start(const char *path,int *saved_fd,int *fd_out){
    fflush(stderr);
    *saved_fd=dup(STDERR_FILENO);assert(*saved_fd>=0);
    int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0600);assert(fd>=0);
    assert(dup2(fd,STDERR_FILENO)>=0);*fd_out=fd;
}
static void capture_finish(int saved_fd,int fd){
    fflush(stderr);dup2(saved_fd,STDERR_FILENO);close(saved_fd);close(fd);
}
int main(void){
    setenv("SDL_AUDIODRIVER","dummy",1);
    unsetenv("RGDS_P3_TELEMETRY");unsetenv("RGDS_P3_PROFILE");unsetenv("RGDS_INPUT_TRACE");
    rgds_p3_audio_telemetry_reload();
    int16_t pcm[512*2]={0};
    static int16_t big[6400*2]={0};
    pcm[0]=-32768;pcm[3]=123;
    Port3ds_AudioSubmitAi(pcm,512);
    struct RgdsAudioSignalStats s=rgds_audio_signal_stats();
    assert(s.generated.frames==512&&s.generated.nonzero_frames==2);
    assert(s.generated.left_peak==32768&&s.generated.right_peak==123);
    assert(s.unavailable_frames==512);
    Port3ds_AudioInit();
    assert(Port3ds_AudioReady());
    memset(pcm,0,sizeof pcm);
    Port3ds_AudioSubmitAi(pcm,512);
    s=rgds_audio_signal_stats();
    assert(s.generated.frames==512&&s.queued.frames==512);
    assert(s.generated.nonzero_frames==0&&s.queued.nonzero_frames==0);
    uint64_t submitted=rgds_audio_stats().submitted_frames;
    unsigned resyncs=rgds_audio_stats().resyncs;
    /* Gate off: PCM scan and signal logs stop; queueing and counters do not. */
    setenv("RGDS_P3_TELEMETRY","0",1);
    rgds_p3_audio_telemetry_reload();
    pcm[0]=-32768;pcm[1]=1;pcm[3]=-2345;
    char logfile[]="/tmp/p3-audio-off-XXXXXX";
    int lf=mkstemp(logfile);assert(lf>=0);close(lf);
    int saved,fd;
    big[0]=-32768;big[1]=1;big[3]=-2345;
    capture_start(logfile,&saved,&fd);
    for(int i=0;i<6;i++){rgds_audio_resync();Port3ds_AudioSubmitAi(big,6400);}
    capture_finish(saved,fd);
    assert(file_size(logfile)==0);
    s=rgds_audio_signal_stats();
    assert(s.generated.frames==512&&s.queued.frames==512);
    struct RgdsAudioStats st=rgds_audio_stats();
    assert(st.submitted_frames>submitted&&st.resyncs==resyncs+6);
    assert(rgds_audio_observe_queue()==0);
    assert(rgds_audio_take_queue_window().samples==0);
    /* Oversize rejection remains measured without inspecting bytes. */
    uint64_t rejected_before=rgds_audio_stats().rejected_frames;
    Port3ds_AudioSubmitAi(pcm,6401);
    s=rgds_audio_signal_stats();
    assert(s.uninspected_oversize_frames==6401);
    assert(rgds_audio_stats().rejected_frames==rejected_before+6401);
    /* Re-enabling restores the existing scalar signal path and trace read. */
    setenv("RGDS_P3_TELEMETRY","1",1);
    rgds_p3_audio_telemetry_reload();
    int16_t small[512*2]={0};small[0]=-32768;small[1]=1;small[3]=-2345;
    rgds_audio_resync();
    Port3ds_AudioSubmitAi(small,512);
    Port3ds_AudioSubmitAi(small,512);
    s=rgds_audio_signal_stats();
    assert(s.generated.frames==512+1024&&s.queued.frames==512+1024);
    assert(s.generated.left_peak==32768&&s.generated.right_peak==2345);
    assert(rgds_audio_observe_queue()==0);
    assert(rgds_audio_take_queue_window().samples==1);
    rgds_audio_close();
    puts("PASS: RGDS_P3_TELEMETRY=0 skips PCM scan/log while preserving SDL queueing, counters and signal schema on re-enable");
    return 0;
}
