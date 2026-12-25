#define _POSIX_C_SOURCE 200809L
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include "native_diag.h"
#include "runtime_audio.h"
#include <SDL.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *capture;
static uint64_t fake_now;
static unsigned pump_index;
static SDL_AudioDeviceID captured_device;
static uint32_t rng=0x13579bdfu;
static unsigned char block[6400u*4u];

/* Capture exactly the bytes handed to SDL, then forward to the real dummy
 * device. The capture is the observable queue-submission order. */
int __real_SDL_QueueAudio(SDL_AudioDeviceID, const void *, Uint32);
int __wrap_SDL_QueueAudio(SDL_AudioDeviceID dev,const void *data,Uint32 len){
    assert(capture);
    assert(fwrite(data,1,len,capture)==len);
    captured_device=dev;
    return __real_SDL_QueueAudio(dev,data,len);
}
void __real_SDL_PauseAudioDevice(SDL_AudioDeviceID,int);
void __wrap_SDL_PauseAudioDevice(SDL_AudioDeviceID dev,int pause){
    /* Keep dummy playback paused even when production marks it started;
     * deterministic queue depth, while real SDL still receives queued PCM. */
    __real_SDL_PauseAudioDevice(dev,pause?1:1);
}

uint64_t PortRgds_MonotonicNs(void){return fake_now;}
void rgds_diag_stage(enum RgdsDiagStage stage){(void)stage;}

static uint32_t next_rng(void){
    rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;
}
static int16_t clamp16(int32_t x){
    if(x>32767)return 32767;
    if(x< -32768)return -32768;
    return (int16_t)x;
}
static void fill(unsigned frames,unsigned kind,unsigned ordinal){
    for(unsigned i=0;i<frames;i++){
        int32_t l=0,r=0;
        if(kind==1){ /* integer triangle/saw hybrid, deterministic */
            uint32_t p=(ordinal*533u+i)*977u;
            l=(int32_t)(p&65535u)-32768;
            r=(int32_t)((p*3u+17011u)&65535u)-32768;
        }else if(kind==2){ /* PRNG with envelope and volume */
            int32_t env=(int32_t)((i*32767u)/(frames?frames:1u));
            int32_t volume=(int32_t)(ordinal%5u+1u)*4096;
            l=(int32_t)(next_rng()>>16)-32768;
            r=(int32_t)(next_rng()>>16)-32768;
            l=(l*env/32767)*volume/32768;
            r=(r*env/32767)*volume/32768;
        }
        ((int16_t *)block)[2u*i]=clamp16(l);
        ((int16_t *)block)[2u*i+1u]=clamp16(r);
    }
}

void Port3ds_PumpAudio(void){
    /* 20/30/60 Hz logical cadence inputs each drive the same deterministic
     * 60 Hz audio schedule; no wall clock participates in generation. */
    unsigned frames=(pump_index%3u==0u)?533u:((pump_index%3u==1u)?533u:534u);
    unsigned kind=pump_index%3u;
    fill(frames,kind,pump_index);
    Port3ds_AudioSubmitAi((const int16_t *)block,(int)frames);
    pump_index++;
}

int main(void){
    const char *out=getenv("P3_PCM_CAPTURE");
    assert(out&&*out);
    capture=fopen(out,"wb");assert(capture);
    assert(SDL_setenv("SDL_AUDIODRIVER","dummy",1)==0);
    Port3ds_AudioInit();assert(Port3ds_AudioReady());

    struct RgdsRuntimeAudio audio={0};
    rgds_runtime_audio_rebase(&audio,1000000000u);
    uint64_t due=audio.audio_due;
    for(unsigned rate_i=0;rate_i<3;rate_i++){
        unsigned hz=(unsigned[]){20u,30u,60u}[rate_i];
        unsigned steps=hz/10u;
        for(unsigned j=0;j<steps;j++){
            fake_now=due;
            rgds_runtime_audio_pump(&audio,fake_now,UINT64_MAX,1,
                                    rate_i*100u+j,1);
            due=audio.audio_due;
        }
    }
    /* Suspend/resume: pause, discard stale queued data, rebase clock, then
     * continue through the same real pump and submit path. */
    rgds_audio_set_paused(1);
    rgds_audio_resync();
    rgds_audio_set_paused(0);
    rgds_runtime_audio_rebase(&audio,due+5000000000u);
    due=audio.audio_due;
    for(unsigned j=0;j<2;j++){
        fake_now=due;
        rgds_runtime_audio_pump(&audio,fake_now,UINT64_MAX,0,1000u+j,0);
        due=audio.audio_due;
    }

    /* Deterministic cap/drop and explicit empty-queue/underrun path. */
    rgds_audio_set_paused(0);
    fill(6400u,2u,99u);
    Port3ds_AudioSubmitAi((const int16_t *)block,6400);
    Port3ds_AudioSubmitAi((const int16_t *)block,6401);
    assert(captured_device);
    SDL_ClearQueuedAudio(captured_device);
    fill(512u,1u,100u);
    Port3ds_AudioSubmitAi((const int16_t *)block,512);

    struct RgdsAudioStats s=rgds_audio_stats();
    struct RgdsAudioQueueWindow q=rgds_audio_take_queue_window();
    assert(fclose(capture)==0);capture=NULL;
    printf("frames_submitted=%llu frames_rejected=%llu resyncs=%llu underruns=%u drops=%u prime=%llu queue_observations=%llu pump_calls=%llu boundary=%llu wait=%llu skipped=%llu\n",
           (unsigned long long)s.submitted_frames,(unsigned long long)s.rejected_frames,
           (unsigned long long)s.resyncs,s.empty_queue_observations,s.rejected_submissions,
           (unsigned long long)s.prime_completions,(unsigned long long)q.samples,
           (unsigned long long)audio.audio_pumps,
           (unsigned long long)audio.audio_boundary_pumps,
           (unsigned long long)audio.audio_wait_pumps,
           (unsigned long long)audio.audio_opportunities_skipped);
    rgds_audio_close();
    return 0;
}
