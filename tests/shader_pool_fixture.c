#include "rgds_shader_pool.h"
#include <assert.h>
#include <stdio.h>

static struct RgdsShaderPool pool;
static struct RgdsRenderStats stats;
static unsigned deleted;
static void delete_program(GLuint id){assert(id==1000u+deleted);deleted++;}
int main(void){
    const uint32_t flags=RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0;
    const struct rgds_gl_dispatch gl={.DeleteProgram=delete_program};
    unsigned collision=1;
    while(rgds_shader_bucket(0,flags)!=rgds_shader_bucket(collision,flags))collision++;
    assert(!rgds_shader_pool_lookup(&pool,&stats,0,flags));
    assert(stats.shader_lookup_requests==1&&stats.shader_lookup_hits==0);
    assert(!rgds_shader_pool_publish(&pool,0,flags,0)&&!pool.count);
    assert(!rgds_shader_pool_can_create(&pool,UINT32_C(0x80000000)));
    assert(!rgds_shader_pool_publish(&pool,0,UINT32_C(0x80000000),1000)&&!pool.count);
    struct ShaderProgram *first=rgds_shader_pool_publish(&pool,0,flags,1000);
    struct ShaderProgram *second=rgds_shader_pool_publish(&pool,collision,flags,1001);
    assert(first==&pool.slots[0]&&second==&pool.slots[1]);
    assert(first->id==1000&&second->id==1001&&first->key==0&&second->key==collision);
    uint64_t before=stats.shader_lookup_probes;
    assert(rgds_shader_pool_lookup(&pool,&stats,collision,flags)==second);
    assert(stats.shader_lookup_probes==before+2);
    /* Same mux with different flags is always a distinct logical slot. */
    uint32_t variant_flags=flags|RGDS_SHADER_OPT_DECAL_COMPARE;
    assert(!rgds_shader_pool_lookup(&pool,&stats,0,variant_flags));
    struct ShaderProgram *variant=rgds_shader_pool_publish(&pool,0,variant_flags,1002);
    assert(variant==&pool.slots[2]&&variant!=first);
    first->draw_variant[0]=variant;
    assert(rgds_shader_variant_slot(flags,flags)==0);
    assert(rgds_shader_variant_slot(flags,variant_flags)==1);
    assert(rgds_shader_variant_slot(flags,flags|RGDS_SHADER_OPT_DEPTH_ONLY)==2);
    assert(rgds_shader_variant_slot(flags,variant_flags|RGDS_SHADER_OPT_DEPTH_ONLY)==3);
    assert(rgds_shader_variant_slot(flags,flags|RGDS_SHADER_OPT_ALPHA_THRESHOLD)==-1);
    for(unsigned i=3;i<RGDS_SHADER_INDEX_LIMIT;i++){
        assert(rgds_shader_pool_optional(&pool)==(i<RGDS_SHADER_INDEX_LIMIT*3u/4u));
        uint64_t key=UINT64_C(0x100000000)+i;
        assert(!rgds_shader_pool_lookup(&pool,&stats,key,flags));
        assert(rgds_shader_pool_publish(&pool,key,flags,1000u+i)==&pool.slots[i]);
        assert(first->draw_variant[0]==variant&&first->id==1000);
    }
    assert(pool.count==RGDS_SHADER_INDEX_LIMIT&&!rgds_shader_pool_optional(&pool));
    assert(!rgds_shader_pool_can_create(&pool,flags));
    assert(!rgds_shader_pool_publish(&pool,UINT64_MAX,flags,3000));
    assert(rgds_shader_pool_lookup(&pool,&stats,0,flags)==first);
    assert(rgds_shader_pool_lookup(&pool,&stats,0,variant_flags)==variant);
    assert(!rgds_shader_pool_lookup(&pool,&stats,UINT64_MAX,flags));
    assert(stats.shader_lookup_hits==3);
    rgds_shader_pool_close(&pool,&gl);
    assert(deleted==RGDS_SHADER_INDEX_LIMIT&&!pool.count);
    assert(!rgds_shader_pool_lookup(&pool,&stats,0,flags));
    rgds_shader_pool_close(&pool,&gl);assert(deleted==RGDS_SHADER_INDEX_LIMIT);
    struct ShaderProgram *reopened=rgds_shader_pool_publish(&pool,0,flags,1000u+deleted);
    assert(reopened==first&&reopened->id==1000u+deleted&&!reopened->draw_variant[0]);
    rgds_shader_pool_close(&pool,&gl);assert(deleted==RGDS_SHADER_INDEX_LIMIT+1);
    puts("PASS: stable logical shader slots, collisions, 75% optional budget, mandatory capacity, close/reopen");
    return 0;
}
