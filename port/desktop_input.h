#ifndef RGDS_DESKTOP_INPUT_H
#define RGDS_DESKTOP_INPUT_H
/* Private deterministic pad/tap replay at the real game input boundary.
 * Only the desktop platform opens this file. No save/state injection. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#define RGDS_INPUT_MAX 4096
struct RgdsInputEvent {
    unsigned first,last;
    uint16_t buttons;
    int x,y,tap_x,tap_y;
};
struct RgdsInputScript {
    struct RgdsInputEvent events[RGDS_INPUT_MAX];
    unsigned count,next,tick;
};
static int rgds_input_load(struct RgdsInputScript *s,const char *path){
    memset(s,0,sizeof *s);
    FILE *f=fopen(path,"r");
    if(!f)return 0;
    char line[256];
    int ok=1;
    while(fgets(line,sizeof line,f)){
        if(!strchr(line,'\n')&&!feof(f)){ok=0;break;}
        char *p=line;
        while(isspace((unsigned char)*p))p++;
        if(!*p||*p=='#')continue;
        long v[7];
        unsigned n=0;
        while(*p&&*p!='#'&&n<7){
            char *end;
            errno=0;
            v[n]=strtol(p,&end,n==2?0:10);
            if(errno||end==p||(*end&&!isspace((unsigned char)*end)&&*end!='#')){ok=0;break;}
            n++;p=end;while(isspace((unsigned char)*p))p++;
        }
        if(!ok||(n!=5&&n!=7)||(*p&&*p!='#')||s->count==RGDS_INPUT_MAX||
           v[0]<1||v[0]>10000000||v[1]<1||v[1]>10000000-v[0]+1||
           v[2]<0||v[2]>65535||v[3]<-80||v[3]>80||v[4]<-80||v[4]>80||
           (n==7&&(v[5]<0||v[5]>=320||v[6]<0||v[6]>=240))){
            ok=0;break;
        }
        unsigned first=(unsigned)v[0],last=first+(unsigned)v[1]-1;
        if(s->count&&first<=s->events[s->count-1].last){ok=0;break;}
        s->events[s->count++]=(struct RgdsInputEvent){first,last,(uint16_t)v[2],
            (int)v[3],(int)v[4],n==7?(int)v[5]:-1,n==7?(int)v[6]:-1};
    }
    if(ferror(f))ok=0;
    fclose(f);
    if(!ok||!s->count){memset(s,0,sizeof *s);return 0;}
    return 1;
}
static struct RgdsInputEvent rgds_input_next(struct RgdsInputScript *s){
    struct RgdsInputEvent result={.tap_x=-1,.tap_y=-1};
    if(s->tick>=10000000)return result;
    unsigned tick=++s->tick;
    while(s->next<s->count&&s->events[s->next].last<tick)s->next++;
    if(s->next<s->count&&s->events[s->next].first<=tick){
        result=s->events[s->next];
        if(tick!=result.first)result.tap_x=result.tap_y=-1;
    }
    return result;
}
#endif
