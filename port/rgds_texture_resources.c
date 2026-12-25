#include "rgds_texture_resources.h"
#include <string.h>

static void bind(const struct rgds_gl_dispatch *gl,unsigned unit,GLuint t){
    gl->ActiveTexture(GL_TEXTURE0+unit);gl->BindTexture(GL_TEXTURE_2D,t);
}
void rgds_textures_reset_selection(struct RgdsTextureResources *r){
    r->selected[0]=r->selected[1]=UINT32_MAX;r->last_tile=0;
}
int rgds_textures_open_samplers(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc){
    svc->gl->GenSamplers(9,r->samplers);
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++){
        GLuint obj=r->samplers[i*3+j];
        svc->gl->SamplerParameteri(obj,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        svc->gl->SamplerParameteri(obj,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        svc->gl->SamplerParameteri(obj,GL_TEXTURE_WRAP_S,rgds_texture_wrap(i));
        svc->gl->SamplerParameteri(obj,GL_TEXTURE_WRAP_T,rgds_texture_wrap(j));
    }
    return svc->check("tile samplers");
}
void rgds_textures_close_samplers(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc){
    if(svc->gl->DeleteSamplers)svc->gl->DeleteSamplers(9,r->samplers);
    memset(r->samplers,0,sizeof r->samplers);
}
void rgds_textures_close_slots(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc){
    for(unsigned i=0;i<r->nt;i++)svc->gl->DeleteTextures(1,&r->tex[i].id);
    r->nt=0;
}
static size_t storage_bytes(unsigned w,unsigned h){
    return (size_t)w*h*4u;
}
/* Decoded RGBA8 bytes are already the CPU mirror being uploaded. Compare
 * every 4-byte texel with the first one; O(bytes) only on uploads, none
 * on cache hits or replay. Detection is gated by the context profile. */
static int constant_rgba8(const uint8_t *rgba,size_t pixels){
    if(!pixels)return 0;
    for(size_t i=1;i<pixels;i++)
        if(memcmp(rgba+4u*i,rgba,4u)!=0)return 0;
    return 1;
}
void rgds_textures_drain_pool(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc){
    for(unsigned i=0;i<r->pool_count;i++)svc->gl->DeleteTextures(1,&r->pool[i].id);
    r->pool_count=0;r->pool_bytes=0;
}
static void release_record_textures(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc,int retain){
    if(!retain||!r->pool_enabled){
        if(r->nr)svc->gl->DeleteTextures((GLsizei)r->nr,r->retired);
        rgds_textures_drain_pool(r,svc);
        return;
    }
    unsigned drop=0;
    for(unsigned i=0;i<r->nr;i++){
        unsigned w=r->retired_w[i],h=r->retired_h[i];
        size_t bytes=storage_bytes(w,h);
        if(w&&h&&r->pool_count<RETIRED_POOL_LIMIT&&bytes<=RETIRED_POOL_BYTES-r->pool_bytes){
            r->pool[r->pool_count++]=(struct RetiredStorage){r->retired[i],(uint16_t)w,(uint16_t)h};
            r->pool_bytes+=bytes;
            svc->stats->work.texture_pool_retained++;
        }else r->retired[drop++]=r->retired[i];
    }
    if(drop)svc->gl->DeleteTextures((GLsizei)drop,r->retired);
}
static GLuint take_retired_storage(struct RgdsTextureResources *r,int w,int h){
    if(!r->pool_enabled)return 0;
    for(unsigned i=0;i<r->pool_count;i++){
        if(r->pool[i].w==w&&r->pool[i].h==h){
            GLuint id=r->pool[i].id;
            r->pool_bytes-=storage_bytes((unsigned)w,(unsigned)h);
            r->pool[i]=r->pool[--r->pool_count];
            return id;
        }
    }
    return 0;
}

void rgds_textures_retire_record(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc,int retain){
    release_record_textures(r,svc,retain);
    r->nr=0;memset(r->pinned,0,sizeof r->pinned);
}
static GLuint allocate_texture_name(const struct RgdsTextureServices *svc){
    GLuint id=0;svc->gl->GenTextures(1,&id);
    int ok=svc->check("generate texture name");
    if(!id||!ok){
        if(id)svc->gl->DeleteTextures(1,&id);
        svc->fail("texture name allocation");return 0;
    }
    return id;
}
uint32_t rgds_textures_new(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc){
    if(r->nt>=TEX_LIMIT){svc->fail("texture capacity");return UINT32_MAX;}
    GLuint id=allocate_texture_name(svc);if(!id)return UINT32_MAX;
    unsigned i=r->nt++;
    r->tex[i]=(struct Tex){.id=id};
    return i;
}
static void select_tex(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc,int tile,uint32_t id,int recording){if(tile<0||tile>1||id>=r->nt){svc->fail("invalid texture selection");return;}r->selected[tile]=id;struct Tex *t=&r->tex[id];r->tile_sampler[tile]=(struct TileSampler){t->filter,t->cms,t->cmt};if(recording)svc->stats->record_deferred_calls+=2;else bind(svc->gl,(unsigned)tile,t->id);}
void rgds_textures_select(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc,int tile,uint32_t id,int recording){select_tex(r,svc,tile,id,recording);if(tile==0||tile==1)r->last_tile=tile;}
void rgds_textures_upload(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc,uint8_t *rgba,int w,int h,int record_active){
    if(!rgba||w<=0||h<=0||w>4096||h>4096||r->selected[r->last_tile]>=r->nt){
        svc->fail("invalid texture upload");return;
    }
    unsigned slot=r->selected[r->last_tile];
    struct Tex *t=&r->tex[slot];
    /* A sealed record remains immutable until the next record or abort.
     * Allocate and populate a new generation before publishing it. */
    int pinned=record_active&&r->pinned[slot]==t->id;
    if(pinned&&r->nr>=REC_RETIRED_LIMIT){svc->fail("replay texture version capacity");return;}
    GLuint reused=pinned?take_retired_storage(r,w,h):0;
    GLuint id=pinned?(reused?reused:allocate_texture_name(svc)):t->id;
    if(!id){svc->fail("missing texture object");return;}
    bind(svc->gl,r->last_tile,id);
    if(pinned){
        svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,(t->cms&2)?GL_CLAMP_TO_EDGE:(t->cms&1)?GL_MIRRORED_REPEAT:GL_REPEAT);
        svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,(t->cmt&2)?GL_CLAMP_TO_EDGE:(t->cmt&1)?GL_MIRRORED_REPEAT:GL_REPEAT);
    }
    svc->gl->PixelStorei(GL_UNPACK_ALIGNMENT,1);
    /* Recompute on every upload, including same-size TexSubImage2D and
     * pinned rename/TMEM publication: stale constancy must never survive
     * a content mutation. A failed GL upload publishes neither w/h nor
     * the constancy bit. */
    const int constant=r->constant_bypass_enabled&&
        constant_rgba8(rgba,(size_t)w*(size_t)h);
    const int subimage=reused||(!pinned&&t->w==w&&t->h==h);
    if(subimage)svc->gl->TexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    else svc->gl->TexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    if(!svc->check("texture upload")){
        if(pinned)svc->gl->DeleteTextures(1,&id);
        return;
    }
    if(pinned){
        r->retired[r->nr]=t->id;
        if(r->pool_enabled){
            r->retired_w[r->nr]=(uint16_t)t->w;
            r->retired_h[r->nr]=(uint16_t)t->h;
        }
        r->nr++;
        if(t->w==w&&t->h==h)svc->stats->work.texture_same_size_renames++;
        t->id=id;
    }
    t->w=w;t->h=h;t->constant=(uint8_t)constant;
    if(constant)r->constant_uploads++;
    uint64_t bytes=(uint64_t)w*(uint64_t)h*4u;
    svc->stats->work.texture_uploads++;
    svc->stats->work.texture_bytes+=bytes;
    if(w<=32&&h<=32){svc->stats->work.texture_small_uploads++;svc->stats->work.texture_small_bytes+=bytes;}
    if((w&(w-1))||(h&(h-1))){svc->stats->work.texture_npot_uploads++;svc->stats->work.texture_npot_bytes+=bytes;}
    if(reused){svc->stats->work.texture_pool_reuses++;svc->stats->work.texture_pool_reuse_bytes+=bytes;}
    if(subimage)svc->stats->work.texture_subimages++;
    else svc->stats->work.texture_images++;
    if(pinned)svc->stats->work.texture_renames++;
}
void rgds_textures_sampler(struct RgdsTextureResources *r,const struct RgdsTextureServices *svc,int unit,bool linear,uint32_t cms,uint32_t cmt){
    if(unit<0||unit>1||r->selected[unit]>=r->nt){svc->fail("invalid sampler selection");return;}
    struct Tex *t=&r->tex[r->selected[unit]];
    t->filter=linear;t->cms=cms;t->cmt=cmt;
    r->tile_sampler[unit]=(struct TileSampler){linear,cms,cmt};
}
