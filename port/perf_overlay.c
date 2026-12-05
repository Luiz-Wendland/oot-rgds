#define _POSIX_C_SOURCE 200809L
#include "perf_overlay.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <glob.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define NS UINT64_C(1000000000)
#define GAP_NS (3*NS)
#define RING 4096u
struct Cpu { uint64_t ticks[8]; int valid; };
struct Counter { uint64_t n; int valid; };
struct Engine {
    uint64_t client,frag,tiler,at; int valid,frag_ok,tiler_ok;
    struct Counter frag_cycles,tiler_cycles,frag_max,tiler_max,frag_cur,tiler_cur;
    struct Counter total,resident,active,shared,purgeable;
};
struct Raw {
    uint64_t at,proc_ns,logic,draws,interp,swaps,presentation_epoch;
    int proc_ok;
    struct Cpu cpu;
    struct Cpu cores[RGDS_PERF_MAX_CORES];
    struct Engine engine;
    int profiling;
};
static struct {
    int enabled,ready,have_raw,dirty,audio_valid;
    uint32_t audio_underruns,audio_drops;
    uint64_t last_discovery;
    struct Raw prev;
    struct RgdsPerfSnapshot snapshot;
    struct RgdsPerfStats stats;
    char gpu_profile[512],gpu_freq[512],cpu_temp[512],gpu_temp[512],cpu_type[32],gpu_type[32];
    uint8_t pixels[RGDS_PERF_W*RGDS_PERF_H*4u];
    GLuint texture;
    int texture_height;
} p;

