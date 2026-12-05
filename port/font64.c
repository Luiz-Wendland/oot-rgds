#include "font64.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_NODES=8192, LOOP=1, BOOK, SAMPLE, INSTRUMENT, DRUM, ENVELOPE };
typedef struct {uint32_t offset;unsigned type;void *ptr;unsigned sample_index;} Node;
typedef struct {
    const uint8_t *wire;uint8_t *arena;
    size_t bytes,capacity,used;
    Font64Resolve resolve;void *user;Node *nodes;
    unsigned samples;int failed;
} Decode;
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static uint16_t be16(const uint8_t *p){return (uint16_t)(((unsigned)p[0]<<8)|p[1]);}
static int range(Decode *d,uint32_t off,size_t size){
    if(off>d->bytes||size>d->bytes-off){d->failed=1;return 0;}return 1;
}
static void *alloc(Decode *d,size_t n){
    if(d->used>SIZE_MAX-7){d->failed=1;return NULL;}
    size_t off=(d->used+7)&~(size_t)7;
    if(off>d->capacity||n>d->capacity-off){d->failed=1;return NULL;}
    void *p=d->arena+off;memset(p,0,n);d->used=off+n;return p;
}
static void *node(Decode *d,uint32_t off,unsigned type,size_t bytes,int *fresh){
    *fresh=0;
    if(d->failed||!off||(off&(type==ENVELOPE?1u:3u))){d->failed=1;return NULL;}
    unsigned h=(off*2654435761u)&(MAX_NODES-1);
    for(unsigned i=0;i<MAX_NODES;i++,h=(h+1)&(MAX_NODES-1)){
        Node *n=&d->nodes[h];
        if(n->ptr&&n->offset==off){
            if(n->type!=type){d->failed=1;return NULL;}return n->ptr;
        }
        if(!n->ptr){
            void *p=alloc(d,bytes);if(!p)return NULL;
            *n=(Node){.offset=off,.type=type,.ptr=p,.sample_index=type==SAMPLE?d->samples++:0};*fresh=1;return p;
        }
    }
    d->failed=1;return NULL;
}
/* The live ADSR index is u8. Follow reachable commands, including GOTO
 * targets, and convert the full reachable span to native s16. Do not scan
 * unrelated trailing wire bytes or assume the first negative delay ends it.
 * GOTO-only cycles would spin in the donor's immediate retry loop. */
