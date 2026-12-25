#include "rgds_shader_source.h"
#include <stdio.h>
#include <stdlib.h>

/* Small host generator used by tools/phase3/test_shaders.py and
 * shader ISA analysis. No GL, no runtime dependency. */
int main(int argc,char **argv){
    if(argc<4||argc>5){
        fprintf(stderr,"usage: %s key_hex flags_hex exact_mask [out.frag]\n",argv[0]);
        return 2;
    }
    uint64_t key=strtoull(argv[1],0,16);
    uint32_t flags=(uint32_t)strtoul(argv[2],0,16);
    unsigned exact=(unsigned)strtoul(argv[3],0,0);
    char b[8192];
    if(!rgds_shader_fragment_source_ex(b,sizeof b,key,flags,exact))return 1;
    if(argc==5){
        FILE *fp=fopen(argv[4],"wb");if(!fp){perror(argv[4]);return 1;}
        if(fputs(b,fp)==EOF||fclose(fp))return 1;
    }else fputs(b,stdout);
    return 0;
}
