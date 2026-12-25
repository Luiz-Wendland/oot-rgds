/* Compile this same witness separately against the fixture declarations
 * and the actual patched donor headers. No game payload or SDL fixture.
 * LP64 and function signatures matter; matching sizeof alone is not ABI. */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "gfx_rendering_api.h"
#include "gfx_window_manager_api.h"
#include "gfx_cc.h"
#include "port_minimap.h"

#define TYPE(t,f,...) _Static_assert(__builtin_types_compatible_p(__typeof__(((t*)0)->f),__VA_ARGS__),"ABI type: " #t "." #f)
#define LAYOUT(t) printf("%s size=%zu align=%zu\n",#t,sizeof(t),_Alignof(t))
#define FIELD(t,f) printf("%s.%s offset=%zu size=%zu\n",#t,#f,offsetof(t,f),sizeof(((t*)0)->f))
#define CONSTANT(v) printf("%s=%llu\n",#v,(unsigned long long)(v))

int main(void){
    _Static_assert(sizeof(void*)==8&&sizeof(int)==4&&sizeof(short)==2&&sizeof(float)==4,"LP64 native ABI");
    _Static_assert(__BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__,"native byte order");
    TYPE(struct GfxRenderingAPI,z_is_from_0_to_1,bool (*)(void));
    TYPE(struct GfxRenderingAPI,unload_shader,void (*)(struct ShaderProgram *));
    TYPE(struct GfxRenderingAPI,load_shader,void (*)(struct ShaderProgram *));
    TYPE(struct GfxRenderingAPI,create_and_load_new_shader,struct ShaderProgram *(*)(uint64_t,uint32_t));
    TYPE(struct GfxRenderingAPI,lookup_shader,struct ShaderProgram *(*)(uint64_t,uint32_t));
    TYPE(struct GfxRenderingAPI,shader_get_info,void (*)(struct ShaderProgram *,uint8_t *,bool *));
    TYPE(struct GfxRenderingAPI,set_combine_consts,void (*)(const struct GfxCombineConsts *));
    TYPE(struct GfxRenderingAPI,new_texture,uint32_t (*)(void));
    TYPE(struct GfxRenderingAPI,select_texture,void (*)(int,uint32_t));
    TYPE(struct GfxRenderingAPI,upload_texture,void (*)(uint8_t *,int,int));
    TYPE(struct GfxRenderingAPI,set_sampler_parameters,void (*)(int,bool,uint32_t,uint32_t));
    TYPE(struct GfxRenderingAPI,set_depth_test,void (*)(bool));
    TYPE(struct GfxRenderingAPI,set_depth_mask,void (*)(bool));
    TYPE(struct GfxRenderingAPI,set_zmode_decal,void (*)(bool));
    TYPE(struct GfxRenderingAPI,set_viewport,void (*)(int,int,int,int));
    TYPE(struct GfxRenderingAPI,set_scissor,void (*)(int,int,int,int));
    TYPE(struct GfxRenderingAPI,set_use_alpha,void (*)(bool));
    TYPE(struct GfxRenderingAPI,draw_triangles,void (*)(float *,size_t,size_t));
    TYPE(struct GfxRenderingAPI,init,void (*)(void));
    TYPE(struct GfxRenderingAPI,start_frame,void (*)(void));
    TYPE(struct GfxWindowManagerAPI,init,void (*)(void));
    TYPE(struct GfxWindowManagerAPI,main_loop,void (*)(void (*)(void)));
    TYPE(struct GfxWindowManagerAPI,get_dimensions,void (*)(uint32_t *,uint32_t *));
    TYPE(struct GfxWindowManagerAPI,handle_events,void (*)(void));
    TYPE(struct GfxWindowManagerAPI,start_frame,bool (*)(void));
    TYPE(struct GfxWindowManagerAPI,swap_buffers_begin,void (*)(void));
    TYPE(struct GfxWindowManagerAPI,swap_buffers_end,void (*)(void));
    TYPE(struct GfxWindowManagerAPI,get_time,double (*)(void));
    TYPE(struct GfxCombineConsts,prim,uint8_t[4]);
    TYPE(struct GfxCombineConsts,env,uint8_t[4]);
    TYPE(struct GfxCombineConsts,fog,uint8_t[4]);
    TYPE(struct GfxCombineConsts,alpha_ref,uint8_t);
    TYPE(struct GfxCombineConsts,prim_lod_frac,uint8_t);
    TYPE(struct GfxCombineConsts,lod_frac,uint8_t);
    _Static_assert(sizeof(struct GfxRenderingAPI)==20*8,"renderer table extent");
    _Static_assert(sizeof(struct GfxWindowManagerAPI)==8*8,"window table extent");
    LAYOUT(struct GfxRenderingAPI);
    FIELD(struct GfxRenderingAPI,z_is_from_0_to_1);
    FIELD(struct GfxRenderingAPI,unload_shader);
    FIELD(struct GfxRenderingAPI,load_shader);
    FIELD(struct GfxRenderingAPI,create_and_load_new_shader);
    FIELD(struct GfxRenderingAPI,lookup_shader);
    FIELD(struct GfxRenderingAPI,shader_get_info);
    FIELD(struct GfxRenderingAPI,set_combine_consts);
    FIELD(struct GfxRenderingAPI,new_texture);
    FIELD(struct GfxRenderingAPI,select_texture);
    FIELD(struct GfxRenderingAPI,upload_texture);
    FIELD(struct GfxRenderingAPI,set_sampler_parameters);
    FIELD(struct GfxRenderingAPI,set_depth_test);
    FIELD(struct GfxRenderingAPI,set_depth_mask);
    FIELD(struct GfxRenderingAPI,set_zmode_decal);
    FIELD(struct GfxRenderingAPI,set_viewport);
    FIELD(struct GfxRenderingAPI,set_scissor);
    FIELD(struct GfxRenderingAPI,set_use_alpha);
    FIELD(struct GfxRenderingAPI,draw_triangles);
    FIELD(struct GfxRenderingAPI,init);
    FIELD(struct GfxRenderingAPI,start_frame);
    LAYOUT(struct GfxWindowManagerAPI);
    FIELD(struct GfxWindowManagerAPI,init);
    FIELD(struct GfxWindowManagerAPI,main_loop);
    FIELD(struct GfxWindowManagerAPI,get_dimensions);
    FIELD(struct GfxWindowManagerAPI,handle_events);
    FIELD(struct GfxWindowManagerAPI,start_frame);
    FIELD(struct GfxWindowManagerAPI,swap_buffers_begin);
    FIELD(struct GfxWindowManagerAPI,swap_buffers_end);
    FIELD(struct GfxWindowManagerAPI,get_time);
    LAYOUT(struct GfxCombineConsts);
    FIELD(struct GfxCombineConsts,prim);
    FIELD(struct GfxCombineConsts,env);
    FIELD(struct GfxCombineConsts,fog);
    FIELD(struct GfxCombineConsts,prim_lod_frac);
    FIELD(struct GfxCombineConsts,lod_frac);
    FIELD(struct GfxCombineConsts,alpha_ref);
    LAYOUT(PortMinimap);
    FIELD(PortMinimap,serial);
    FIELD(PortMinimap,tex);
    FIELD(PortMinimap,fmt);
    FIELD(PortMinimap,r);
    FIELD(PortMinimap,g);
    FIELD(PortMinimap,b);
    FIELD(PortMinimap,w);
    FIELD(PortMinimap,h);
    FIELD(PortMinimap,x);
    FIELD(PortMinimap,y);
    FIELD(PortMinimap,compass);
    FIELD(PortMinimap,playerX);
    FIELD(PortMinimap,playerY);
    FIELD(PortMinimap,playerYaw);
    FIELD(PortMinimap,startX);
    FIELD(PortMinimap,startY);
    FIELD(PortMinimap,startYaw);
    FIELD(PortMinimap,numIcons);
    FIELD(PortMinimap,iconX);
    FIELD(PortMinimap,iconY);
    FIELD(PortMinimap,numMarks);
    FIELD(PortMinimap,markType);
    FIELD(PortMinimap,markX);
    FIELD(PortMinimap,markY);
    LAYOUT(PortFloorMap);
    FIELD(PortFloorMap,serial);
    FIELD(PortFloorMap,numFloors);
    FIELD(PortFloorMap,slot);
    FIELD(PortFloorMap,label);
    FIELD(PortFloorMap,curSlot);
    FIELD(PortFloorMap,mapSlot);
    FIELD(PortFloorMap,tex);
    FIELD(PortFloorMap,pal);
    FIELD(PortFloorMap,curRoomIndex);
    LAYOUT(PortHudInfo);
    FIELD(PortHudInfo,valid);
    FIELD(PortHudInfo,rupees);
    FIELD(PortHudInfo,keys);
    FIELD(PortHudInfo,health);
    FIELD(PortHudInfo,healthCapacity);
    FIELD(PortHudInfo,magic);
    FIELD(PortHudInfo,magicCapacity);
    FIELD(PortHudInfo,boots);
    FIELD(PortHudInfo,ocarina);
    FIELD(PortHudInfo,cItem);
    FIELD(PortHudInfo,cDisabled);
    FIELD(PortHudInfo,cAmmo);
    FIELD(PortHudInfo,linkAge);
    FIELD(PortHudInfo,walletCapacity);
    FIELD(PortHudInfo,bItem);
    FIELD(PortHudInfo,bDisabled);
    FIELD(PortHudInfo,invItems);
    FIELD(PortHudInfo,invAmmo);
    FIELD(PortHudInfo,cSlots);
    FIELD(PortHudInfo,equipVal);
    FIELD(PortHudInfo,equipOwned);
    FIELD(PortHudInfo,bgsFlag);
    FIELD(PortHudInfo,questItems);
    FIELD(PortHudInfo,gsTokens);
    FIELD(PortHudInfo,dungeonItems);
    FIELD(PortHudInfo,agonyActive);
    FIELD(PortHudInfo,targetActive);
    FIELD(PortHudInfo,targetHp);
    FIELD(PortHudInfo,targetMaxHp);
    FIELD(PortHudInfo,touchSafe);
    CONSTANT(CCS_0);
    CONSTANT(CCS_1);
    CONSTANT(CCS_TEX0);
    CONSTANT(CCS_TEX1);
    CONSTANT(CCS_TEX0A);
    CONSTANT(CCS_TEX1A);
    CONSTANT(CCS_SHADE);
    CONSTANT(CCS_SHADEA);
    CONSTANT(CCS_PRIM);
    CONSTANT(CCS_PRIMA);
    CONSTANT(CCS_ENV);
    CONSTANT(CCS_ENVA);
    CONSTANT(CCS_LODF);
    CONSTANT(CCS_PRIMLODF);
    CONSTANT(CCS_COMB);
    CONSTANT(CCS_COMBA);
    CONSTANT(SHADER_OPT_ALPHA);
    CONSTANT(SHADER_OPT_FOG);
    CONSTANT(SHADER_OPT_TEXTURE_EDGE);
    CONSTANT(SHADER_OPT_TEX0);
    CONSTANT(SHADER_OPT_TEX1);
    CONSTANT(PORT_MINIMAP_MAX_MARKS);
    CONSTANT(PORT_MINIMAP_I4);
    CONSTANT(PORT_MINIMAP_IA4);
    CONSTANT(PORT_FLOOR_MAX);
    CONSTANT(PORT_INV_SLOTS);
    CONSTANT(PORT_EQUIP_TYPES);
    /* All sixteen nibble positions, with distinguishable operands. */
    uint64_t key=UINT64_C(0xfedcba9876543210);
    for(unsigned cycle=0;cycle<2;cycle++)for(unsigned ch=0;ch<2;ch++)for(unsigned slot=0;slot<4;slot++)
        printf("CC_SRC[%u,%u,%u]=%u\n",cycle,ch,slot,(unsigned)CC_SRC(key,cycle,ch,slot));
    return 0;
}
