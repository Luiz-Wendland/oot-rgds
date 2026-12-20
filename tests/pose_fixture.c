#include "rgds_pose.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    const float points[2][3] = {{1,2,3},{-1,-2,-3}};
    const float matrices[2][4][4] = {
        {{2,0,0,0},{0,1,0,0},{0,0,1,0},{1,0,0,2}},
        {{1,0,0,0},{0,2,0,0},{0,0,2,0},{0,1,0,1}}
    };
    RgdsClipPoses poses[3] = {0}, out;
    const float expected[2][4] = {{2,1.5f,3,2},{-0.25f,-3.25f,-6,1}};
    rgds_pose_project(poses[0],points,matrices,0.5f,0.25f,0.5f);
    assert(!memcmp(poses[0],expected,sizeof expected));
    const float canonical[4] = {1,2,3,4};
    uint16_t src[3] = {UINT16_MAX,UINT16_MAX,UINT16_MAX};
    const float weights[3] = {0.5f,0.25f,0.25f};
    rgds_pose_emit(out,canonical,src,weights,NULL,true,true,123);
    for (unsigned k=0;k<2;++k) assert(!memcmp(out[k],canonical,sizeof canonical));
    src[0]=0;
    rgds_pose_emit(out,canonical,src,weights,poses,true,false,0);
    assert(out[0][2]==1.25f && out[1][2]==0);
    src[1]=1; src[2]=2;
    for (unsigned k=0;k<2;++k) {
        poses[1][k][0]=4; poses[1][k][3]=2;
        poses[2][k][1]=8; poses[2][k][3]=2;
    }
    rgds_pose_emit(out,canonical,src,weights,poses,false,false,0);
    assert(out[0][0]==2 && out[0][1]==2.75f && out[0][3]==2);
    assert(out[1][0]==0.875f && out[1][2]==-1.5f);
    for (unsigned d=0; d<=65535; ++d) {
        rgds_pose_emit(out,canonical,src,weights,poses,true,true,d);
        for (unsigned k=0;k<2;++k)
            assert(out[k][2]==(float)(d%32768u)*out[k][3]/32768.0f);
    }
    uint8_t common[2]={0x2f,0x2f};
    poses[1][1][0]=-4;
    rgds_pose_intersect(common,poses,1,0);
    assert(common[0]==2 && common[1]==1);
    rgds_pose_intersect(common,NULL,UINT16_MAX,2);
    assert(common[0]==2 && !common[1]);
    rgds_pose_intersect(common,poses,2,0);
    assert(!common[0] && !common[1]);
    puts("PASS: alternate projection, weighted clip positions, UI fallback, primitive Z and plane masks");
    return 0;
}