static Font64Envelope *envelope(Decode *d,uint32_t off){
    if(!off)return NULL;
    if((off&1u)||!range(d,off,4)){d->failed=1;return NULL;}
    uint8_t seen[256]={0},chain[256]={0};
    unsigned i=0,count=0;
    for(;;){
        if(i>=256||!range(d,off,4u*(i+1))){d->failed=1;return NULL;}
        if(chain[i]){d->failed=1;return NULL;}
        const uint8_t *p=d->wire+off+4u*i;
        int16_t delay=(int16_t)be16(p),arg=(int16_t)be16(p+2);
        if(seen[i]&&delay!=-2)break;
        seen[i]=1;if(count<i+1)count=i+1;
        if(delay==0||delay==-1||delay==-3)break; /* stop/hang/restart */
        if(delay==-2){
            if(arg<0||arg>=256){d->failed=1;return NULL;}
            chain[i]=1;i=(unsigned)arg;
        }else if(delay>0){
            memset(chain,0,sizeof chain);i++;
        }else{d->failed=1;return NULL;}
    }
    int fresh;
    Font64Envelope *env=node(d,off,ENVELOPE,count*sizeof *env,&fresh);
    if(env&&fresh)for(i=0;i<count;i++){
        const uint8_t *p=d->wire+off+4u*i;
        env[i].delay=(int16_t)be16(p);env[i].arg=(int16_t)be16(p+2);
    }
    return env;
}
static Font64Loop *loop(Decode *d,uint32_t off){
    if(!off)return NULL;
    if(!range(d,off,16))return NULL;
    const uint8_t *p=d->wire+off;uint32_t count=be32(p+8);
    if(count&&!range(d,off,48))return NULL;
    if(be32(p)>be32(p+4)){d->failed=1;return NULL;}
    int fresh;Font64Loop *l=node(d,off,LOOP,sizeof *l,&fresh);
    if(l&&fresh){
        l->start=be32(p);l->end=be32(p+4);l->count=count;memcpy(l->reserved,p+12,4);
        if(count)for(unsigned i=0;i<16;i++)l->state[i]=(int16_t)be16(p+16+2*i);
    }
    return l;
}
static Font64Book *book(Decode *d,uint32_t off){
    if(!off)return NULL;
    if(!range(d,off,8))return NULL;
    const uint8_t *p=d->wire+off;uint32_t order=be32(p),pred=be32(p+4);
    if(!order||order>16||!pred||pred>16){d->failed=1;return NULL;}
    size_t n=8u*order*pred,bytes=offsetof(Font64Book,coefficients)+2*n;
    if(!range(d,off,8+2*n))return NULL;
    int fresh;Font64Book *b=node(d,off,BOOK,bytes,&fresh);
    if(b&&fresh){
        b->order=(int32_t)order;b->predictors=(int32_t)pred;
        for(size_t i=0;i<n;i++)b->coefficients[i]=(int16_t)be16(p+8+2*i);
    }
    return b;
}
static Font64Sample *sample(Decode *d,uint32_t off){
    if(!off)return NULL;
    if(!range(d,off,16))return NULL;
    int fresh;Font64Sample *s=node(d,off,SAMPLE,sizeof *s,&fresh);
    if(!s||!fresh)return s;
    const uint8_t *p=d->wire+off;uint32_t bits=be32(p),size=bits&0xffffffu;
    unsigned codec=bits>>28,bank=(bits>>26)&3u,medium=bank;
    uintptr_t address=0;
    if(codec>5||(bits&(1u<<24))){d->failed=1;return NULL;}
    if(size&&(!d->resolve||!d->resolve(d->user,bank,be32(p+4),size,&address,&medium)||medium>3)){
        d->failed=1;return NULL;
    }
    s->flags=codec|(medium<<4)|(((bits>>25)&1u)<<6)|(size?128u:0u)|(size<<8);
    s->sampleAddr=(uint8_t*)address;
    s->loop=loop(d,be32(p+8));s->book=book(d,be32(p+12));
    return s;
}
static Font64Tuned tuned(Decode *d,uint32_t off,int follow){
    Font64Tuned t={0};
    if(!range(d,off,8))return t;
    uint32_t bits=be32(d->wire+off+4);memcpy(&t.tuning,&bits,4);
    if(!isfinite(t.tuning)){d->failed=1;return t;}
    if(follow)t.sample=sample(d,be32(d->wire+off));
    return t;
}
static Font64Instrument *instrument(Decode *d,uint32_t off){
    if(!off)return NULL;
    if(!range(d,off,32))return NULL;
    int fresh;Font64Instrument *i=node(d,off,INSTRUMENT,sizeof *i,&fresh);
    if(!i||!fresh)return i;
    const uint8_t *p=d->wire+off;
    if(p[0]||p[1]>p[2]||p[2]>127){d->failed=1;return NULL;}
    i->relocated=1;i->lo=p[1];i->hi=p[2];i->decay=p[3];i->envelope=envelope(d,be32(p+4));
    i->low=tuned(d,off+8,i->lo!=0);
    i->normal=tuned(d,off+16,1);
    i->high=tuned(d,off+24,i->hi!=127);
    return i;
}
static Font64Drum *drum(Decode *d,uint32_t off){
    if(!off)return NULL;
    if(!range(d,off,16))return NULL;
    int fresh;Font64Drum *s=node(d,off,DRUM,sizeof *s,&fresh);
    if(!s||!fresh)return s;
    const uint8_t *p=d->wire+off;
    if(p[2]||p[1]>127){d->failed=1;return NULL;}
    s->decay=p[0];s->pan=p[1];s->relocated=1;
    s->tuned=tuned(d,off+4,1);s->envelope=envelope(d,be32(p+12));
    return s;
}
int font64_decode(const void *wire,size_t bytes,unsigned ni,unsigned nd,unsigned ns,
                  void *arena,size_t capacity,Font64Resolve resolve,void *user,Font64View *out){
    if(!out)return 0;
    memset(out,0,sizeof *out);
    if(!wire||!arena||((uintptr_t)arena&7)||bytes<8||bytes>UINT32_MAX||
       ni>126||nd>255||ns>65535||8u+4u*ni>bytes||bytes>capacity)return 0;
    uintptr_t w=(uintptr_t)wire,a=(uintptr_t)arena;
    if(w<=a?a-w<bytes:w-a<capacity)return 0;
    Decode d={.wire=wire,.arena=arena,.bytes=bytes,.capacity=capacity,.resolve=resolve,.user=user};
    d.nodes=calloc(MAX_NODES,sizeof *d.nodes);if(!d.nodes)return 0;
    Font64View v={.num_instruments=ni,.num_drums=nd,.num_sfx=ns};
    v.instruments=alloc(&d,(size_t)ni*sizeof *v.instruments);
    v.drums=alloc(&d,(size_t)nd*sizeof *v.drums);
    v.sfx=alloc(&d,(size_t)ns*sizeof *v.sfx);
    uint32_t drums=be32(d.wire),sfx=be32(d.wire+4);
    if((nd&&(!drums||(drums&3u)||!range(&d,drums,4u*nd)))||
       (ns&&(!sfx||(sfx&3u)||!range(&d,sfx,8u*ns))))d.failed=1;
    if(!d.failed){
        for(unsigned i=0;i<nd&&!d.failed;i++)v.drums[i]=drum(&d,be32(d.wire+drums+4*i));
        for(unsigned i=0;i<ns&&!d.failed;i++)v.sfx[i].tuned=tuned(&d,sfx+8*i,1);
        for(unsigned i=0;i<ni&&!d.failed;i++)v.instruments[i]=instrument(&d,be32(d.wire+8+4*i));
    }
    if(!d.failed){
        v.samples=alloc(&d,(size_t)d.samples*sizeof *v.samples);
        if(!d.failed){
            for(unsigned i=0;i<MAX_NODES;i++)
                if(d.nodes[i].ptr&&d.nodes[i].type==SAMPLE)
                    v.samples[d.nodes[i].sample_index]=d.nodes[i].ptr;
        }
    }
    v.sample_count=d.samples;v.used=d.used;
    free(d.nodes);
    if(d.failed)return 0;
    *out=v;return 1;
}
