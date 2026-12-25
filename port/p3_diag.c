#define _GNU_SOURCE
#include "p3_diag.h"
#include "p3_gate.h"
#include "frame_clock.h"
#include "runtime_audio.h"
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

int gRgdsP3DiagEnabled=0;

/* Local decimal parsers: avoid glibc 2.38 __isoc23_strtoll/strtoull redirects
 * pulled in by _GNU_SOURCE on newer toolchains; keep baseline GLIBC_2.34. */
static unsigned long long p3_strtoull(const char *nptr,char **endptr,int base){
    const char *s=nptr;
    while(isspace((unsigned char)*s))s++;
    if(base!=10||!isdigit((unsigned char)*s)){if(endptr)*endptr=(char*)nptr;return 0;}
    unsigned long long v=0;
    while(isdigit((unsigned char)*s)){
        unsigned d=(unsigned)(*s-'0');
        if(v>(~0ULL-d)/10ULL){errno=ERANGE;while(isdigit((unsigned char)*s))s++;if(endptr)*endptr=(char*)s;return ~0ULL;}
        v=v*10ULL+d;s++;
    }
    if(endptr)*endptr=(char*)s;
    return v;
}
static long long p3_strtoll(const char *nptr,char **endptr,int base){
    const char *s=nptr;
    while(isspace((unsigned char)*s))s++;
    int neg=0;
    if(*s=='+'||*s=='-'){neg=(*s=='-');s++;}
    if(base!=10||!isdigit((unsigned char)*s)){if(endptr)*endptr=(char*)nptr;return 0;}
    unsigned long long limit=neg?(1ULL<<63):((1ULL<<63)-1ULL),v=0;
    while(isdigit((unsigned char)*s)){
        unsigned d=(unsigned)(*s-'0');
        if(v>(limit-d)/10ULL){errno=ERANGE;while(isdigit((unsigned char)*s))s++;if(endptr)*endptr=(char*)s;return neg?(-(long long)(~0ULL>>1)-1):(long long)(~0ULL>>1);}
        v=v*10ULL+d;s++;
    }
    if(endptr)*endptr=(char*)s;
    if(neg&&v==(1ULL<<63))return (-9223372036854775807LL-1LL);
    return neg?-(long long)v:(long long)v;
}

#define P3_PATH 768
#define P3_NAME 64
#define P3_SESSION_PATH (P3_PATH + 512)
#define P3_JSONBUF 4096

struct P3File {
    FILE *f;
    char path[P3_PATH+64];
    char name[32];
    uint64_t bytes,limit,rotations;
    int truncated,write_failed,opened;
};
struct P3PerfPrev {
    int valid;
    uint64_t logic,canonical,interpolated,swaps,dropped,late_updates,failed,suppressed;
    uint64_t late_interm,rejected,budget,exp_before,exp_after,owner_skips;
    uint64_t owner_int_interm,owner_int_canon,hidden,fallbacks;
    uint64_t record_ns,draw_ns,wait_ns,swap_ns,audio_boundary_ns,owner_boundary_ns;
    uint64_t draw_deadline,swap_deadline,swap_late_ns,overrun_updates,overrun_ns;
};
struct P3Engine {
    int valid,frag_ok,tiler_ok;
    uint64_t client,frag_ns,tiler_ns;
    int total_ok,res_ok,active_ok,shared_ok,purge_ok;
    uint64_t total,resident,active,shared,purgeable;
};
struct P3SavedSignal {
    int installed;
    struct sigaction old;
};
/* Build metadata is kept as fixed strings to avoid heap in the owner path. */
static struct {
    int active;
    char dir[P3_PATH];
    char session_id[P3_NAME];
    char requested_profile[64],effective_profile[64];
    int telemetry_enabled;
    uint64_t start_mono_ns,start_wall_sec;
    char start_utc[32];
    uint64_t file_limit,session_limit,total_bytes,recovered_count,pruned_count;
    unsigned max_sessions;
    int session_truncated,telemetry_override;
    struct P3File performance,presentation,audio,gpu,system;
    FILE *errors_f;
    int errors_fd;
    uint64_t errors_bytes,errors_count;
    struct P3PerfPrev perf_prev;
    struct RgdsAudioSignalStats sig_prev;
    int have_sig_prev;
    int have_system_sample;
    uint64_t last_system_ns,prev_proc_ns,sys_prev_mono;
    int have_prev_proc;
    uint64_t prev_cpu_total,prev_cpu_busy;
    int have_prev_cpu;
    struct P3Engine prev_engine;
    uint64_t prev_engine_ns;
    int have_prev_engine;
    char gpu_cur_path[P3_PATH],gpu_max_path[P3_PATH],gpu_prof_path[P3_PATH];
    char cpu_temp_path[P3_PATH],gpu_temp_path[P3_PATH];
    char cpu_sensor[32],gpu_sensor[32];
    char build_identity[512];
    char native_commit[80],source_sha256[80],donor_commit[80],donor_diff[80],plan_sha256[80];
    char backend_req[64],backend_eff[64],backend_fallback[96],renderer[128];
    int desktop,have_platform;
    int window_w,window_h,drawable_w,drawable_h,panel_w,panel_h,stacked_4_3;
    int have_mode;
    unsigned target_hz,fps_preset_requested;
    int res_requested,res_effective,mode_w,mode_h,overlay_mode,budget_admission,audio_first;
    unsigned update_count,pose_events,present_events,discard_events,hidden_events;
    unsigned audio_pumps,audio_windows,system_samples,gpu_samples,event_count;
    uint64_t audio_cum_pumps,audio_cum_pump_ns,audio_cum_pump_peak,audio_cum_gap_peak;
    uint64_t audio_cum_opp_skipped,audio_cum_deadline,audio_cum_boundary,audio_cum_wait;
    uint64_t audio_cum_late_peak;
    uint64_t last_update_id,last_frame_id,last_pose,last_swap_id;
    unsigned crash_stage,crash_update;
    struct P3SavedSignal saved[8];
    int crash_installed;
} g;

static const int crash_signals[]={SIGSEGV,SIGBUS,SIGILL,SIGFPE,SIGABRT,SIGTRAP};
#define CRASH_SIGNAL_COUNT (sizeof crash_signals/sizeof crash_signals[0])

