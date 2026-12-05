#define _GNU_SOURCE
#include "native_diag.h"
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <ucontext.h>

static volatile sig_atomic_t stage,tick;
static unsigned char alt_stack[65536] __attribute__((aligned(16)));
void rgds_diag_stage(enum RgdsDiagStage value){stage=(sig_atomic_t)value;}
void rgds_diag_tick(unsigned value){tick=(sig_atomic_t)(value&0x7fffffffu);}
static char *literal(char *p,const char *s){while(*s)*p++=*s++;return p;}
static char *hex(char *p,uintptr_t x){
    static const char digits[]="0123456789abcdef";
    *p++='0';*p++='x';
    for(int i=(int)(sizeof x*8)-4;i>=0;i-=4)*p++=digits[(x>>i)&15];
    return p;
}
static void crash(int sig,siginfo_t *info,void *raw){
    char buf[384],*p=buf;
    ucontext_t *u=raw;
    uintptr_t pc=0,lr=0,sp=0;
#if defined(__aarch64__)
    if(u){pc=u->uc_mcontext.pc;lr=u->uc_mcontext.regs[30];sp=u->uc_mcontext.sp;}
#elif defined(__x86_64__)
    if(u){pc=u->uc_mcontext.gregs[REG_RIP];sp=u->uc_mcontext.gregs[REG_RSP];}
#else
    (void)u;
#endif
    p=literal(p,"[native-crash] signal=");p=hex(p,(unsigned)sig);
    p=literal(p," code=");p=hex(p,(unsigned)(info?info->si_code:0));
    p=literal(p," address=");p=hex(p,(uintptr_t)(info?info->si_addr:0));
    p=literal(p," pc=");p=hex(p,pc);
    p=literal(p," lr=");p=hex(p,lr);
    p=literal(p," sp=");p=hex(p,sp);
    p=literal(p," stage=");p=hex(p,(unsigned)stage);
    p=literal(p," logic=");p=hex(p,(unsigned)tick);*p++='\n';
    (void)write(STDERR_FILENO,buf,(size_t)(p-buf));
    _exit(128+sig);
}
int rgds_diag_install(void){
    stack_t stack={.ss_sp=alt_stack,.ss_size=sizeof alt_stack};
    struct sigaction sa={0};
    const int signals[]={SIGSEGV,SIGBUS,SIGILL,SIGFPE,SIGABRT,SIGTRAP};
    if(sigaltstack(&stack,0))return 0;
    sa.sa_sigaction=crash;sa.sa_flags=SA_SIGINFO|SA_ONSTACK|SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    for(unsigned i=0;i<sizeof signals/sizeof signals[0];i++)if(sigaction(signals[i],&sa,0))return 0;
    return 1;
}

/* Retail scene invariants must not depend on debug ASSERT. */
void PortRgds_SceneFault(const char *reason,uintptr_t a,uintptr_t b){
    fprintf(stderr,"[native-scene] %s a=0x%llx b=0x%llx\n",reason,(unsigned long long)a,(unsigned long long)b);
    abort();
}