static uint64_t time_ns(clockid_t id){
    struct timespec t;
    if(clock_gettime(id,&t)||t.tv_sec<0)return 0;
    return (uint64_t)t.tv_sec*NS+(uint64_t)t.tv_nsec;
}
static struct RgdsPerfValue value(double n){
    return (struct RgdsPerfValue){n,1};
}
static int path_join(char *out,size_t cap,const char *base,const char *tail){
    int n=snprintf(out,cap,"%s/%s",base,tail);
    return n>0&&(size_t)n<cap;
}
static int line_file(const char *path,char *line,size_t cap){
    FILE *f=fopen(path,"r");if(!f)return 0;
    int ok=fgets(line,(int)cap,f)!=NULL&&!ferror(f);
    if(ok&&!strchr(line,'\n')&&!feof(f))ok=0;
    fclose(f);
    if(ok)line[strcspn(line,"\r\n")]=0;
    return ok;
}
static int parse_u64(const char *s,uint64_t *v){
    while(isspace((unsigned char)*s))s++;
    if(!isdigit((unsigned char)*s))return 0;
    errno=0;char *end;unsigned long long n=strtoull(s,&end,10);
    if(errno||s==end)return 0;
    while(isspace((unsigned char)*end))end++;
    if(*end)return 0;
    *v=(uint64_t)n;return 1;
}
static int read_u64(const char *path,uint64_t *v){
    char line[128];return line_file(path,line,sizeof line)&&parse_u64(line,v);
}
static struct Cpu parse_cpu_line(const char *line,const char *prefix){
    struct Cpu c={{0},0};
    size_t plen=strlen(prefix);
    if(strncmp(line,prefix,plen))return c;
    const char *s=line+plen;
    for(unsigned i=0;i<8;i++){
        while(isspace((unsigned char)*s))s++;
        if(!isdigit((unsigned char)*s))return c;
        errno=0;char *end;unsigned long long n=strtoull(s,&end,10);
        if(errno||end==s||(*end&&!isspace((unsigned char)*end)))return c;
        c.ticks[i]=(uint64_t)n;s=end;
    }
    c.valid=1;return c;
}
static void read_cpus(struct Cpu *total,struct Cpu cores[RGDS_PERF_MAX_CORES]){
    *total=(struct Cpu){{0},0};
    for(unsigned i=0;i<RGDS_PERF_MAX_CORES;i++)cores[i]=(struct Cpu){{0},0};
    FILE *f=fopen("/proc/stat","r");
    if(!f)return;
    char line[512];
    while(fgets(line,sizeof line,f)){
        if(!strncmp(line,"cpu ",4)){*total=parse_cpu_line(line,"cpu ");continue;}
        if(!strncmp(line,"cpu",3)&&isdigit((unsigned char)line[3])){
            unsigned idx=(unsigned)(line[3]-'0');
            if(idx<RGDS_PERF_MAX_CORES&&!isdigit((unsigned char)line[4])){
                char pfx[8];snprintf(pfx,sizeof pfx,"cpu%u ",idx);
                cores[idx]=parse_cpu_line(line,pfx);
            }
        }
    }
    fclose(f);
}
static struct RgdsPerfValue cpu_delta(struct Cpu a,struct Cpu b){
    if(!a.valid||!b.valid)return (struct RgdsPerfValue){0,0};
    double total=0,busy=0;
    for(unsigned i=0;i<8;i++){
        if(b.ticks[i]<a.ticks[i])return (struct RgdsPerfValue){0,0};
        double d=(double)(b.ticks[i]-a.ticks[i]);total+=d;
        if(i!=3&&i!=4&&i!=7)busy+=d; /* idle, iowait, steal not executing */
    }
    return total>0?value(100*busy/total):(struct RgdsPerfValue){0,0};
}
static int kb_field(const char *line,const char *key,uint64_t *v){
    size_t k=strlen(key);if(strncmp(line,key,k))return 0;
    const char *s=line+k;while(isspace((unsigned char)*s))s++;
    if(!isdigit((unsigned char)*s))return 0;
    errno=0;char *end;unsigned long long n=strtoull(s,&end,10);
    if(errno||end==s)return 0;
    while(*end==' '||*end=='\t')end++;
    if(strncmp(end,"kB",2))return 0;
    end+=2;while(isspace((unsigned char)*end))end++;
    if(*end)return 0;
    *v=(uint64_t)n;return 1;
}
static void memory(struct RgdsPerfSnapshot *s){
    char line[256];uint64_t rss=0,total=0,avail=0;
    int have_rss=0,have_total=0,have_avail=0;
    FILE *f=fopen("/proc/self/status","r");
    if(f){while(fgets(line,sizeof line,f))if(kb_field(line,"VmRSS:",&rss)){have_rss=1;break;}
        if(ferror(f))have_rss=0;
        fclose(f);}
    f=fopen("/proc/meminfo","r");
    if(f){while(fgets(line,sizeof line,f)){
        if(kb_field(line,"MemTotal:",&total))have_total=1;
        if(kb_field(line,"MemAvailable:",&avail))have_avail=1;
        if(have_total&&have_avail)break;
    }if(ferror(f))have_total=have_avail=0;
        fclose(f);}
    if(have_rss)s->rss_mib=value(rss/1024.0);
    if(have_total&&total)s->total_mib=value(total/1024.0);
    if(have_total&&have_avail&&total&&avail<=total)s->used_mib=value((total-avail)/1024.0);
}
static int driver_panfrost(const char *dir){
    char path[512],target[512];
    if(!path_join(path,sizeof path,dir,"device/driver"))return 0;
    ssize_t n=readlink(path,target,sizeof target-1);
    if(n<=0||(size_t)n>=sizeof target-1)return 0;
    target[n]=0;const char *base=strrchr(target,'/');
    return !strcmp(base?base+1:target,"panfrost");
}
static void discover(uint64_t now){
    p.last_discovery=now;
    p.gpu_profile[0]=p.gpu_freq[0]=p.cpu_temp[0]=p.gpu_temp[0]=p.cpu_type[0]=p.gpu_type[0]=0;
    glob_t g={0};unsigned matches=0;
    if(!glob("/sys/class/devfreq/*",0,NULL,&g)){
        for(size_t i=0;i<g.gl_pathc;i++){
            if(driver_panfrost(g.gl_pathv[i])){
                if(++matches==1){
                    if(!path_join(p.gpu_profile,sizeof p.gpu_profile,g.gl_pathv[i],"device/profiling"))p.gpu_profile[0]=0;
                    if(!path_join(p.gpu_freq,sizeof p.gpu_freq,g.gl_pathv[i],"cur_freq"))p.gpu_freq[0]=0;
                }
            }
        }
    }globfree(&g);if(matches!=1)p.gpu_profile[0]=p.gpu_freq[0]=0;
    memset(&g,0,sizeof g);unsigned cpu_matches=0,gpu_matches=0;
    if(!glob("/sys/class/thermal/thermal_zone*",0,NULL,&g)){
        for(size_t i=0;i<g.gl_pathc;i++){
            char path[512],type[32],temp[512];
            if(!path_join(path,sizeof path,g.gl_pathv[i],"type")||!line_file(path,type,sizeof type)
               ||!path_join(temp,sizeof temp,g.gl_pathv[i],"temp"))continue;
            if(!strcmp(type,"cpu-thermal")||!strcmp(type,"soc-thermal")){
                if(++cpu_matches==1){strcpy(p.cpu_temp,temp);strcpy(p.cpu_type,type);}
            }else if(!strcmp(type,"gpu-thermal")){
                if(++gpu_matches==1){strcpy(p.gpu_temp,temp);strcpy(p.gpu_type,type);}
            }
        }
    }globfree(&g);
    if(cpu_matches!=1)p.cpu_temp[0]=p.cpu_type[0]=0;
    if(gpu_matches!=1)p.gpu_temp[0]=p.gpu_type[0]=0;
    /* Log exact sources, not an assumed zone index or device address. */
    fprintf(stderr,"[perf-source] gpu_profiling=%s gpu_clock=%s temp_cpu_soc=%s:%s temp_gpu=%s:%s\n",
        p.gpu_profile[0]?p.gpu_profile:"N/A",p.gpu_freq[0]?p.gpu_freq:"N/A",
        p.cpu_type[0]?p.cpu_type:"N/A",p.cpu_temp[0]?p.cpu_temp:"N/A",
        p.gpu_type[0]?p.gpu_type:"N/A",p.gpu_temp[0]?p.gpu_temp:"N/A");
}
static struct RgdsPerfValue temperature(const char *path){
    char line[64];if(!*path||!line_file(path,line,sizeof line))return (struct RgdsPerfValue){0,0};
    errno=0;char *end;long n=strtol(line,&end,10);
    if(errno||end==line||*end||n<-40000||n>150000)return (struct RgdsPerfValue){0,0};
    return value(n/1000.0);
}
/* fdinfo is per DRM client, never system GPU busy. Profiling is optional
 * and usually off upstream; do not enable it or interpret absent counters. */
