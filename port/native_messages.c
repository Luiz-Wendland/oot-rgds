#include "native_messages.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Span {unsigned offset,length;};
#include "rgds_message_spans.h"
struct Bank {const unsigned char *base,*end;const struct Span *spans;unsigned count,bytes;};
#define BANK(lang,UP) {__rgds_asset_##lang##_message_data_static_start, __rgds_asset_##lang##_message_data_static_end, lang##_spans, sizeof lang##_spans/sizeof lang##_spans[0], UP##_GROUP_BYTES}
static const struct Bank banks[]={BANK(jpn,JPN),BANK(nes,NES),BANK(staff,STAFF)};
static const struct Bank *get_bank(unsigned id){
    if(id>=sizeof banks/sizeof banks[0])return NULL;
    const struct Bank *b=banks+id;
    if((uintptr_t)b->end<(uintptr_t)b->base||(uintptr_t)b->end-(uintptr_t)b->base!=b->bytes)return NULL;
    return b;
}
static const struct Span *find(const struct Bank *b,unsigned off){
    unsigned lo=0,hi=b->count;
    while(lo<hi){unsigned mid=lo+(hi-lo)/2;if(b->spans[mid].offset<off)lo=mid+1;else hi=mid;}
    return lo<b->count&&b->spans[lo].offset==off?&b->spans[lo]:NULL;
}
int PortRgds_MessageSpan(unsigned bank,const void *ptr,unsigned *offset,unsigned *length){
    const struct Bank *b=get_bank(bank);
    if(!b||!offset||!length||(uintptr_t)ptr<(uintptr_t)b->base||(uintptr_t)ptr>=(uintptr_t)b->end)return 0;
    const struct Span *s=find(b,(unsigned)((uintptr_t)ptr-(uintptr_t)b->base));
    if(!s)return 0;
    *offset=s->offset;*length=s->length;return 1;
}
int PortRgds_CopyMessage(unsigned bank,unsigned off,unsigned length,void *dst,unsigned capacity){
    const struct Bank *b=get_bank(bank);
    if(!b||!dst||!length||length>capacity||off>=b->bytes||length>b->bytes-off)return 0;
    const struct Span *s=find(b,off);
    if(!s||s->length!=length)return 0;
    const unsigned char *p=b->base+off;
    /* MSG(...) explicitly appends the final control code. No string scan,
     * guessed padding, or pointer subtraction between unrelated arrays. */
    if(bank==RGDS_MSG_JPN){
        if(length<2||(length&1)||p[length-2]!=0x81||p[length-1]!=0x70)return 0;
        for(unsigned i=0;i<length;i+=2){
            uint16_t word=(uint16_t)((p[i]<<8)|p[i+1]);
            memcpy((unsigned char*)dst+i,&word,sizeof word);
        }
    }else{
        if(p[length-1]!=2)return 0;
        memcpy(dst,p,length);
    }
    return 1;
}
void PortRgds_MessageFault(const char *why,unsigned bank,unsigned value){
    fprintf(stderr,"[native-message] %s bank=%u value=0x%x\n",why,bank,value);
    exit(1);
}
