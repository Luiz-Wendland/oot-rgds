#include "desktop_input.h"
#include <assert.h>
static struct RgdsInputScript script;
static void fixture(const char *path,const char *content){
    FILE *f=fopen(path,"w");assert(f);
    assert(fputs(content,f)>=0);assert(!fclose(f));
}
int main(int argc,char **argv){
    assert(argc==2);
    const char *p=argv[1];
    fixture(p,"# test\n2 2 0x1000 0 0\n5 3 0x8000 -80 80 66 210\n10 1 0 0 0");
    assert(rgds_input_load(&script,p)&&script.count==3);
    struct RgdsInputEvent e=rgds_input_next(&script);
    assert(e.buttons==0&&e.tap_x==-1);
    e=rgds_input_next(&script);assert(e.buttons==0x1000&&e.tap_x==-1);
    e=rgds_input_next(&script);assert(e.buttons==0x1000);
    e=rgds_input_next(&script);assert(!e.buttons);
    e=rgds_input_next(&script);assert(e.buttons==0x8000&&e.x==-80&&e.y==80&&e.tap_x==66&&e.tap_y==210);
    e=rgds_input_next(&script);assert(e.buttons==0x8000&&e.tap_x==-1);
    e=rgds_input_next(&script);assert(e.buttons==0x8000);
    e=rgds_input_next(&script);assert(!e.buttons);
    const char *bad[]={"0 1 0 0 0\n","2 2 0 0 0\n3 1 0 0 0\n","1 1 0x10000 0 0\n","1 1 0 -81 0\n","1 1 0 0 0 320 1\n","1 1 0 0 0 1\n","1 1 0 0 0 x\n","9999999 3 0 0 0\n","1 1 0 0 0 1 1 1\n","1 1 0 0 0junk\n"};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++){fixture(p,bad[i]);assert(!rgds_input_load(&script,p)&&!script.count);}
    assert(!remove(p));
    puts("PASS: bounded desktop input intervals, neutral gaps, hold/release, one-shot touch and malformed script rejection");
    return 0;
}