static int engine_ns(const char *line,const char *key,uint64_t *out){
    size_t n=strlen(key);if(strncmp(line,key,n))return 0;
    const char *s=line+n;while(isspace((unsigned char)*s))s++;
    if(!isdigit((unsigned char)*s))return 0;
    errno=0;char *end;unsigned long long v=strtoull(s,&end,10);
    if(errno||end==s)return 0;
    while(*end==' '||*end=='\t')end++;
    if(strncmp(end,"ns",2))return 0;
    end+=2;while(isspace((unsigned char)*end))end++;
    if(*end)return 0;
    *out=(uint64_t)v;return 1;
}
/* Exact DRM fdinfo keys and units, as emitted by Linux v7.2.7.
 * Memory units default to bytes; KiB/MiB are binary. Never parse generic
 * "GPU utilization" or assume clocks are percentages. */
static int drm_counter(const char *line,const char *key,struct Counter *v,int kind){
    size_t k=strlen(key);if(strncmp(line,key,k))return 0;
    v->valid=0;
    const char *s=line+k;while(isspace((unsigned char)*s))s++;
    if(!isdigit((unsigned char)*s))return 1;
    errno=0;char *end;unsigned long long n=strtoull(s,&end,10);
    if(errno||end==s)return 1;
    while(isspace((unsigned char)*end))end++;
    uint64_t mul=1;
    if(kind==1){if(!strcmp(end,"KiB"))mul=1024;else if(!strcmp(end,"MiB"))mul=1048576;else if(*end)return 1;}
    else if(kind==2){if(strcmp(end,"Hz"))return 1;}
    else if(*end)return 1;
    if(n>UINT64_MAX/mul)return 1;
    v->n=(uint64_t)n*mul;v->valid=1;return 1;
}
static struct Counter common_frequency(struct Counter a,struct Counter b){
    if(a.valid&&b.valid&&a.n!=b.n)return (struct Counter){0,0};
    struct Counter v=a.valid?a:b;
    if(!v.n)v.valid=0;
    return v;
}
static struct RgdsPerfValue counter_scaled(struct Counter c,double scale){
    return c.valid?value(c.n/scale):(struct RgdsPerfValue){0,0};
}
static struct Engine parse_fdinfo(FILE *f){
    struct Engine e={0};char line[256];int driver=0,id=0,frag=0,tiler=0;
    while(fgets(line,sizeof line,f)){
        line[strcspn(line,"\r\n")]=0;
        if(!strncmp(line,"drm-driver:",11)){
            const char *v=line+11;while(isspace((unsigned char)*v))v++;
            driver=!strcmp(v,"panfrost");
        }else if(!strncmp(line,"drm-client-id:",14))id=parse_u64(line+14,&e.client);
        else if(engine_ns(line,"drm-engine-fragment:",&e.frag))frag=1;
        else if(engine_ns(line,"drm-engine-vertex-tiler:",&e.tiler))tiler=1;
        else if(drm_counter(line,"drm-cycles-fragment:",&e.frag_cycles,0)){}
        else if(drm_counter(line,"drm-cycles-vertex-tiler:",&e.tiler_cycles,0)){}
        else if(drm_counter(line,"drm-maxfreq-fragment:",&e.frag_max,2)){}
        else if(drm_counter(line,"drm-maxfreq-vertex-tiler:",&e.tiler_max,2)){}
        else if(drm_counter(line,"drm-curfreq-fragment:",&e.frag_cur,2)){}
        else if(drm_counter(line,"drm-curfreq-vertex-tiler:",&e.tiler_cur,2)){}
        else if(drm_counter(line,"drm-total-memory:",&e.total,1)){}
        else if(drm_counter(line,"drm-resident-memory:",&e.resident,1)){}
        else if(drm_counter(line,"drm-active-memory:",&e.active,1)){}
        else if(drm_counter(line,"drm-shared-memory:",&e.shared,1)){}
        else if(drm_counter(line,"drm-purgeable-memory:",&e.purgeable,1)){}

    }
    e.valid=!ferror(f)&&driver&&id;e.frag_ok=frag;e.tiler_ok=tiler;return e;
}
static struct Engine read_engine(void){
    struct Engine result={0};DIR *dir=opendir("/proc/self/fdinfo");
    if(!dir)return result;
    struct dirent *entry;
    while((entry=readdir(dir))){
        uint64_t fd;char path[128];
        if(!parse_u64(entry->d_name,&fd)||fd>INT32_MAX)continue;
        if(!path_join(path,sizeof path,"/proc/self/fdinfo",entry->d_name))continue;
        FILE *f=fopen(path,"r");if(!f)continue;
        struct Engine e=parse_fdinfo(f);fclose(f);e.at=time_ns(CLOCK_MONOTONIC);
        if(!e.valid)continue;
        if(!result.valid)result=e;
        else if(e.client!=result.client){result.valid=0;break;} /* ambiguous clients */
        else if((e.frag_ok&&!result.frag_ok)||(e.tiler_ok&&!result.tiler_ok))result=e;
        /* Duplicate descriptors for the same client are not additive. */
    }
    closedir(dir);return result;
}
static struct RgdsPerfValue engine_delta(uint64_t a,uint64_t b,uint64_t dt){
    /* Panfrost charges queued-to-completed job time. Pipelining and IRQ
     * latency can yield >100%; do not clamp or pretend that is occupancy. */
    if(!dt||b<a||b-a>dt)return (struct RgdsPerfValue){0,0};
    return value(100.0*(double)(b-a)/dt);
}
/* DRM usage-stats defines delta cycles / (delta wall seconds * max Hz).
 * This is a peak-frequency-relative estimate, distinct from time active.
 * Panfrost's cycle attribution is approximate; reject impossible ratios. */
