#include "skin_matrix.h"
extern void SkinMatrix_MtxFToMtx(MtxF*, Mtx*);
static int close_enough(float a,float b,float epsilon){
    float d=a-b;
    return d>=-epsilon&&d<=epsilon;
}
int main(void){
    MtxF m,decoded;
    Mtx packed,reference;
    u16 norm=0;
    /* Actual donor trig and perspective, not host libm. The earlier
     * big-endian coefficients collapsed the physical logo projection. */
    if(!close_enough(sinf(0.5235987756f),0.5f,0.0001f)||
       !close_enough(cosf(0.5235987756f),0.8660254038f,0.0001f))return 1;
    guPerspectiveF(m.mf,&norm,60.f,4.f/3.f,10.f,1000.f,1.f);
    if(!close_enough(m.mf[0][0],1.2990381f,0.001f)||
       !close_enough(m.mf[1][1],1.7320508f,0.001f)||!norm||
       !close_enough(m.mf[2][3],-1.f,0.0001f))return 2;
    /* Non-symmetric, negative and fractional values detect halfword swaps
     * and transpose mistakes in the actual production skin converter. */
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++)
        m.mf[i][j]=(float)((int)(i*4+j)-6)*0.3125f;
    SkinMatrix_MtxFToMtx(&m,&packed);
    guMtxF2L(m.mf,&reference);
    for(unsigned i=0;i<sizeof(Mtx);i++)
        if(((u8*)&packed)[i]!=((u8*)&reference)[i])return 3;
    guMtxL2F(decoded.mf,&packed);
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++)
        if(!close_enough(decoded.mf[i][j],m.mf[i][j],0.00002f))return 4;
    return 0;
}
