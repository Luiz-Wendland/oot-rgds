#include "ultra64.h"
#include "ultra64/abi.h"
#include <string.h>

static Acmd commands[8] __attribute__((aligned(8)));
static s16 left[8],right[8],out[16];
static unsigned bad_tasks,operand_faults;
extern void PortAudio_RunTask(OSTask*);
extern int sPortAudioUcodeEnable;
static int range(u32 addr,u32 bytes,const void *ptr,u32 span){
    uintptr_t b=(uintptr_t)ptr;
    return (uintptr_t)addr>=b&&(uintptr_t)addr-b<=span&&bytes<=span-((uintptr_t)addr-b);
}
int PortRgds_AudioRangeOk(u32 addr,u32 bytes){
    return range(addr,bytes,commands,sizeof commands)||
           range(addr,bytes,left,sizeof left)||range(addr,bytes,right,sizeof right)||
           range(addr,bytes,out,sizeof out);
}
void PortRgds_BadAudioTask(const char *reason,uintptr_t addr,u32 bytes){
    (void)reason;(void)addr;(void)bytes;bad_tasks++;
}
void PortDbgX(const char *label,unsigned val){
    (void)label;(void)val;operand_faults++;
}
#define CHECK(c,n) do{if(!(c))return n;}while(0)
int main(void){
    OSTask task;
    unsigned i;
    memset(&task,0,sizeof task);
    CHECK(sizeof(Acmd)==8,1);
    for(i=0;i<8;i++){left[i]=(s16)(-1000-(int)i*317);right[i]=(s16)(1200+(int)i*193);}
    aLoadBuffer(commands+0,left,0x100,16);
    aLoadBuffer(commands+1,right,0x200,16);
    aInterleave(commands+2,0x300,0x100,0x200,16);
    aSaveBuffer(commands+3,0x300,out,32);
    task.t.type=M_AUDTASK;task.t.data_ptr=(u64*)commands;task.t.data_size=4*sizeof(Acmd);
    PortAudio_RunTask(&task);
    CHECK(!bad_tasks&&!operand_faults,2);
    for(i=0;i<8;i++)CHECK(out[2*i]==left[i]&&out[2*i+1]==right[i],3);
    memset(out,0x5a,sizeof out);
    task.t.data_size=4*sizeof(Acmd)-1;
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==1&&out[0]==0x5a5a,4);
    task.t.data_size=8193*sizeof(Acmd);
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==2&&out[0]==0x5a5a,5);
    task.t.data_size=4*sizeof(Acmd);
    task.t.data_ptr=(u64*)((u8*)commands+1);
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==3&&out[0]==0x5a5a,6);
    task.t.data_ptr=(u64*)((uintptr_t)commands+0x100000000ULL);
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==4&&out[0]==0x5a5a,7);
    task.t.data_ptr=(u64*)(commands+6);
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==5&&out[0]==0x5a5a,8);
    task.t.data_ptr=(u64*)commands;task.t.type=M_GFXTASK;
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==6&&out[0]==0x5a5a,9);
    task.t.type=M_AUDTASK;
    aLoadBuffer(commands+0,0x10000000u,0x100,16);
    PortAudio_RunTask(&task);
    CHECK(bad_tasks==6&&operand_faults==1,10);
    for(i=0;i<8;i++)CHECK(out[2*i]==0&&out[2*i+1]==right[i],11);
    /* Valid task with an invalid sample retains the donor's silence
       fallback; malformed command streams never execute partially. */
    sPortAudioUcodeEnable=0;
    PortAudio_RunTask(0);
    CHECK(bad_tasks==6,12);
    return 0;
}