static struct RgdsPerfValue peak_delta(struct Counter a,struct Counter b,
        struct Counter max_a,struct Counter max_b,uint64_t dt){
    if(!a.valid||!b.valid||!max_a.valid||!max_b.valid||!max_a.n||
       max_a.n!=max_b.n||!dt||b.n<a.n)return (struct RgdsPerfValue){0,0};
    double pct=100.0*(double)(b.n-a.n)*1e9/((double)dt*(double)max_b.n);
    return pct<=100.0?value(pct):(struct RgdsPerfValue){0,0};
}
static int profiling_state(void){
    uint64_t n;
    return p.gpu_profile[0]&&read_u64(p.gpu_profile,&n)&&n<=1?(int)n:-1;
}
static int cmp_u64(const void *a,const void *b){
    uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return x<y?-1:x>y;
}
static void recent_intervals(const uint64_t *ring,size_t count,size_t cursor,uint64_t delta,
    struct RgdsPerfValue *mean,struct RgdsPerfValue *p95){
    if(!delta||delta>RING||delta>count||count>RING||cursor>=RING)return;
    uint64_t ordered[RING];size_t n=(size_t)delta;double sum=0;
    for(size_t i=0;i<n;i++){
        uint64_t v=ring[(cursor+RING-n+i)%RING];ordered[i]=v;sum+=(double)v;
    }
    qsort(ordered,n,sizeof ordered[0],cmp_u64);
    *mean=value(sum/n/1e6);*p95=value(ordered[(95*n+99)/100-1]/1e6);
}
static void frame_delta(const struct Raw *a,const struct Raw *b,const struct RgdsFrameClock *c,
                        struct RgdsPerfSnapshot *s,int detailed){
    uint64_t dt=b->at-a->at;
    if(b->presentation_epoch!=a->presentation_epoch||!dt||b->logic<a->logic||b->draws<a->draws||b->swaps<a->swaps)return;
    uint64_t nl=b->logic-a->logic,nd=b->draws-a->draws,ns=b->swaps-a->swaps;
    s->logic_hz=value((double)nl*NS/dt);s->draw_fps=value((double)nd*NS/dt);
    s->swap_hz=value((double)ns*NS/dt);
    if(b->interp>=a->interp)s->interp_hz=value((double)(b->interp-a->interp)*NS/dt);
    if(!detailed)return;
    recent_intervals(c->intervals_ns,c->interval_count,c->interval_cursor,nd,
        &s->draw_mean_ms,&s->draw_p95_ms);
    recent_intervals(c->swap_intervals_ns,c->swap_interval_count,c->swap_interval_cursor,ns,
        &s->swap_mean_ms,&s->swap_p95_ms);
}