static uint64_t mono_ns(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)||t.tv_sec<0)return 0;
    return (uint64_t)t.tv_sec*1000000000ULL+(uint64_t)t.tv_nsec;
}
static void utc_now(char *out,size_t cap){
    time_t now=time(NULL);struct tm tm;
    if(now<0||!gmtime_r(&now,&tm)||strftime(out,cap,"%Y-%m-%dT%H:%M:%SZ",&tm)==0)
        snprintf(out,cap,"unavailable");
}
static void copy_str(char *dst,size_t cap,const char *src){
    if(!dst||!cap)return;
    if(!src){dst[0]=0;return;}
    size_t n=strlen(src);if(n>=cap)n=cap-1;
    memcpy(dst,src,n);dst[n]=0;
}
static void json_string(FILE *f,const char *s){
    fputc('"',f);
    if(s)for(const unsigned char *p=(const unsigned char*)s;*p;p++){
        switch(*p){
        case '"':fputs("\\\"",f);break;
        case '\\':fputs("\\\\",f);break;
        case '\n':fputs("\\n",f);break;
        case '\r':fputs("\\r",f);break;
        case '\t':fputs("\\t",f);break;
        default:
            if(*p<0x20)fprintf(f,"\\u%04x",(unsigned)*p);
            else fputc(*p,f);
        }
    }
    fputc('"',f);
}
static void json_opt_string(FILE *f,const char *s){
    if(s&&*s)json_string(f,s);else fputs("null",f);
}
static void json_opt_u64(FILE *f,int valid,uint64_t v){
    if(valid)fprintf(f,"%llu",(unsigned long long)v);else fputs("null",f);
}
static int path_join(char *out,size_t cap,const char *a,const char *b){
    int n=snprintf(out,cap,"%s/%s",a,b);
    return n>0&&(size_t)n<cap;
}
static int mkdir_p(const char *path){
    char tmp[P3_PATH];
    if(!path||!*path)return 0;
    if(strlen(path)>=sizeof tmp)return 0;
    strcpy(tmp,path);
    size_t len=strlen(tmp);
    while(len>1&&tmp[len-1]=='/')tmp[--len]=0;
    for(char *p=tmp+1;*p;p++){
        if(*p!='/')continue;
        *p=0;
        if(mkdir(tmp,0700)&&errno!=EEXIST)return 0;
        *p='/';
    }
    if(mkdir(tmp,0700)&&errno!=EEXIST)return 0;
    struct stat st;
    return stat(tmp,&st)==0&&S_ISDIR(st.st_mode);
}
static int parse_env_u64(const char *name,uint64_t def,uint64_t lo,uint64_t hi){
    const char *v=getenv(name);
    if(!v||!*v)return (int)def;
    errno=0;char *end=NULL;unsigned long long n=p3_strtoull(v,&end,10);
    if(errno||end==v||*end||n<lo||n>hi)return (int)def;
    return (int)n;
}
static void append_error(const char *message){
    if(!g.active||!g.errors_f||g.errors_fd<0)return;
    uint64_t now=mono_ns();
    char line[1024];
    int n=snprintf(line,sizeof line,"mono_ns=%llu [p3-diag] %s\n",
                   (unsigned long long)now,message?message:"error");
    if(n<=0)return;
    if((size_t)n>=sizeof line)n=(int)sizeof line-1;
    if(g.errors_bytes+(uint64_t)n>g.file_limit&&g.errors_bytes>0){
        fflush(g.errors_f);fclose(g.errors_f);g.errors_f=NULL;g.errors_fd=-1;
        char path[P3_PATH+32];snprintf(path,sizeof path,"%s/errors.log",g.dir);
        char oldpath[P3_PATH+40];snprintf(oldpath,sizeof oldpath,"%s/errors.log.1",g.dir);
        if(rename(path,oldpath)!=0)unlink(oldpath),(void)rename(path,oldpath);
        g.errors_f=fopen(path,"a");
        if(g.errors_f){g.errors_fd=fileno(g.errors_f);setvbuf(g.errors_f,NULL,_IONBF,0);}
        g.errors_bytes=0;
    }
    if(g.errors_f){
        (void)fwrite(line,1,(size_t)n,g.errors_f);
        (void)fflush(g.errors_f);
        g.errors_bytes+=(uint64_t)n;
    }
    g.errors_count++;
}
static void init_file(struct P3File *d){
    memset(d,0,sizeof *d);
    d->limit=RGDS_P3_DIAG_DEFAULT_FILE_LIMIT;
}
static int open_file(struct P3File *d,const char *name,uint64_t limit){
    init_file(d);
    copy_str(d->name,sizeof d->name,name);
    if(!path_join(d->path,sizeof d->path,g.dir,name))return 0;
    d->limit=limit;
    d->f=fopen(d->path,"w");
    if(!d->f)return 0;
    (void)setvbuf(d->f,NULL,_IOFBF,32768);
    d->opened=1;
    return 1;
}
static void rotate_file(struct P3File *d){
    if(!d->opened)return;
    if(d->f){fflush(d->f);fclose(d->f);d->f=NULL;}
    char old[P3_PATH+72];
    if(snprintf(old,sizeof old,"%s.1",d->path)>=(int)sizeof old)return;
    if(rename(d->path,old)!=0){
        unlink(old);
        if(rename(d->path,old)!=0)return;
    }
    d->f=fopen(d->path,"w");
    if(!d->f){d->truncated=1;return;}
    (void)setvbuf(d->f,NULL,_IOFBF,32768);
    d->bytes=0;d->rotations++;
}
static void write_file(struct P3File *d,const char *line,size_t len){
    if(!d->f||d->truncated||d->write_failed||!len)return;
    if(g.total_bytes+(uint64_t)len>g.session_limit){
        d->truncated=1;g.session_truncated=1;return;
    }
    if(d->bytes&&d->bytes+(uint64_t)len>d->limit){
        rotate_file(d);
        if(!d->f||d->truncated)return;
    }
    if(fwrite(line,1,len,d->f)!=len){d->write_failed=1;return;}
    d->bytes+=(uint64_t)len;
    g.total_bytes+=(uint64_t)len;
}
static void write_line(struct P3File *d,const char *line,int n){
    if(n<=0)return;
    write_file(d,line,(size_t)n);
}
static FILE *doc_open(const char *name,char *tmp,size_t tmpcap,char *final,size_t finalcap){
    if(snprintf(tmp,tmpcap,"%s/.%s.tmp",g.dir,name)>=(int)tmpcap)return NULL;
    if(snprintf(final,finalcap,"%s/%s",g.dir,name)>=(int)finalcap)return NULL;
    FILE *f=fopen(tmp,"w");
    if(f)(void)setvbuf(f,NULL,_IOFBF,16384);
    return f;
}
static void doc_close(FILE *f,const char *tmp,const char *final){
    if(!f)return;
    if(fclose(f)!=0){unlink(tmp);return;}
    if(rename(tmp,final)!=0)unlink(tmp);
}
static const char *build_value(const char *identity,const char *key,char *out,size_t cap){
    out[0]=0;
    if(!identity||!key)return out;
    size_t klen=strlen(key);
    const char *p=identity;
    while((p=strstr(p,key))!=NULL){
        int start_ok=(p==identity||p[-1]==' ');
        if(!start_ok){p+=klen;continue;}
        if(p[klen]!='='){p+=klen;continue;}
        const char *v=p+klen+1;
        const char *e=v;while(*e&&*e!=' ')e++;
        size_t n=(size_t)(e-v);
        if(n>=cap)n=cap-1;
        memcpy(out,v,n);out[n]=0;
        return out;
    }
    return out;
}
static void extract_identity(void){
    char tmp[80];
    if(build_value(g.build_identity,"native",tmp,sizeof tmp)&&!strcmp(tmp,"archive"))
        g.native_commit[0]=0;else copy_str(g.native_commit,sizeof g.native_commit,tmp);
    build_value(g.build_identity,"source_sha256",g.source_sha256,sizeof g.source_sha256);
    build_value(g.build_identity,"donor",g.donor_commit,sizeof g.donor_commit);
    build_value(g.build_identity,"donor_diff_sha256",g.donor_diff,sizeof g.donor_diff);
    build_value(g.build_identity,"plan_sha256",g.plan_sha256,sizeof g.plan_sha256);
}
static const char *build_id(void){
    if(g.native_commit[0])return g.native_commit;
    if(g.source_sha256[0])return g.source_sha256;
    return NULL;
}
static int session_number(const char *name,unsigned *num){
    if(strncmp(name,"session-",8))return 0;
    const char *p=name+8;
    if(!*p)return 0;
    unsigned long v=0;
    for(;*p;p++){
        if(!isdigit((unsigned char)*p))return 0;
        v=v*10u+(unsigned)(*p-'0');
        if(v>100000u)return 0;
    }
    *num=(unsigned)v;return v>0;
}
static int file_exists(const char *path){
    struct stat st;return stat(path,&st)==0;
}
static void remove_session_files(const char *dir){
    static const char *names[]={
        ".active","build-info.json","configuration.json","performance.jsonl",
        "presentation.jsonl","audio.jsonl","gpu.jsonl","system.jsonl","summary.json",
        "errors.log"
    };
    char path[P3_SESSION_PATH],rot[P3_SESSION_PATH];
    for(size_t i=0;i<sizeof names/sizeof names[0];i++){
        int n;
        n=snprintf(path,sizeof path,"%s/%s",dir,names[i]);if(n>0&&(size_t)n<sizeof path)unlink(path);
        n=snprintf(rot,sizeof rot,"%s/%s.1",dir,names[i]);if(n>0&&(size_t)n<sizeof rot)unlink(rot);
        n=snprintf(rot,sizeof rot,"%s/.%s.tmp",dir,names[i]);if(n>0&&(size_t)n<sizeof rot)unlink(rot);
    }
    rmdir(dir);
}
static void recover_and_prune(const char *root){
    /* Recover sessions whose owner died without a clean stop: write a
     * minimal recovery summary (no fabricated counters), remove the
     * active marker and keep partial JSONL for offline analysis. */
    DIR *d=opendir(root);
    if(!d)return;
    unsigned recovered=0;
    struct dirent *e;
    while((e=readdir(d))){
        unsigned num=0;
        if(!session_number(e->d_name,&num))continue;
        char dir[P3_SESSION_PATH],active[P3_SESSION_PATH],summary[P3_SESSION_PATH],errpath[P3_SESSION_PATH];
        if(snprintf(dir,sizeof dir,"%s/%s",root,e->d_name)<0||strlen(dir)+16>=sizeof active)continue;
        snprintf(active,sizeof active,"%s/.active",dir);
        if(!file_exists(active))continue;
        if(snprintf(summary,sizeof summary,"%s/summary.json",dir)<0)continue;
        if(!file_exists(summary)){
            FILE *f=fopen(summary,"w");
            if(f){
                char now[32];utc_now(now,sizeof now);
                fputs("{\"schema\":1,\"session_id\":",f);
                json_string(f,e->d_name);
                fputs(",\"status\":\"interrupted\",\"recovered\":true,\"recovered_at_utc\":",f);
                json_string(f,now);
                fputs(",\"note\":\"session ended without clean shutdown; partial JSONL retained; no counters fabricated\"}\n",f);
                if(fclose(f)!=0)unlink(summary);
            }
        }
        snprintf(errpath,sizeof errpath,"%s/errors.log",dir);
        int fd=open(errpath,O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC,0600);
        if(fd>=0){
            char line[160];
            int n=snprintf(line,sizeof line,"[p3-diag] recovered interrupted session %s\n",e->d_name);
            if(n>0)(void)!write(fd,line,(size_t)n);
            close(fd);
        }
        unlink(active);
        recovered++;
    }
    closedir(d);
    g.recovered_count=recovered;
    if(g.max_sessions<1)g.max_sessions=1;
    /* Prune oldest completed/recovered sessions beyond the configured cap.
     * Only files owned by this schema are removed; unknown files prevent
     * rmdir and are left untouched. */
    unsigned skip_through=0;
    for(;;){
        DIR *scan=opendir(root);if(!scan)break;
        unsigned count=0;unsigned oldest=0;char oldest_name[P3_NAME]={0};
        int oldest_found=0;
        struct dirent *se;
        while((se=readdir(scan))){
            unsigned num=0;if(!session_number(se->d_name,&num)||num<=skip_through)continue;
            char dir[P3_SESSION_PATH],summary[P3_SESSION_PATH];
            if(snprintf(dir,sizeof dir,"%s/%s",root,se->d_name)<0)continue;
            if(snprintf(summary,sizeof summary,"%s/summary.json",dir)<0)continue;
            if(!file_exists(summary))continue;
            count++;
            if(!oldest_found||num<oldest){oldest=num;oldest_found=1;copy_str(oldest_name,sizeof oldest_name,se->d_name);}
        }
        closedir(scan);
        if(count<g.max_sessions||!oldest_found)break;
        char dir[P3_SESSION_PATH];if(snprintf(dir,sizeof dir,"%s/%s",root,oldest_name)<0)break;
        remove_session_files(dir);
        if(file_exists(dir)){skip_through=oldest;continue;} /* unknown content or rmdir failure */
        g.pruned_count++;
    }
}
static void discover_hw(void){
    g.gpu_cur_path[0]=g.gpu_max_path[0]=g.gpu_prof_path[0]=0;
    g.cpu_temp_path[0]=g.gpu_temp_path[0]=0;
    g.cpu_sensor[0]=g.gpu_sensor[0]=0;
    DIR *d=opendir("/sys/class/devfreq");
    if(d){
        unsigned matches=0;
        struct dirent *e;
        while((e=readdir(d))){
            if(e->d_name[0]=='.')continue;
            char base[300],link[340],target[400];
            snprintf(base,sizeof base,"/sys/class/devfreq/%s",e->d_name);
            snprintf(link,sizeof link,"%s/device/driver",base);
            ssize_t n=readlink(link,target,sizeof target-1);
            if(n<=0||(size_t)n>=sizeof target-1)continue;
            target[n]=0;const char *b=strrchr(target,'/');
            if(strcmp(b?b+1:target,"panfrost"))continue;
            if(++matches==1){
                path_join(g.gpu_cur_path,sizeof g.gpu_cur_path,base,"cur_freq");
                path_join(g.gpu_max_path,sizeof g.gpu_max_path,base,"max_freq");
                path_join(g.gpu_prof_path,sizeof g.gpu_prof_path,base,"device/profiling");
            }
        }
        closedir(d);
        if(matches!=1){
            g.gpu_cur_path[0]=g.gpu_max_path[0]=g.gpu_prof_path[0]=0;
        }
    }
    d=opendir("/sys/class/thermal");
    if(d){
        unsigned cpu_n=0,gpu_n=0;
        struct dirent *e;
        while((e=readdir(d))){
            if(strncmp(e->d_name,"thermal_zone",12))continue;
            char base[300],path[340],type[32];
            snprintf(base,sizeof base,"/sys/class/thermal/%s",e->d_name);
            snprintf(path,sizeof path,"%s/type",base);
            FILE *f=fopen(path,"r");
            if(!f)continue;
            if(!fgets(type,sizeof type,f)){fclose(f);continue;}
            fclose(f);
            type[strcspn(type,"\r\n")]=0;
            if(!strcmp(type,"cpu-thermal")||!strcmp(type,"soc-thermal")){
                if(++cpu_n==1){
                    snprintf(g.cpu_temp_path,sizeof g.cpu_temp_path,"%s/temp",base);
                    copy_str(g.cpu_sensor,sizeof g.cpu_sensor,type);
                }
            }else if(!strcmp(type,"gpu-thermal")){
                if(++gpu_n==1){
                    snprintf(g.gpu_temp_path,sizeof g.gpu_temp_path,"%s/temp",base);
                    copy_str(g.gpu_sensor,sizeof g.gpu_sensor,type);
                }
            }
        }
        closedir(d);
        if(cpu_n!=1){g.cpu_temp_path[0]=0;g.cpu_sensor[0]=0;}
        if(gpu_n!=1){g.gpu_temp_path[0]=0;g.gpu_sensor[0]=0;}
    }
}
static int read_first_line(const char *path,char *line,size_t cap){
    if(!path||!*path)return 0;
    FILE *f=fopen(path,"r");if(!f)return 0;
    int ok=fgets(line,(int)cap,f)!=NULL&&!ferror(f);
    fclose(f);
    if(!ok)return 0;
    line[strcspn(line,"\r\n")]=0;
    return 1;
}
static int parse_u64_str(const char *s,uint64_t *out){
    while(isspace((unsigned char)*s))s++;
    if(!isdigit((unsigned char)*s))return 0;
    errno=0;char *end=NULL;unsigned long long n=p3_strtoull(s,&end,10);
    if(errno||end==s)return 0;
    *out=(uint64_t)n;return 1;
}
static int read_u64_file(const char *path,uint64_t *out){
    char line[128];
    return read_first_line(path,line,sizeof line)&&parse_u64_str(line,out);
}
static int read_temp_c(const char *path,double *out){
    char line[64];
    if(!read_first_line(path,line,sizeof line))return 0;
    errno=0;char *end=NULL;long long raw=p3_strtoll(line,&end,10);
    if(errno||end==line||*end||raw<-40000||raw>150000)return 0;
    *out=(double)raw/1000.0;return 1;
}
static int parse_engine_line(const char *line,struct P3Engine *e,int *saw_driver){
    if(!strncmp(line,"drm-driver:",11)){
        const char *v=line+11;while(isspace((unsigned char)*v))v++;
        *saw_driver=!strcmp(v,"panfrost");return 1;
    }
    if(!strncmp(line,"drm-client-id:",14)){
        uint64_t v;if(parse_u64_str(line+14,&v))e->client=v;return 1;
    }
    static const char *const engine_keys[]={"drm-engine-fragment:","drm-engine-vertex-tiler:"};
    for(unsigned i=0;i<2;i++){
        size_t n=strlen(engine_keys[i]);
        if(strncmp(line,engine_keys[i],n))continue;
        const char *s=line+n;while(isspace((unsigned char)*s))s++;
        if(!isdigit((unsigned char)*s))return 1;
        errno=0;char *end=NULL;unsigned long long v=p3_strtoull(s,&end,10);
        if(errno||end==s)return 1;
        while(*end==' '||*end=='\t')end++;
        if(strncmp(end,"ns",2)||(end[2]&&!isspace((unsigned char)end[2])))return 1;
        if(i==0){e->frag_ns=(uint64_t)v;e->frag_ok=1;}
        else{e->tiler_ns=(uint64_t)v;e->tiler_ok=1;}
        return 1;
    }
    const char *keys[]={"drm-total-memory:","drm-resident-memory:","drm-active-memory:",
                        "drm-shared-memory:","drm-purgeable-memory:"};
    for(unsigned i=0;i<5;i++){
        size_t n=strlen(keys[i]);if(strncmp(line,keys[i],n))continue;
        const char *s=line+n;while(isspace((unsigned char)*s))s++;
        if(!isdigit((unsigned char)*s))return 1;
        errno=0;char *end=NULL;unsigned long long v=p3_strtoull(s,&end,10);
        if(errno||end==s)return 1;
        while(isspace((unsigned char)*end))end++;
        uint64_t mul=1;
        if(!strcmp(end,"KiB"))mul=1024;else if(!strcmp(end,"MiB"))mul=1048576;else if(*end)return 1;
        uint64_t bytes=(uint64_t)v*mul;
        switch(i){
        case 0:e->total=bytes;e->total_ok=1;break;
        case 1:e->resident=bytes;e->res_ok=1;break;
        case 2:e->active=bytes;e->active_ok=1;break;
        case 3:e->shared=bytes;e->shared_ok=1;break;
        default:e->purgeable=bytes;e->purge_ok=1;break;
        }
        return 1;
    }
    return 1;
}
static struct P3Engine read_engine(void){
    struct P3Engine result={0};
    DIR *d=opendir("/proc/self/fdinfo");
    if(!d)return result;
    struct dirent *e;
    while((e=readdir(d))){
        uint64_t fd;
        if(!parse_u64_str(e->d_name,&fd)||fd>INT32_MAX)continue;
        char path[128];
        if(!path_join(path,sizeof path,"/proc/self/fdinfo",e->d_name))continue;
        FILE *f=fopen(path,"r");if(!f)continue;
        struct P3Engine cur={0};int driver=0,id_present=0;
        char line[256];
        while(fgets(line,sizeof line,f)){
            line[strcspn(line,"\r\n")]=0;
            if(!strncmp(line,"drm-client-id:",14)){
                uint64_t v;if(parse_u64_str(line+14,&v)){cur.client=v;id_present=1;continue;}
            }
            (void)parse_engine_line(line,&cur,&driver);
        }
        int ok=!ferror(f)&&driver&&id_present;
        fclose(f);
        if(!ok)continue;
        cur.valid=1;
        if(!result.valid)result=cur;
        else if(cur.client!=result.client){memset(&result,0,sizeof result);break;}
        else if((cur.frag_ok&&!result.frag_ok)||(cur.tiler_ok&&!result.tiler_ok))result=cur;
    }
    closedir(d);
    return result;
}
static int kb_line(const char *line,const char *key,uint64_t *out){
    size_t n=strlen(key);
    if(strncmp(line,key,n))return 0;
    const char *s=line+n;while(isspace((unsigned char)*s))s++;
    errno=0;char *end=NULL;unsigned long long v=p3_strtoull(s,&end,10);
    if(errno||end==s)return 0;
    while(*end==' '||*end=='\t')end++;
    if(strncmp(end,"kB",2))return 0;
    *out=(uint64_t)v;return 1;
}
static void read_proc_memory(uint64_t *rss_kb,uint64_t *total_kb,uint64_t *avail_kb,
                             int *rss_ok,int *total_ok,int *avail_ok){
    *rss_ok=*total_ok=*avail_ok=0;
    char line[256];
    FILE *f=fopen("/proc/self/status","r");
    if(f){
        while(fgets(line,sizeof line,f)){
            if(kb_line(line,"VmRSS:",rss_kb)){*rss_ok=1;break;}
        }
        fclose(f);
    }
    f=fopen("/proc/meminfo","r");
    if(f){
        while(fgets(line,sizeof line,f)){
            if(kb_line(line,"MemTotal:",total_kb))*total_ok=1;
            else if(kb_line(line,"MemAvailable:",avail_kb))*avail_ok=1;
            if(*total_ok&&*avail_ok)break;
        }
        fclose(f);
    }
}
static int read_proc_stat(uint64_t *total,uint64_t *busy){
    FILE *f=fopen("/proc/stat","r");if(!f)return 0;
    char line[512];int ok=0;
    if(fgets(line,sizeof line,f)&&!strncmp(line,"cpu ",4)){
        const char *s=line+4;uint64_t vals[8]={0};unsigned n=0;
        while(n<8){
            while(isspace((unsigned char)*s))s++;
            if(!isdigit((unsigned char)*s))break;
            errno=0;char *end=NULL;unsigned long long v=p3_strtoull(s,&end,10);
            if(errno||end==s)break;
            vals[n++]=(uint64_t)v;s=end;
        }
        if(n>=4){
            uint64_t t=0,b=0;
            for(unsigned i=0;i<n;i++){
                t+=vals[i];
                if(i!=3&&i!=4&&i!=7)b+=vals[i];
            }
            *total=t;*busy=b;ok=t>0;
        }
    }
    fclose(f);return ok;
}
static void sample_gpu(uint64_t now){
    uint64_t hz=0;
    double clock_mhz=0,temp_c=0;int clock_ok=0,temp_ok=0;
    if(read_u64_file(g.gpu_cur_path,&hz)&&hz){clock_mhz=hz/1e6;clock_ok=1;}
    double max_mhz=0;int max_ok=0;
    if(read_u64_file(g.gpu_max_path,&hz)&&hz){max_mhz=hz/1e6;max_ok=1;}
    if(read_temp_c(g.gpu_temp_path,&temp_c))temp_ok=1;
    struct P3Engine eng=read_engine();
    double frag=0,tiler=0;int frag_ok=0,tiler_ok=0;
    if(g.have_prev_engine&&g.prev_engine.valid&&eng.valid&&
       g.prev_engine.client==eng.client&&now>g.prev_engine_ns){
        uint64_t dt=now-g.prev_engine_ns;
        if(g.prev_engine.frag_ok&&eng.frag_ok&&eng.frag_ns>=g.prev_engine.frag_ns&&
           eng.frag_ns-g.prev_engine.frag_ns<=dt){
            frag=100.0*(double)(eng.frag_ns-g.prev_engine.frag_ns)/(double)dt;frag_ok=1;
        }
        if(g.prev_engine.tiler_ok&&eng.tiler_ok&&eng.tiler_ns>=g.prev_engine.tiler_ns&&
           eng.tiler_ns-g.prev_engine.tiler_ns<=dt){
            tiler=100.0*(double)(eng.tiler_ns-g.prev_engine.tiler_ns)/(double)dt;tiler_ok=1;
        }
    }
    int profiling=-1;
    uint64_t pv;
    if(g.gpu_prof_path[0]&&read_u64_file(g.gpu_prof_path,&pv)&&pv<=1)profiling=(int)pv;
    char line[1024];
    int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"sample\",\"event\":\"gpu\",\"domain\":\"CLOCK_MONOTONIC\",\"mono_ns\":%llu,"
        "\"gpu_clock_mhz\":",
        RGDS_P3_DIAG_SCHEMA,(unsigned long long)now);
    if(n<=0||(size_t)n>=sizeof line)return;
    char num[64];
    if(clock_ok)snprintf(num,sizeof num,"%.3f",clock_mhz);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_max_mhz\":",num);
    if(max_ok)snprintf(num,sizeof num,"%.3f",max_mhz);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_temp_c\":",num);
    if(temp_ok)snprintf(num,sizeof num,"%.3f",temp_c);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_fragment_pct\":",num);
    if(frag_ok)snprintf(num,sizeof num,"%.3f",frag);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_tiler_pct\":",num);
    if(tiler_ok)snprintf(num,sizeof num,"%.3f",tiler);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_mem_total_mib\":",num);
    if(eng.total_ok)snprintf(num,sizeof num,"%.3f",eng.total/1048576.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_mem_resident_mib\":",num);
    if(eng.res_ok)snprintf(num,sizeof num,"%.3f",eng.resident/1048576.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_mem_active_mib\":",num);
    if(eng.active_ok)snprintf(num,sizeof num,"%.3f",eng.active/1048576.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_mem_shared_mib\":",num);
    if(eng.shared_ok)snprintf(num,sizeof num,"%.3f",eng.shared/1048576.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_mem_purgeable_mib\":",num);
    if(eng.purge_ok)snprintf(num,sizeof num,"%.3f",eng.purgeable/1048576.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"gpu_profiling\":",num);
    if(profiling>=0)snprintf(line+n,sizeof line-(size_t)n,"%d}\n",profiling);
    else snprintf(line+n,sizeof line-(size_t)n,"null}\n");
    write_line(&g.gpu,line,(int)strlen(line));
    g.gpu_samples++;
    g.prev_engine=eng;g.prev_engine_ns=now;g.have_prev_engine=1;
}
static void sample_system(uint64_t now){
    char sensor[32];copy_str(sensor,sizeof sensor,g.cpu_sensor);
    double proc_pct=0;int proc_ok=0;
    struct timespec pt;
    if(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&pt)&&pt.tv_sec>=0){
        uint64_t proc_ns=(uint64_t)pt.tv_sec*1000000000ULL+(uint64_t)pt.tv_nsec;
        if(g.have_prev_proc&&now>g.sys_prev_mono&&proc_ns>=g.prev_proc_ns){
            proc_pct=100.0*(double)(proc_ns-g.prev_proc_ns)/(double)(now-g.sys_prev_mono);
            proc_ok=1;
        }
        g.prev_proc_ns=proc_ns;g.have_prev_proc=1;
    }else g.have_prev_proc=0;
    uint64_t total=0,busy=0;double sys_pct=0;int sys_ok=0;
    if(read_proc_stat(&total,&busy)){
        if(g.have_prev_cpu&&total>=g.prev_cpu_total&&busy>=g.prev_cpu_busy&&
           total>g.prev_cpu_total){
            sys_pct=100.0*(double)(busy-g.prev_cpu_busy)/(double)(total-g.prev_cpu_total);
            sys_ok=1;
        }
        g.prev_cpu_total=total;g.prev_cpu_busy=busy;g.have_prev_cpu=1;
    }else g.have_prev_cpu=0;
    g.sys_prev_mono=now;
    uint64_t rss=0,mt=0,ma=0;int rss_ok=0,mt_ok=0,ma_ok=0;
    read_proc_memory(&rss,&mt,&ma,&rss_ok,&mt_ok,&ma_ok);
    uint64_t khz=0;double cpu_mhz=0;int mhz_ok=0;
    if(read_u64_file("/sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq",&khz)&&khz){
        cpu_mhz=khz/1000.0;mhz_ok=1;
    }
    double cpu_temp=0;int temp_ok=read_temp_c(g.cpu_temp_path,&cpu_temp);
    char line[1024];int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"sample\",\"event\":\"system\",\"domain\":\"CLOCK_MONOTONIC\",\"mono_ns\":%llu,"
        "\"cpu_process_pct\":",
        RGDS_P3_DIAG_SCHEMA,(unsigned long long)now);
    if(n<=0||(size_t)n>=sizeof line)return;
    char num[64];
    if(proc_ok)snprintf(num,sizeof num,"%.3f",proc_pct);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"cpu_system_pct\":",num);
    if(sys_ok)snprintf(num,sizeof num,"%.3f",sys_pct);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"rss_mib\":",num);
    if(rss_ok)snprintf(num,sizeof num,"%.3f",rss/1024.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"mem_total_mib\":",num);
    if(mt_ok)snprintf(num,sizeof num,"%.3f",mt/1024.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"mem_available_mib\":",num);
    if(ma_ok)snprintf(num,sizeof num,"%.3f",ma/1024.0);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"cpu_policy0_mhz\":",num);
    if(mhz_ok)snprintf(num,sizeof num,"%.3f",cpu_mhz);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"cpu_temp_c\":",num);
    if(temp_ok)snprintf(num,sizeof num,"%.3f",cpu_temp);else strcpy(num,"null");
    n+=snprintf(line+n,sizeof line-(size_t)n,"%s,\"cpu_sensor\":",num);
    char tail[192];int tn=0;
    if(sensor[0])tn+=snprintf(tail+tn,sizeof tail-(size_t)tn,"\"%s\"",sensor);
    else tn+=snprintf(tail+tn,sizeof tail-(size_t)tn,"null");
    tn+=snprintf(tail+tn,sizeof tail-(size_t)tn,"}\n");
    if(n>0&&tn>0&&n+tn<(int)sizeof line){
        memcpy(line+n,tail,(size_t)tn);n+=tn;
        write_line(&g.system,line,n);
    }
    g.system_samples++;
    (void)proc_pct;(void)sys_pct;(void)cpu_mhz;(void)cpu_temp;
}
static void write_build_info(void){
    char tmp[P3_PATH+96],final[P3_PATH+96];
    FILE *f=doc_open("build-info.json",tmp,sizeof tmp,final,sizeof final);
    if(!f){append_error("cannot write build-info.json");return;}
    char now[32];utc_now(now,sizeof now);
    char arch[32];
#if defined(__aarch64__)
    strcpy(arch,"aarch64");
#elif defined(__x86_64__)
    strcpy(arch,"x86_64");
#else
    strcpy(arch,"unavailable");
#endif
    fputs("{\n  \"schema\":",f);fprintf(f,"%d",RGDS_P3_DIAG_SCHEMA);
    fputs(",\n  \"session_id\":",f);json_string(f,g.session_id);
    fputs(",\n  \"generated_at_utc\":",f);json_string(f,now);
    fputs(",\n  \"timestamp_domain\":\"CLOCK_MONOTONIC\",",f);
    fputs("\n  \"arch\":",f);json_string(f,arch);
    fputs(",\n  \"build_id\":",f);json_opt_string(f,build_id());
    fputs(",\n  \"native_commit\":",f);json_opt_string(f,g.native_commit);
    fputs(",\n  \"source_sha256\":",f);json_opt_string(f,g.source_sha256);
    fputs(",\n  \"donor_commit\":",f);json_opt_string(f,g.donor_commit);
    fputs(",\n  \"donor_diff_sha256\":",f);json_opt_string(f,g.donor_diff);
    fputs(",\n  \"plan_sha256\":",f);json_opt_string(f,g.plan_sha256);
    fputs(",\n  \"identity_raw\":",f);json_opt_string(f,g.build_identity);
    fputs("\n}\n",f);
    doc_close(f,tmp,final);
}
static void write_configuration(void){
    char tmp[P3_PATH+96],final[P3_PATH+96];
    FILE *f=doc_open("configuration.json",tmp,sizeof tmp,final,sizeof final);
    if(!f){append_error("cannot write configuration.json");return;}
    char now[32];utc_now(now,sizeof now);
    fputs("{\n  \"schema\":",f);fprintf(f,"%d",RGDS_P3_DIAG_SCHEMA);
    fputs(",\n  \"session_id\":",f);json_string(f,g.session_id);
    fputs(",\n  \"updated_at_utc\":",f);json_string(f,now);
    fputs(",\n  \"build_id\":",f);json_opt_string(f,build_id());
    fputs(",\n  \"requested_profile\":",f);json_string(f,g.requested_profile);
    fputs(",\n  \"effective_profile\":",f);json_string(f,g.effective_profile);
    fputs(",\n  \"diagnostics_enabled\":true",f);
    fputs(",\n  \"legacy_telemetry_enabled\":",f);fputs(g.telemetry_enabled?"true":"false",f);
    fputs(",\n  \"identity_paths_included\":false",f);
    fputs(",\n  \"backend\":{\n    \"requested\":",f);json_opt_string(f,g.backend_req);
    fputs(",\n    \"effective\":",f);json_opt_string(f,g.backend_eff);
    fputs(",\n    \"fallback_reason\":",f);json_opt_string(f,g.backend_fallback);
    fputs(",\n    \"renderer\":",f);json_opt_string(f,g.renderer);
    fputs("\n  },\n  \"display\":{\n    \"desktop\":",f);json_opt_u64(f,g.have_platform,(uint64_t)(g.desktop!=0));
    fputs(",\n    \"window_w\":",f);json_opt_u64(f,g.have_platform&&g.window_w>0,(uint64_t)(g.window_w>0?g.window_w:0));
    fputs(",\n    \"window_h\":",f);json_opt_u64(f,g.have_platform&&g.window_h>0,(uint64_t)(g.window_h>0?g.window_h:0));
    fputs(",\n    \"drawable_w\":",f);json_opt_u64(f,g.have_platform&&g.drawable_w>0,(uint64_t)(g.drawable_w>0?g.drawable_w:0));
    fputs(",\n    \"drawable_h\":",f);json_opt_u64(f,g.have_platform&&g.drawable_h>0,(uint64_t)(g.drawable_h>0?g.drawable_h:0));
    fputs(",\n    \"panel_w\":",f);json_opt_u64(f,g.have_platform&&g.panel_w>0,(uint64_t)(g.panel_w>0?g.panel_w:0));
    fputs(",\n    \"panel_h\":",f);json_opt_u64(f,g.have_platform&&g.panel_h>0,(uint64_t)(g.panel_h>0?g.panel_h:0));
    fputs(",\n    \"stacked_4_3\":",f);
    if(g.have_platform)fputs(g.stacked_4_3?"true":"false",f);else fputs("null",f);
    fputs("\n  },\n  \"mode\":{\n    \"available\":",f);fputs(g.have_mode?"true":"false",f);
    fputs(",\n    \"presentation_target_hz\":",f);json_opt_u64(f,g.have_mode,g.target_hz);
    fputs(",\n    \"fps_preset_requested\":",f);json_opt_u64(f,g.have_mode,g.fps_preset_requested);
    fputs(",\n    \"resolution_preset_requested\":",f);json_opt_u64(f,g.have_mode&&g.res_requested>=0,(uint64_t)(g.res_requested>=0?(unsigned)g.res_requested:0));
    fputs(",\n    \"resolution_preset_effective\":",f);json_opt_u64(f,g.have_mode&&g.res_effective>=0,(uint64_t)(g.res_effective>=0?(unsigned)g.res_effective:0));
    fputs(",\n    \"width\":",f);json_opt_u64(f,g.have_mode&&g.mode_w>0,(uint64_t)(g.mode_w>0?g.mode_w:0));
    fputs(",\n    \"height\":",f);json_opt_u64(f,g.have_mode&&g.mode_h>0,(uint64_t)(g.mode_h>0?g.mode_h:0));
    fputs(",\n    \"logic_target_hz\":",f);json_opt_u64(f,g.have_mode,20);
    fputs(",\n    \"overlay_mode\":",f);json_opt_u64(f,g.have_mode&&g.overlay_mode>=0,(uint64_t)(g.overlay_mode>=0?(unsigned)g.overlay_mode:0));
    fputs(",\n    \"budget_admission\":",f);json_opt_u64(f,g.have_mode,(uint64_t)(g.budget_admission!=0));
    fputs(",\n    \"audio_first\":",f);json_opt_u64(f,g.have_mode,(uint64_t)(g.audio_first!=0));
    fputs("\n  },\n  \"limits\":{\n    \"file_limit_bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.file_limit);
    fputs(",\n    \"session_limit_bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.session_limit);
    fputs(",\n    \"max_sessions\":",f);fprintf(f,"%u",g.max_sessions);
    fputs("\n  },\n  \"clocks\":{\n    \"jsonl\":\"CLOCK_MONOTONIC nanoseconds\",\n    \"wall_time\":\"UTC metadata only\"\n  },\n  \"physical_flip_source\":\"unavailable\"\n}\n",f);
    doc_close(f,tmp,final);
}
static void write_summary(int exit_status){
    char tmp[P3_PATH+96],final[P3_PATH+96];
    FILE *f=doc_open("summary.json",tmp,sizeof tmp,final,sizeof final);
    if(!f)return;
    char now[32];utc_now(now,sizeof now);
    uint64_t end=mono_ns();
    fputs("{\n  \"schema\":",f);fprintf(f,"%d",RGDS_P3_DIAG_SCHEMA);
    fputs(",\n  \"session_id\":",f);json_string(f,g.session_id);
    fputs(",\n  \"status\":",f);json_string(f,exit_status==0?"completed":"failed");
    fputs(",\n  \"exit_status\":",f);fprintf(f,"%d",exit_status);
    fputs(",\n  \"ended_at_utc\":",f);json_string(f,now);
    fputs(",\n  \"start_mono_ns\":",f);fprintf(f,"%llu",(unsigned long long)g.start_mono_ns);
    fputs(",\n  \"end_mono_ns\":",f);fprintf(f,"%llu",(unsigned long long)end);
    fputs(",\n  \"duration_ns\":",f);fprintf(f,"%llu",(unsigned long long)(end>=g.start_mono_ns?end-g.start_mono_ns:0));
    fputs(",\n  \"build_id\":",f);json_opt_string(f,build_id());
    fputs(",\n  \"requested_profile\":",f);json_string(f,g.requested_profile);
    fputs(",\n  \"effective_profile\":",f);json_string(f,g.effective_profile);
    fputs(",\n  \"legacy_telemetry_enabled\":",f);fputs(g.telemetry_enabled?"true":"false",f);
    fputs(",\n  \"recovered_sessions_at_start\":",f);fprintf(f,"%llu",(unsigned long long)g.recovered_count);
    fputs(",\n  \"pruned_sessions_at_start\":",f);fprintf(f,"%llu",(unsigned long long)g.pruned_count);
    fputs(",\n  \"counts\":{\n    \"updates\":",f);fprintf(f,"%u",g.update_count);
    fputs(",\n    \"pose_events\":",f);fprintf(f,"%u",g.pose_events);
    fputs(",\n    \"present_events\":",f);fprintf(f,"%u",g.present_events);
    fputs(",\n    \"discard_events\":",f);fprintf(f,"%u",g.discard_events);
    fputs(",\n    \"hidden_canonical_events\":",f);fprintf(f,"%u",g.hidden_events);
    fputs(",\n    \"audio_pumps\":",f);fprintf(f,"%u",g.audio_pumps);
    fputs(",\n    \"audio_windows\":",f);fprintf(f,"%u",g.audio_windows);
    fputs(",\n    \"system_samples\":",f);fprintf(f,"%u",g.system_samples);
    fputs(",\n    \"gpu_samples\":",f);fprintf(f,"%u",g.gpu_samples);
    fputs(",\n    \"events\":",f);fprintf(f,"%u",g.event_count);
    fputs(",\n    \"errors\":",f);fprintf(f,"%llu",(unsigned long long)g.errors_count);
    fputs("\n  },\n  \"last_ids\":{\n    \"update_id\":",f);fprintf(f,"%llu",(unsigned long long)g.last_update_id);
    fputs(",\n    \"frame_id\":",f);fprintf(f,"%llu",(unsigned long long)g.last_frame_id);
    fputs(",\n    \"pose\":",f);fprintf(f,"%llu",(unsigned long long)g.last_pose);
    fputs(",\n    \"swap_id\":",f);fprintf(f,"%llu",(unsigned long long)g.last_swap_id);
    fputs("\n  },\n  \"physical_flips\":null,\n  \"physical_fps\":null,\n  \"physical_flip_source\":\"unavailable\"",f);
    fputs(",\n  \"truncated\":",f);fputs(g.session_truncated?"true":"false",f);
    fputs(",\n  \"file_bytes_total\":",f);fprintf(f,"%llu",(unsigned long long)g.total_bytes);
    fputs(",\n  \"files\":{\n    \"performance\":{\"bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.performance.bytes);
    fputs(",\"rotations\":",f);fprintf(f,"%llu",(unsigned long long)g.performance.rotations);
    fputs(",\"truncated\":",f);fputs(g.performance.truncated?"true":"false",f);
    fputs("},\n    \"presentation\":{\"bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.presentation.bytes);
    fputs(",\"rotations\":",f);fprintf(f,"%llu",(unsigned long long)g.presentation.rotations);
    fputs(",\"truncated\":",f);fputs(g.presentation.truncated?"true":"false",f);
    fputs("},\n    \"audio\":{\"bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.audio.bytes);
    fputs(",\"rotations\":",f);fprintf(f,"%llu",(unsigned long long)g.audio.rotations);
    fputs(",\"truncated\":",f);fputs(g.audio.truncated?"true":"false",f);
    fputs("},\n    \"gpu\":{\"bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.gpu.bytes);
    fputs(",\"rotations\":",f);fprintf(f,"%llu",(unsigned long long)g.gpu.rotations);
    fputs(",\"truncated\":",f);fputs(g.gpu.truncated?"true":"false",f);
    fputs("},\n    \"system\":{\"bytes\":",f);fprintf(f,"%llu",(unsigned long long)g.system.bytes);
    fputs(",\"rotations\":",f);fprintf(f,"%llu",(unsigned long long)g.system.rotations);
    fputs(",\"truncated\":",f);fputs(g.system.truncated?"true":"false",f);
    fputs("}\n  }\n}\n",f);
    doc_close(f,tmp,final);
}
static void append_u64(char **p,uint64_t v){
    char tmp[24];int n=0;
    if(!v){*(*p)++='0';return;}
    while(v&&n<24){tmp[n++]=(char)('0'+(v%10));v/=10;}
    while(n)*(*p)++=tmp[--n];
}
static void append_hex(char **p,uint64_t v){
    static const char digits[]="0123456789abcdef";
    *(*p)++='0';*(*p)++='x';
    int started=0;
    for(int i=15;i>=0;i--){
        unsigned d=(unsigned)((v>>(i*4))&15u);
        if(d||started||i==0){*(*p)++=digits[d];started=1;}
    }
}
static void crash_handler(int sig,siginfo_t *info,void *ctx){
    if(g.active&&g.errors_fd>=0){
        char buf[256],*p=buf;
        const char *prefix="[p3-diag] crash signal=";
        while(*prefix)*p++=*prefix++;
        append_u64(&p,(uint64_t)(unsigned)sig);
        prefix=" code=";while(*prefix)*p++=*prefix++;
        append_u64(&p,(uint64_t)(info?(unsigned)info->si_code:0));
        prefix=" address=";while(*prefix)*p++=*prefix++;
        append_hex(&p,(uint64_t)(uintptr_t)(info?info->si_addr:NULL));
        prefix=" pc=";while(*prefix)*p++=*prefix++;
        uint64_t pc=0;
        if(ctx){
            ucontext_t *u=(ucontext_t*)ctx;
#if defined(__aarch64__)
            pc=u->uc_mcontext.pc;
#elif defined(__x86_64__)
            pc=(uint64_t)u->uc_mcontext.gregs[REG_RIP];
#else
            (void)u;
#endif
        }
        append_hex(&p,pc);
        prefix=" stage=";while(*prefix)*p++=*prefix++;
        append_u64(&p,g.crash_stage);
        prefix=" update=";while(*prefix)*p++=*prefix++;
        append_u64(&p,g.crash_update);
        *p++='\n';
        (void)!write(g.errors_fd,buf,(size_t)(p-buf));
    }
    for(size_t i=0;i<CRASH_SIGNAL_COUNT;i++){
        if(crash_signals[i]!=sig||!g.saved[i].installed)continue;
        struct sigaction *old=&g.saved[i].old;
        if((old->sa_flags&SA_SIGINFO)&&old->sa_sigaction){
            old->sa_sigaction(sig,info,ctx);
        }else if(old->sa_handler&&old->sa_handler!=SIG_DFL&&old->sa_handler!=SIG_IGN){
            old->sa_handler(sig);
        }
        break;
    }
    _exit(128+sig);
}
static void install_crash(void){
    memset(g.saved,0,sizeof g.saved);
    for(size_t i=0;i<CRASH_SIGNAL_COUNT;i++){
        struct sigaction cur;
        if(sigaction(crash_signals[i],NULL,&cur))continue;
        if((cur.sa_flags&SA_SIGINFO)&&cur.sa_sigaction==crash_handler)continue;
        struct sigaction sa={0};
        sa.sa_sigaction=crash_handler;
        sa.sa_flags=SA_SIGINFO|SA_ONSTACK;
        sigemptyset(&sa.sa_mask);
        struct sigaction old;
        if(sigaction(crash_signals[i],&sa,&old))continue;
        g.saved[i].old=old;g.saved[i].installed=1;
    }
    g.crash_installed=1;
}
static void uninstall_crash(void){
    if(!g.crash_installed)return;
    for(size_t i=0;i<CRASH_SIGNAL_COUNT;i++){
        if(!g.saved[i].installed)continue;
        struct sigaction cur;
        if(!sigaction(crash_signals[i],NULL,&cur)&&(cur.sa_flags&SA_SIGINFO)&&
           cur.sa_sigaction==crash_handler){
            (void)sigaction(crash_signals[i],&g.saved[i].old,NULL);
        }
        g.saved[i].installed=0;
    }
    g.crash_installed=0;
}
void rgds_p3_diag_set_context(unsigned stage,unsigned update_id){
    if(!g.active)return;
    g.crash_stage=stage;
    g.crash_update=update_id;
}
int rgds_p3_diag_start(const char *data_dir,const char *build_identity,
                       const char *requested_profile){
    if(g.active)return 1;
    const char *diag_env=getenv("RGDS_P3_DIAG");
    const char *prof_env=requested_profile?requested_profile:getenv("RGDS_P3_PROFILE");
    if(!rgds_p3_diag_parse(diag_env,prof_env))return 0;
    memset(&g,0,sizeof g);
    g.errors_fd=-1;g.res_requested=g.res_effective=-1;g.overlay_mode=-1;
    g.file_limit=(uint64_t)parse_env_u64("RGDS_P3_DIAG_FILE_LIMIT_BYTES",
        RGDS_P3_DIAG_DEFAULT_FILE_LIMIT,512,64ULL*1024ULL*1024ULL);
    g.session_limit=(uint64_t)parse_env_u64("RGDS_P3_DIAG_SESSION_LIMIT_BYTES",
        RGDS_P3_DIAG_DEFAULT_SESSION_LIMIT,1024,128ULL*1024ULL*1024ULL);
    g.max_sessions=(unsigned)parse_env_u64("RGDS_P3_DIAG_MAX_SESSIONS",
        RGDS_P3_DIAG_DEFAULT_MAX_SESSIONS,1,100);
    if(g.session_limit<g.file_limit)g.session_limit=g.file_limit;
    copy_str(g.build_identity,sizeof g.build_identity,build_identity);
    extract_identity();
    copy_str(g.requested_profile,sizeof g.requested_profile,prof_env&&*prof_env?prof_env:"default");
    int telemetry=rgds_p3_telemetry_parse(getenv("RGDS_P3_TELEMETRY"),getenv("RGDS_P3_PROFILE"));
    g.telemetry_enabled=telemetry;
    if(!strcmp(g.requested_profile,"diagnostic"))copy_str(g.effective_profile,sizeof g.effective_profile,"diagnostic");
    else if(!strcmp(g.requested_profile,"performance")||!strcmp(g.requested_profile,"benchmark")||
            !strcmp(g.requested_profile,"low_overhead"))
        copy_str(g.effective_profile,sizeof g.effective_profile,
                 !strcmp(g.requested_profile,"performance")?"performance+diagnostic":
                 !strcmp(g.requested_profile,"benchmark")?"benchmark+diagnostic":"low_overhead+diagnostic");
    else copy_str(g.effective_profile,sizeof g.effective_profile,"diagnostic");
    char root[P3_PATH];
    if(data_dir&&*data_dir&&strcmp(data_dir,".")!=0){
        int rn=snprintf(root,sizeof root,"%s/logs/diagnostics",data_dir);
        if(rn<=0||(size_t)rn>=sizeof root)return 0;
    }else snprintf(root,sizeof root,"logs/diagnostics");
    if(!mkdir_p(root))return 0;
    recover_and_prune(root);
    unsigned max_num=0;
    DIR *d=opendir(root);
    if(d){
        struct dirent *e;
        while((e=readdir(d))){
            unsigned num=0;
            if(session_number(e->d_name,&num)&&num>max_num)max_num=num;
        }
        closedir(d);
    }
    unsigned next=max_num+1;
    if(next==0)next=1;
    snprintf(g.session_id,sizeof g.session_id,"session-%04u",next);
    if(!path_join(g.dir,sizeof g.dir,root,g.session_id))return 0;
    if(!mkdir_p(g.dir))return 0;
    g.start_mono_ns=mono_ns();
    g.start_wall_sec=(uint64_t)time(NULL);
    utc_now(g.start_utc,sizeof g.start_utc);
    char active[P3_PATH+24];
    snprintf(active,sizeof active,"%s/.active",g.dir);
    FILE *af=fopen(active,"w");
    if(af){fprintf(af,"{\"schema\":%d,\"session_id\":",RGDS_P3_DIAG_SCHEMA);json_string(af,g.session_id);
        fputs(",\"started_at_utc\":",af);json_string(af,g.start_utc);fputs("}\n",af);fclose(af);}
    char errpath[P3_PATH+32];snprintf(errpath,sizeof errpath,"%s/errors.log",g.dir);
    g.errors_f=fopen(errpath,"a");
    if(g.errors_f){g.errors_fd=fileno(g.errors_f);(void)setvbuf(g.errors_f,NULL,_IONBF,0);}
    g.active=1;gRgdsP3DiagEnabled=1;
    write_build_info();
    if(!open_file(&g.performance,"performance.jsonl",g.file_limit)||
       !open_file(&g.presentation,"presentation.jsonl",g.file_limit)||
       !open_file(&g.audio,"audio.jsonl",g.file_limit)||
       !open_file(&g.gpu,"gpu.jsonl",g.file_limit)||
       !open_file(&g.system,"system.jsonl",g.file_limit)){
        append_error("cannot open one or more diagnostic JSONL files; continuing partial session");
    }
    discover_hw();
    write_configuration();
    install_crash();
    rgds_p3_diag_event("session_start",g.start_mono_ns,0);
    return 1;
}
void rgds_p3_diag_flush(void){
    if(!g.active)return;
    struct P3File *files[]={&g.performance,&g.presentation,&g.audio,&g.gpu,&g.system};
    for(size_t i=0;i<sizeof files/sizeof files[0];i++)
        if(files[i]->f)fflush(files[i]->f);
    if(g.errors_f)fflush(g.errors_f);
}
void rgds_p3_diag_stop(int exit_status){
    if(!g.active)return;
    rgds_p3_diag_event("session_stop",mono_ns(),exit_status);
    rgds_p3_diag_flush();
    write_summary(exit_status);
    uninstall_crash();
    struct P3File *files[]={&g.performance,&g.presentation,&g.audio,&g.gpu,&g.system};
    for(size_t i=0;i<sizeof files/sizeof files[0];i++){
        if(files[i]->f){fclose(files[i]->f);files[i]->f=NULL;}
    }
    if(g.errors_f){fclose(g.errors_f);g.errors_f=NULL;g.errors_fd=-1;}
    char active[P3_PATH+24];snprintf(active,sizeof active,"%s/.active",g.dir);unlink(active);
    g.active=0;gRgdsP3DiagEnabled=0;
}
void rgds_p3_diag_set_backend(const char *requested,const char *effective,
                              const char *fallback_reason){
    if(!g.active)return;
    copy_str(g.backend_req,sizeof g.backend_req,requested);
    copy_str(g.backend_eff,sizeof g.backend_eff,effective);
    copy_str(g.backend_fallback,sizeof g.backend_fallback,fallback_reason);
    write_configuration();
}
void rgds_p3_diag_set_platform(int desktop,const char *renderer,
                               int window_w,int window_h,int drawable_w,int drawable_h,
                               int panel_w,int panel_h,int stacked_4_3){
    if(!g.active)return;
    g.desktop=desktop;copy_str(g.renderer,sizeof g.renderer,renderer);
    g.window_w=window_w;g.window_h=window_h;g.drawable_w=drawable_w;g.drawable_h=drawable_h;
    g.panel_w=panel_w;g.panel_h=panel_h;g.stacked_4_3=stacked_4_3;g.have_platform=1;
    write_configuration();
}
void rgds_p3_diag_set_mode(unsigned target_hz,unsigned fps_preset_requested,
                           int resolution_requested,int resolution_effective,
                           int width,int height,int overlay_mode,int budget_admission,
                           int audio_first){
    if(!g.active)return;
    g.target_hz=target_hz;g.fps_preset_requested=fps_preset_requested;
    g.res_requested=resolution_requested;g.res_effective=resolution_effective;
    g.mode_w=width;g.mode_h=height;g.overlay_mode=overlay_mode;
    g.budget_admission=budget_admission;g.audio_first=audio_first;g.have_mode=1;
    write_configuration();
}
static uint64_t sub_delta(uint64_t cur,uint64_t prev,int *reset){
    if(cur<prev){if(reset)*reset=1;return 0;}
    return cur-prev;
}
void rgds_p3_diag_update(const struct RgdsFrameClock *clock,uint64_t now_ns){
    if(!g.active||!clock)return;
    if(!now_ns)now_ns=mono_ns();
    const struct RgdsFrameClock *c=clock;
    struct P3PerfPrev *p=&g.perf_prev;
    uint64_t draws=c->canonical_draws+c->interpolated_draws;
    uint64_t record_d=sub_delta(c->timing.record_ns,p->record_ns,NULL);
    uint64_t draw_d=sub_delta(c->timing.draw_ns,p->draw_ns,NULL);
    uint64_t wait_d=sub_delta(c->timing.wait_ns,p->wait_ns,NULL);
    uint64_t swap_d=sub_delta(c->timing.swap_ns,p->swap_ns,NULL);
    uint64_t ab_d=sub_delta(c->timing.audio_boundary_ns,p->audio_boundary_ns,NULL);
    uint64_t ob_d=sub_delta(c->timing.owner_boundary_ns,p->owner_boundary_ns,NULL);
    uint64_t ddm_d=sub_delta(c->timing.draw_deadline_misses,p->draw_deadline,NULL);
    uint64_t sdm_d=sub_delta(c->timing.swap_deadline_misses,p->swap_deadline,NULL);
    uint64_t sl_d=sub_delta(c->timing.swap_late_ns,p->swap_late_ns,NULL);
    uint64_t ou_d=sub_delta(c->timing.overrun_updates,p->overrun_updates,NULL);
    uint64_t on_d=sub_delta(c->timing.overrun_ns,p->overrun_ns,NULL);
    char line[P3_JSONBUF];
    int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"performance\",\"event\":\"update\",\"domain\":\"CLOCK_MONOTONIC\","
        "\"mono_ns\":%llu,\"update_id\":%llu,\"target_hz\":%u,\"resolution\":\"%dx%d\",\"resolution_preset\":%d,"
        "\"presentation_epoch\":%llu,\"present_hz\":%u,\"half_cadence\":%u,"
        "\"audio_first\":%d,\"budget_admission\":%d,"
        "\"logic_updates\":%llu,\"draws\":%llu,\"canonical_draws\":%llu,\"interpolated_draws\":%llu,"
        "\"hidden_canonical\":%llu,\"swap_requests\":%llu,"
        "\"dropped_intermediates\":%llu,\"suppressed_intermediates\":%llu,\"late_intermediates\":%llu,"
        "\"rejected_intermediates\":%llu,\"budget_intermediates\":%llu,\"owner_skips\":%llu,"
        "\"expired_drawn_before_wait\":%llu,\"expired_drawn_after_wait\":%llu,"
        "\"owner_interrupted_intermediates\":%llu,\"owner_interrupted_canonical\":%llu,"
        "\"late_updates\":%llu,\"failed_canonical\":%llu,\"visible_canonical_fallbacks\":%llu,"
        "\"record_ns_total\":%llu,\"draw_ns_total\":%llu,\"wait_ns_total\":%llu,\"swap_ns_total\":%llu,"
        "\"audio_boundary_ns_total\":%llu,\"owner_boundary_ns_total\":%llu,"
        "\"draw_deadline_misses_total\":%llu,\"swap_deadline_misses_total\":%llu,"
        "\"swap_late_ns_total\":%llu,\"overrun_updates_total\":%llu,\"overrun_ns_total\":%llu,"
        "\"record_ns_delta\":%llu,\"draw_ns_delta\":%llu,\"wait_ns_delta\":%llu,\"swap_ns_delta\":%llu,"
        "\"audio_boundary_ns_delta\":%llu,\"owner_boundary_ns_delta\":%llu,"
        "\"draw_deadline_misses_delta\":%llu,\"swap_deadline_misses_delta\":%llu,"
        "\"swap_late_ns_delta\":%llu,\"overrun_updates_delta\":%llu,\"overrun_ns_delta\":%llu,"
        "\"swap_lead_ns\":%llu,\"swap_lead_valid\":%d}\n",
        RGDS_P3_DIAG_SCHEMA,(unsigned long long)now_ns,(unsigned long long)c->logic_updates,
        g.target_hz,g.mode_w,g.mode_h,g.res_effective,
        (unsigned long long)c->presentation_epoch,c->present_hz,c->half_cadence,
        g.audio_first,g.budget_admission,
        (unsigned long long)c->logic_updates,(unsigned long long)draws,
        (unsigned long long)c->canonical_draws,(unsigned long long)c->interpolated_draws,
        (unsigned long long)c->hidden_canonical,(unsigned long long)c->swap_requests,
        (unsigned long long)c->dropped_intermediates,(unsigned long long)c->suppressed_intermediates,
        (unsigned long long)c->late_intermediates,(unsigned long long)c->rejected_intermediates,
        (unsigned long long)c->budget_intermediates,(unsigned long long)c->owner_skips,
        (unsigned long long)c->expired_drawn_before_wait,(unsigned long long)c->expired_drawn_after_wait,
        (unsigned long long)c->owner_interrupted_intermediates,(unsigned long long)c->owner_interrupted_canonical,
        (unsigned long long)c->late_updates,(unsigned long long)c->failed_canonical,
        (unsigned long long)c->visible_canonical_fallbacks,
        (unsigned long long)c->timing.record_ns,(unsigned long long)c->timing.draw_ns,
        (unsigned long long)c->timing.wait_ns,(unsigned long long)c->timing.swap_ns,
        (unsigned long long)c->timing.audio_boundary_ns,(unsigned long long)c->timing.owner_boundary_ns,
        (unsigned long long)c->timing.draw_deadline_misses,(unsigned long long)c->timing.swap_deadline_misses,
        (unsigned long long)c->timing.swap_late_ns,(unsigned long long)c->timing.overrun_updates,
        (unsigned long long)c->timing.overrun_ns,
        (unsigned long long)record_d,(unsigned long long)draw_d,(unsigned long long)wait_d,
        (unsigned long long)swap_d,(unsigned long long)ab_d,(unsigned long long)ob_d,
        (unsigned long long)ddm_d,(unsigned long long)sdm_d,(unsigned long long)sl_d,
        (unsigned long long)ou_d,(unsigned long long)on_d,
        (unsigned long long)c->swap_lead_ns,c->swap_lead_valid);
    if(n>0&&(size_t)n<sizeof line)write_line(&g.performance,line,n);
    g.update_count++;
    g.last_update_id=c->logic_updates;
    rgds_p3_diag_set_context(3u,(unsigned)c->logic_updates);
    p->valid=1;
    p->logic=c->logic_updates;p->canonical=c->canonical_draws;p->interpolated=c->interpolated_draws;
    p->swaps=c->swap_requests;p->dropped=c->dropped_intermediates;p->late_updates=c->late_updates;
    p->failed=c->failed_canonical;p->suppressed=c->suppressed_intermediates;
    p->late_interm=c->late_intermediates;p->rejected=c->rejected_intermediates;
    p->budget=c->budget_intermediates;p->exp_before=c->expired_drawn_before_wait;
    p->exp_after=c->expired_drawn_after_wait;p->owner_skips=c->owner_skips;
    p->owner_int_interm=c->owner_interrupted_intermediates;p->owner_int_canon=c->owner_interrupted_canonical;
    p->hidden=c->hidden_canonical;p->fallbacks=c->visible_canonical_fallbacks;
    p->record_ns=c->timing.record_ns;p->draw_ns=c->timing.draw_ns;p->wait_ns=c->timing.wait_ns;
    p->swap_ns=c->timing.swap_ns;p->audio_boundary_ns=c->timing.audio_boundary_ns;
    p->owner_boundary_ns=c->timing.owner_boundary_ns;p->draw_deadline=c->timing.draw_deadline_misses;
    p->swap_deadline=c->timing.swap_deadline_misses;p->swap_late_ns=c->timing.swap_late_ns;
    p->overrun_updates=c->timing.overrun_updates;p->overrun_ns=c->timing.overrun_ns;
    if(!g.have_system_sample||now_ns>=g.last_system_ns+1000000000ULL){
        sample_system(now_ns);
        sample_gpu(now_ns);
        g.last_system_ns=now_ns;g.have_system_sample=1;
    }
}
void rgds_p3_diag_presentation(const char *event,uint64_t start_ns,uint64_t end_ns,
                               uint64_t frame_id,unsigned pose_num,unsigned pose_den,
                               uint64_t swap_id,int result,unsigned hidden){
    if(!g.active||!event)return;
    if(!end_ns)end_ns=mono_ns();
    int duration_valid=start_ns&&end_ns>=start_ns;
    char startbuf[32],durbuf[32],swapbuf[32],tokenbuf[32];
    if(start_ns)snprintf(startbuf,sizeof startbuf,"%llu",(unsigned long long)start_ns);
    else strcpy(startbuf,"null");
    if(duration_valid)snprintf(durbuf,sizeof durbuf,"%llu",(unsigned long long)(end_ns-start_ns));
    else strcpy(durbuf,"null");
    if(swap_id)snprintf(swapbuf,sizeof swapbuf,"%llu",(unsigned long long)swap_id);
    else strcpy(swapbuf,"null");
    if(swap_id)snprintf(tokenbuf,sizeof tokenbuf,"%llu",(unsigned long long)swap_id);
    else strcpy(tokenbuf,"null");
    char line[P3_JSONBUF];
    int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"presentation\",\"event\":\"%s\",\"domain\":\"CLOCK_MONOTONIC\","
        "\"mono_ns\":%llu,\"start_ns\":%s,\"duration_ns\":%s,"
        "\"update_id\":%llu,\"frame_id\":%llu,\"pose_num\":%u,\"pose_den\":%u,\"hidden\":%u,"
        "\"result\":%d,\"swap_id\":%s,\"token_id\":%s,\"buffer_id\":null,"
        "\"physical_flip_id\":null,\"physical_flip_ns\":null}\n",
        RGDS_P3_DIAG_SCHEMA,event,(unsigned long long)end_ns,startbuf,durbuf,
        (unsigned long long)frame_id,(unsigned long long)frame_id,pose_num,pose_den,hidden,
        result,swapbuf,tokenbuf);
    if(n>0&&(size_t)n<sizeof line)write_line(&g.presentation,line,n);
    if(!strcmp(event,"pose"))g.pose_events++;
    else if(!strcmp(event,"present"))g.present_events++;
    else if(!strcmp(event,"discard"))g.discard_events++;
    else if(!strcmp(event,"hidden_canonical"))g.hidden_events++;
    if(pose_num)g.last_pose=pose_num;
    if(frame_id)g.last_frame_id=frame_id;
    if(swap_id&&swap_id>g.last_swap_id)g.last_swap_id=swap_id;
    rgds_p3_diag_set_context(8u,(unsigned)frame_id);
}
void rgds_p3_diag_audio_pump(uint64_t start_ns,uint64_t end_ns,uint64_t tick,
                             int boundary,int audio_first){
    if(!g.active)return;
    if(!end_ns)end_ns=mono_ns();
    char line[512];
    int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"audio\",\"event\":\"pump\",\"domain\":\"CLOCK_MONOTONIC\","
        "\"mono_start_ns\":%llu,\"mono_end_ns\":%llu,\"duration_ns\":%llu,"
        "\"update_id\":%llu,\"boundary\":%d,\"audio_first\":%d}\n",
        RGDS_P3_DIAG_SCHEMA,(unsigned long long)start_ns,(unsigned long long)end_ns,
        (unsigned long long)(end_ns>=start_ns?end_ns-start_ns:0),
        (unsigned long long)tick,boundary,audio_first);
    if(n>0&&(size_t)n<sizeof line)write_line(&g.audio,line,n);
    g.audio_pumps++;
    rgds_p3_diag_set_context(6u,(unsigned)tick);
}
void rgds_p3_diag_audio_window(const struct RgdsFrameClock *clock,
                               const struct RgdsRuntimeAudio *audio,
                               const struct RgdsAudioStats *stats,
                               const struct RgdsAudioQueueWindow *queue,
                               const struct RgdsAudioSignalStats *signal,
                               uint64_t now_ns){
    if(!g.active||!clock||!audio||!stats||!queue||!signal)return;
    if(!now_ns)now_ns=mono_ns();
    int reset=0;
    uint64_t gen_frames=sub_delta(signal->generated.frames,g.sig_prev.generated.frames,&reset);
    uint64_t gen_nz=sub_delta(signal->generated.nonzero_frames,g.sig_prev.generated.nonzero_frames,NULL);
    uint64_t gen_l=sub_delta(signal->generated.left_nonzero,g.sig_prev.generated.left_nonzero,NULL);
    uint64_t gen_r=sub_delta(signal->generated.right_nonzero,g.sig_prev.generated.right_nonzero,NULL);
    uint64_t que_frames=sub_delta(signal->queued.frames,g.sig_prev.queued.frames,NULL);
    uint64_t que_nz=sub_delta(signal->queued.nonzero_frames,g.sig_prev.queued.nonzero_frames,NULL);
    uint64_t unavail=sub_delta(signal->unavailable_frames,g.sig_prev.unavailable_frames,NULL);
    uint64_t oversize=sub_delta(signal->uninspected_oversize_frames,g.sig_prev.uninspected_oversize_frames,NULL);
    g.audio_cum_pumps+=audio->audio_pumps;
    g.audio_cum_pump_ns+=audio->audio_pump_ns;
    if(audio->audio_pump_peak>g.audio_cum_pump_peak)g.audio_cum_pump_peak=audio->audio_pump_peak;
    if(audio->audio_gap_peak>g.audio_cum_gap_peak)g.audio_cum_gap_peak=audio->audio_gap_peak;
    g.audio_cum_opp_skipped+=audio->audio_opportunities_skipped;
    g.audio_cum_deadline+=audio->audio_deadline_exits;
    g.audio_cum_boundary+=audio->audio_boundary_pumps;
    g.audio_cum_wait+=audio->audio_wait_pumps;
    if(audio->audio_late_peak>g.audio_cum_late_peak)g.audio_cum_late_peak=audio->audio_late_peak;
    char line[P3_JSONBUF];
    int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"audio\",\"event\":\"window\",\"domain\":\"CLOCK_MONOTONIC\",\"mono_ns\":%llu,"
        "\"update_id\":%llu,\"signal_reset\":%d,"
        "\"audio_pumps_total\":%llu,\"audio_pump_ns_total\":%llu,\"audio_pump_peak_ns_total\":%llu,"
        "\"audio_gap_peak_ns_total\":%llu,\"audio_opportunities_skipped_total\":%llu,"
        "\"audio_deadline_exits_total\":%llu,\"audio_boundary_pumps_total\":%llu,"
        "\"audio_wait_pumps_total\":%llu,\"audio_late_peak_ns_total\":%llu,"
        "\"queue_samples\":%llu,\"queue_low_samples\":%llu,\"queue_empty_samples\":%llu,"
        "\"queue_min_frames\":%u,\"queue_max_frames\":%u,"
        "\"prime_target_frames\":%u,\"queued_frames\":%u,\"device_buffer_frames\":%u,\"started\":%d,"
        "\"submitted_frames_total\":%llu,\"rejected_frames_total\":%llu,\"resyncs_total\":%llu,"
        "\"prime_completions_total\":%llu,\"empty_queue_observations_total\":%u,"
        "\"rejected_submissions_total\":%u,"
        "\"signal_generated_frames_delta\":%llu,\"signal_generated_nonzero_frames_delta\":%llu,"
        "\"signal_generated_left_nonzero_delta\":%llu,\"signal_generated_right_nonzero_delta\":%llu,"
        "\"signal_generated_peak_l\":%u,\"signal_generated_peak_r\":%u,"
        "\"signal_queued_frames_delta\":%llu,\"signal_queued_nonzero_frames_delta\":%llu,"
        "\"signal_queued_peak_l\":%u,\"signal_queued_peak_r\":%u,"
        "\"signal_unavailable_frames_delta\":%llu,\"signal_oversize_frames_delta\":%llu}\n",
        RGDS_P3_DIAG_SCHEMA,(unsigned long long)now_ns,
        (unsigned long long)clock->logic_updates,reset,
        (unsigned long long)g.audio_cum_pumps,(unsigned long long)g.audio_cum_pump_ns,
        (unsigned long long)g.audio_cum_pump_peak,(unsigned long long)g.audio_cum_gap_peak,
        (unsigned long long)g.audio_cum_opp_skipped,(unsigned long long)g.audio_cum_deadline,
        (unsigned long long)g.audio_cum_boundary,(unsigned long long)g.audio_cum_wait,
        (unsigned long long)g.audio_cum_late_peak,
        (unsigned long long)queue->samples,(unsigned long long)queue->low_samples,
        (unsigned long long)queue->empty_samples,queue->min_frames,queue->max_frames,
        stats->prime_target_frames,stats->queued_frames,stats->device_buffer_frames,stats->started,
        (unsigned long long)stats->submitted_frames,(unsigned long long)stats->rejected_frames,
        (unsigned long long)stats->resyncs,(unsigned long long)stats->prime_completions,
        stats->empty_queue_observations,stats->rejected_submissions,
        (unsigned long long)gen_frames,(unsigned long long)gen_nz,
        (unsigned long long)gen_l,(unsigned long long)gen_r,
        signal->generated.left_peak,signal->generated.right_peak,
        (unsigned long long)que_frames,(unsigned long long)que_nz,
        signal->queued.left_peak,signal->queued.right_peak,
        (unsigned long long)unavail,(unsigned long long)oversize);
    if(n>0&&(size_t)n<sizeof line)write_line(&g.audio,line,n);
    g.audio_windows++;
    g.sig_prev=*signal;g.have_sig_prev=1;
    rgds_p3_diag_set_context(6u,(unsigned)clock->logic_updates);
}
void rgds_p3_diag_event(const char *event,uint64_t now_ns,int detail){
    if(!g.active||!event)return;
    if(!now_ns)now_ns=mono_ns();
    char line[512];
    int n=snprintf(line,sizeof line,
        "{\"schema\":%d,\"kind\":\"event\",\"event\":\"%s\",\"domain\":\"CLOCK_MONOTONIC\","
        "\"mono_ns\":%llu,\"detail\":%d}\n",RGDS_P3_DIAG_SCHEMA,event,
        (unsigned long long)now_ns,detail);
    if(n>0&&(size_t)n<sizeof line)write_line(&g.performance,line,n);
    g.event_count++;
}
void rgds_p3_diag_error(const char *message){
    if(!g.active)return;
    append_error(message);
}