static void format_value(char *out,size_t cap,struct RgdsPerfValue v,int decimals,const char *unit){
    if(!v.valid){snprintf(out,cap,"N/A");return;}
    int n=snprintf(out,cap,"%.*f%s",decimals,v.value,unit);
    if(n<0||(size_t)n>=cap)snprintf(out,cap,"N/A");
}
static void row(char out[RGDS_PERF_COLS+1],const char *fmt,...){
    va_list ap;va_start(ap,fmt);vsnprintf(out,RGDS_PERF_COLS+1,fmt,ap);va_end(ap);
}
void rgds_perf_overlay_format(const struct RgdsPerfSnapshot *s,
                             char lines[RGDS_PERF_ROWS][RGDS_PERF_COLS+1]){
    if(!s||!lines)return;
    char a[10],b[10],c[10];
#define F(dst,field,dp,unit) format_value(dst,sizeof dst,s->field,dp,unit)
    F(a,swap_hz,1,"");
    row(lines[0],"PRESENTATION %s/S HOST",a);
    F(a,logic_hz,1," HZ");row(lines[1],"LOGIC %s PANEL FPS N/A",a);
    F(a,draw_mean_ms,1,"");F(b,draw_p95_ms,1,"");row(lines[2],"DRAW INT MS %s P95 %s",a,b);
    F(a,swap_mean_ms,1,"");F(b,swap_p95_ms,1,"");row(lines[3],"SWAP INT MS %s P95 %s",a,b);
    F(a,cpu_game_percent,0,"%");F(b,cpu_system_percent,0,"%");row(lines[4],"CPU GAME %s SYS %s",a,b);
    F(a,rss_mib,0,"");F(b,used_mib,0,"");F(c,total_mib,0,"");row(lines[5],"RAM MIB RSS %s SYS %s/%s",a,b,c);
    row(lines[6],"GPU SYS N/A PF PROF %s",s->gpu_profiling==1?"ON":s->gpu_profiling==0?"OFF":"N/A");
    F(a,gpu_fragment_percent,0,"%");F(b,gpu_tiler_percent,0,"%");
    row(lines[7],"GPU GAME EST F %s T %s",a,b);
    F(a,gpu_fragment_peak_percent,0,"%");F(b,gpu_tiler_peak_percent,0,"%");
    row(lines[8],"GPU PEAK EST F %s T %s",a,b);
    F(a,gpu_clock_mhz,0,"");F(b,gpu_max_mhz,0,"");row(lines[9],"GPU MHZ NOW %s MAX %s",a,b);
    F(a,gpu_mem_resident_mib,1,"");F(b,gpu_mem_total_mib,1,"");row(lines[10],"GPU MEM MIB RES %s TOT %s",a,b);
    F(a,gpu_mem_active_mib,1,"");F(b,gpu_mem_shared_mib,1,"");row(lines[11],"GPU MEM MIB ACT %s SHR %s",a,b);
    F(a,cpu_policy0_request_mhz,0,"MHZ");F(b,gpu_mem_purgeable_mib,1,"");row(lines[12],"CPU P0 %s GPU PURG %s",a,b);
    F(a,cpu_temp_c,1,"C");row(lines[13],"%s %s",s->cpu_sensor[0]?s->cpu_sensor:"CPU/SOC SENSOR",a);
    F(a,gpu_temp_c,1,"C");row(lines[14],"%s %s",s->gpu_sensor[0]?s->gpu_sensor:"GPU SENSOR",a);
    F(a,draw_fps,1,"");F(b,interp_hz,1,"");row(lines[15],"DRAW %s/S INTERP %s/S",a,b);
    char d[10];
    F(a,cpu_core_percent[0],0,"%");F(b,cpu_core_percent[1],0,"%");
    F(c,cpu_core_percent[2],0,"%");F(d,cpu_core_percent[3],0,"%");
    row(lines[16],"CORES %s %s %s %s",a,b,c,d);
    if(s->audio_valid)row(lines[17],"AUDIO UND %u DROP %u",s->audio_underruns,s->audio_drops);
    else row(lines[17],"AUDIO UND N/A DROP N/A");
#undef F
}
/* Original minimal 5x7 glyphs. No donor or proprietary assets. */
static const char glyph_chars[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-./%:=+?";
static const uint8_t glyphs[][7]={
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
    {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {0,0,0,31,0,0,0},{0,0,0,0,0,12,12},{1,2,2,4,8,8,16},
    {25,25,2,4,8,19,19},{0,12,12,0,12,12,0},{0,0,31,0,31,0,0},
    {0,4,4,31,4,4,0},{14,17,1,2,4,0,4}
};
_Static_assert(sizeof glyph_chars-1==sizeof glyphs/sizeof glyphs[0],"font table");
/* The simple mode never presents interpolation as a separate FPS rate. */
static void format_simple(const struct RgdsPerfSnapshot *s,char lines[RGDS_PERF_ROWS][RGDS_PERF_COLS+1]){
    memset(lines,0,RGDS_PERF_ROWS*(RGDS_PERF_COLS+1));
    char a[12],b[12];
    format_value(a,sizeof a,s->swap_hz,1,"");
    format_value(b,sizeof b,s->logic_hz,1,"");
    row(lines[0],"PRESENTATION %s/S HOST",a);
    row(lines[1],"LOGIC %s HZ",b);
}
static int overlay_height(void){return p.enabled==RGDS_PERF_SIMPLE?RGDS_PERF_SIMPLE_H:RGDS_PERF_H;}
static void rasterize(void){
    char lines[RGDS_PERF_ROWS][RGDS_PERF_COLS+1];
    if(p.enabled==RGDS_PERF_SIMPLE)format_simple(&p.snapshot,lines);
    else rgds_perf_overlay_format(&p.snapshot,lines);
    for(size_t i=0;i<sizeof p.pixels;i+=4){
        p.pixels[i]=12;p.pixels[i+1]=17;p.pixels[i+2]=20;p.pixels[i+3]=255;
    }
    for(unsigned r=0;r<(p.enabled==RGDS_PERF_SIMPLE?2u:RGDS_PERF_ROWS);r++){
        for(unsigned c=0;c<RGDS_PERF_COLS&&lines[r][c];c++){
            unsigned char ch=(unsigned char)toupper((unsigned char)lines[r][c]);
            if(ch==' ')continue;
            const char *at=strchr(glyph_chars,ch);if(!at)at=strchr(glyph_chars,'?');
            const uint8_t *bits=glyphs[at-glyph_chars];
            for(unsigned y=0;y<7;y++)for(unsigned x=0;x<5;x++)if(bits[y]&(16u>>x)){
                size_t index=((size_t)(2+r*8+y)*RGDS_PERF_W+3+c*6+x)*4;
                p.pixels[index]=r==0?250:180;p.pixels[index+1]=r==0?215:240;
                p.pixels[index+2]=r==0?115:190;
            }
        }
    }
    p.dirty=1;
}
void rgds_perf_overlay_set_mode(int enabled){
    if(enabled<RGDS_PERF_OFF||enabled>RGDS_PERF_DETAILED||p.enabled==enabled)return;
    p.enabled=enabled;p.ready=p.have_raw=p.dirty=0;p.last_discovery=0;
    memset(&p.snapshot,0,sizeof p.snapshot);
    memset(&p.prev,0,sizeof p.prev);
    /* Keep allocated GL texture until context shutdown; reuse on re-enable. */
}
void rgds_perf_overlay_set_enabled(int enabled){rgds_perf_overlay_set_mode(enabled?RGDS_PERF_DETAILED:RGDS_PERF_OFF);}
int rgds_perf_overlay_enabled(void){return !!p.enabled;}
int rgds_perf_overlay_mode(void){return p.enabled;}
const struct RgdsPerfSnapshot *rgds_perf_overlay_snapshot(void){return p.enabled&&p.ready?&p.snapshot:NULL;}
struct RgdsPerfStats rgds_perf_overlay_stats(void){return p.stats;}
const uint8_t *rgds_perf_overlay_pixels(void){return p.enabled&&p.ready?p.pixels:NULL;}
void rgds_perf_overlay_set_audio(uint32_t underruns,uint32_t drops){
    p.audio_underruns=underruns;p.audio_drops=drops;p.audio_valid=1;
}
void rgds_perf_overlay_update(uint64_t now,const struct RgdsFrameClock *c){
    if(!p.enabled||!c||!now)return;
    if(p.have_raw&&now>=p.prev.at&&now-p.prev.at<NS)return;
    uint64_t wall_start=time_ns(CLOCK_MONOTONIC),cpu_start=time_ns(CLOCK_THREAD_CPUTIME_ID);
    struct Raw b={0};b.at=now;b.logic=c->logic_updates;
    b.presentation_epoch=c->presentation_epoch;
    b.draws=c->canonical_draws+c->interpolated_draws-c->hidden_canonical;
    b.interp=c->interpolated_draws;b.swaps=c->swap_requests;
    struct RgdsPerfSnapshot s={0};s.sample_ns=now;s.gpu_profiling=-1;
    if(p.enabled==RGDS_PERF_SIMPLE){
        /* No /proc, sysfs, fdinfo, temperature, percentile sorting or
         * hardware discovery in the player-facing counter mode. */
        if(p.have_raw&&b.presentation_epoch==p.prev.presentation_epoch&&now>p.prev.at&&now-p.prev.at<=GAP_NS)
            frame_delta(&p.prev,&b,c,&s,0);
        goto publish;
    }
    struct timespec pt;
    if(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&pt)&&pt.tv_sec>=0){
        b.proc_ok=1;b.proc_ns=(uint64_t)pt.tv_sec*NS+(uint64_t)pt.tv_nsec;
    }
    if(!p.last_discovery||now<p.last_discovery||now-p.last_discovery>=10*NS)discover(now);
    read_cpus(&b.cpu,b.cores);b.profiling=profiling_state();b.engine=read_engine();
    s.gpu_profiling=b.profiling;
    s.audio_underruns=p.audio_underruns;s.audio_drops=p.audio_drops;s.audio_valid=p.audio_valid;
    /* Do not report a menu/suspend or mixed-rate interval as gameplay.
     * Maintain the existing <=1 Hz cadence; no extra sysfs reads. */
    if(p.have_raw&&b.presentation_epoch==p.prev.presentation_epoch&&now>p.prev.at&&now-p.prev.at<=GAP_NS){
        uint64_t dt=now-p.prev.at;
        frame_delta(&p.prev,&b,c,&s,1);
        if(b.proc_ok&&p.prev.proc_ok&&b.proc_ns>=p.prev.proc_ns)
            s.cpu_game_percent=value(100.0*(double)(b.proc_ns-p.prev.proc_ns)/dt);
        s.cpu_system_percent=cpu_delta(p.prev.cpu,b.cpu);
        for(unsigned i=0;i<RGDS_PERF_MAX_CORES;i++)
            s.cpu_core_percent[i]=cpu_delta(p.prev.cores[i],b.cores[i]);
        if(b.profiling!=0&&p.prev.profiling!=0&&b.profiling==p.prev.profiling&&
           b.engine.valid&&p.prev.engine.valid&&b.engine.client==p.prev.engine.client&&
           b.engine.at>p.prev.engine.at&&b.engine.at-p.prev.engine.at<=GAP_NS){
            uint64_t gpu_dt=b.engine.at-p.prev.engine.at;
            if(b.engine.frag_ok&&p.prev.engine.frag_ok)
                s.gpu_fragment_percent=engine_delta(p.prev.engine.frag,b.engine.frag,gpu_dt);
            if(b.engine.tiler_ok&&p.prev.engine.tiler_ok)
                s.gpu_tiler_percent=engine_delta(p.prev.engine.tiler,b.engine.tiler,gpu_dt);
            s.gpu_fragment_peak_percent=peak_delta(p.prev.engine.frag_cycles,b.engine.frag_cycles,p.prev.engine.frag_max,b.engine.frag_max,gpu_dt);
            s.gpu_tiler_peak_percent=peak_delta(p.prev.engine.tiler_cycles,b.engine.tiler_cycles,p.prev.engine.tiler_max,b.engine.tiler_max,gpu_dt);
        }
    }
    memory(&s);uint64_t hz;
    if(read_u64("/sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq",&hz)&&hz)
        s.cpu_policy0_request_mhz=value(hz/1000.0);
    if(p.gpu_freq[0]&&read_u64(p.gpu_freq,&hz)&&hz)s.gpu_clock_mhz=value(hz/1e6);
    if(b.engine.valid){
        if(!s.gpu_clock_mhz.valid)s.gpu_clock_mhz=counter_scaled(common_frequency(b.engine.frag_cur,b.engine.tiler_cur),1e6);
        s.gpu_max_mhz=counter_scaled(common_frequency(b.engine.frag_max,b.engine.tiler_max),1e6);
        s.gpu_mem_total_mib=counter_scaled(b.engine.total,1048576.0);
        s.gpu_mem_resident_mib=counter_scaled(b.engine.resident,1048576.0);
        s.gpu_mem_active_mib=counter_scaled(b.engine.active,1048576.0);
        s.gpu_mem_shared_mib=counter_scaled(b.engine.shared,1048576.0);
        s.gpu_mem_purgeable_mib=counter_scaled(b.engine.purgeable,1048576.0);
    }
    s.cpu_temp_c=temperature(p.cpu_temp);s.gpu_temp_c=temperature(p.gpu_temp);
    strcpy(s.cpu_sensor,p.cpu_type);strcpy(s.gpu_sensor,p.gpu_type);
publish:
    p.snapshot=s;p.prev=b;p.have_raw=p.ready=1;rasterize();
    uint64_t wall_end=time_ns(CLOCK_MONOTONIC),cpu_end=time_ns(CLOCK_THREAD_CPUTIME_ID);
    uint64_t cost=wall_end>=wall_start&&wall_start?wall_end-wall_start:0;
    p.stats.samples++;p.stats.sample_wall_ns+=cost;
    if(cost>p.stats.sample_wall_peak_ns)p.stats.sample_wall_peak_ns=cost;
    if(cpu_end>=cpu_start&&cpu_start)p.stats.sample_cpu_ns+=cpu_end-cpu_start;
}
int rgds_perf_overlay_compose(const struct rgds_gl_dispatch *gl,
    int fb_height,int x,int y,int w,int h,GLint flip_y){
    if(!p.enabled||!p.ready||!gl||flip_y<0||x<0||y<0||w<=0||h<=0||fb_height<h||y>fb_height-h)return 0;
    int scale=w>=640&&h>=480?2:1;
    int logical_h=overlay_height();
    int width=RGDS_PERF_W*scale,height=logical_h*scale,margin=4*scale;
    if(w<width+2*margin||h<height+2*margin)return 0;
    gl->ActiveTexture(GL_TEXTURE0);
    if(!p.texture){
        gl->GenTextures(1,&p.texture);
        if(!p.texture)return 0;
        gl->BindTexture(GL_TEXTURE_2D,p.texture);
        gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        p.texture_height=0;
    }else gl->BindTexture(GL_TEXTURE_2D,p.texture);
    if(p.texture_height!=logical_h){
        gl->TexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,RGDS_PERF_W,logical_h,0,
                       GL_RGBA,GL_UNSIGNED_BYTE,p.pixels);
        p.texture_height=logical_h;p.dirty=0;p.stats.texture_uploads++;
    }else if(p.dirty){
        gl->TexSubImage2D(GL_TEXTURE_2D,0,0,0,RGDS_PERF_W,logical_h,
            GL_RGBA,GL_UNSIGNED_BYTE,p.pixels);
        p.dirty=0;p.stats.texture_uploads++;
    }
    gl->Viewport(x+margin,fb_height-y-margin-height,width,height);
    gl->Uniform1i(flip_y,1);gl->DrawArrays(GL_TRIANGLES,0,3);
    p.stats.composition_draws++;return 1;
}
void rgds_perf_overlay_gl_close(const struct rgds_gl_dispatch *gl){
    if(gl&&p.texture)gl->DeleteTextures(1,&p.texture);
    p.texture=0;p.texture_height=0;p.dirty=p.ready;
}
