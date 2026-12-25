#define _POSIX_C_SOURCE 200809L
#define RGDS_P3_PASS_CENSUS_IMPL 1
#include "p3_pass_census.h"
#include <stdlib.h>
#include <string.h>

#define P3PC_OUT_MAX 512u
#define P3PC_TARGET_MAX 32u
#define P3PC_GL_READ_FRAMEBUFFER 0x8CA8u
#define P3PC_GL_DRAW_FRAMEBUFFER 0x8CA9u
#define P3PC_GL_FRAMEBUFFER 0x8D40u

struct P3PcTarget {unsigned id,role;};
static struct {
    int enabled;
    char out_path[P3PC_OUT_MAX];
    struct RgdsP3PassCensus c;
    struct P3PcTarget targets[P3PC_TARGET_MAX];
    unsigned ntargets;
    unsigned prev_draw_fbo,prev_read_fbo;
    unsigned prev_draw_role,prev_read_role;
    int have_draw,have_read;
    unsigned cur_slot;
    int have_cur,cur_open;
} g;

static int role_valid(unsigned r){return r<RGDS_P3_TGT_CLASSES;}
static unsigned lookup_role(unsigned fbo){
    if(fbo==0)return RGDS_P3_TGT_DEFAULT_FBO;
    for(unsigned i=0;i<g.ntargets;i++)
        if(g.targets[i].id==fbo)return g.targets[i].role;
    return RGDS_P3_TGT_OTHER;
}
static struct RgdsP3PassRecord *cur_rec(void){
    return g.have_cur?&g.c.ring[g.cur_slot]:NULL;
}
static struct RgdsP3PoseCensus *cur_pose(void){
    struct RgdsP3PassRecord *r=cur_rec();
    if(!r||r->pose<1||r->pose>3)return NULL;
    return r->hidden?&g.c.hidden:&g.c.pose[r->pose-1];
}
static void clear_census(void){
    memset(&g.c,0,sizeof g.c);
    g.c.schema=RGDS_P3_PASS_CENSUS_SCHEMA;
    memset(g.targets,0,sizeof g.targets);
    g.ntargets=0;
    g.prev_draw_fbo=g.prev_read_fbo=0;
    g.prev_draw_role=g.prev_read_role=RGDS_P3_TGT_NONE;
    g.have_draw=g.have_read=0;
    g.cur_slot=0;g.have_cur=0;g.cur_open=0;
}
void rgds_p3_pass_census_register_target(unsigned role,unsigned fbo){
    if(!g.enabled||fbo==0)return;
    if(!role_valid(role))role=RGDS_P3_TGT_OTHER;
    for(unsigned i=0;i<g.ntargets;i++)
        if(g.targets[i].id==fbo){g.targets[i].role=role;return;}
    if(g.ntargets>=P3PC_TARGET_MAX)return;
    g.targets[g.ntargets].id=fbo;
    g.targets[g.ntargets].role=role;
    g.ntargets++;
}
int rgds_p3_pass_census_init(void){
    const char *v=getenv("RGDS_P3_PASS_CENSUS");
    const char *p=getenv("RGDS_P3_PASS_CENSUS_OUT");
    g.enabled=v&&strcmp(v,"1")==0;
    g.out_path[0]=0;
    if(p&&*p){
        size_t n=strlen(p);
        if(n>=sizeof g.out_path)n=sizeof g.out_path-1u;
        memcpy(g.out_path,p,n);
        g.out_path[n]=0;
    }
    gRgdsP3PassCensusEnabled=g.enabled?1:0;
    clear_census();
    return g.enabled;
}
void rgds_p3_pass_census_reset(void){clear_census();}
void rgds_p3_pass_census_shutdown(void){
    if(!g.enabled||!g.out_path[0])return;
    size_t n=strlen(g.out_path);
    if(n>=6u&&strcmp(g.out_path+n-6u,".jsonl")==0)
        (void)rgds_p3_pass_census_write_jsonl_file(g.out_path);
    else
        (void)rgds_p3_pass_census_write_json_file(g.out_path);
}
int rgds_p3_pass_census_snapshot(struct RgdsP3PassCensus *out){
    if(!out)return 0;
    memset(out,0,sizeof *out);
    if(!g.enabled)return 0;
    *out=g.c;
    return 1;
}

static void begin_record(unsigned kind,unsigned pose,unsigned hidden,unsigned role,
                         unsigned width,unsigned height,unsigned lazy){
    if(g.cur_open)g.c.completed_passes++;
    struct RgdsP3PassRecord *r=&g.c.ring[g.c.ring_next];
    memset(r,0,sizeof *r);
    r->seq=++g.c.passes_total;
    r->kind=kind;r->pose=pose;r->hidden=!!hidden;r->role=role_valid(role)?role:RGDS_P3_TGT_OTHER;
    r->lazy=!!lazy;r->width=width;r->height=height;
    g.cur_slot=g.c.ring_next;
    g.c.ring_next=(g.c.ring_next+1u)%RGDS_P3_PASS_CENSUS_MAX_PASSES;
    if(g.c.ring_count<RGDS_P3_PASS_CENSUS_MAX_PASSES)g.c.ring_count++;
    g.have_cur=1;g.cur_open=1;
}

void rgds_p3_pass_census_note_pose(unsigned pose,unsigned hidden){
    if(!g.enabled)return;
    if(hidden){g.c.hidden_pose_calls++;return;}
    if(pose>=1&&pose<=3)g.c.pose_calls[pose-1]++;
}
void rgds_p3_pass_census_note_pass_begin(unsigned kind,unsigned pose,unsigned hidden,
    unsigned role,unsigned width,unsigned height,unsigned lazy){
    if(!g.enabled)return;
    if(role_valid(role)==0)role=RGDS_P3_TGT_OTHER;
    begin_record(kind,pose,hidden,role,width,height,lazy);
    switch(kind){
    case RGDS_P3_PASS_POSE_3_UPPER_EAGER:
        g.c.upper_passes++;g.c.upper_eager_passes++;break;
    case RGDS_P3_PASS_POSE_3_UPPER_LAZY:
        g.c.upper_passes++;g.c.upper_lazy_passes++;break;
    case RGDS_P3_PASS_HIDDEN_CANONICAL:
        g.c.canonical_passes++;g.c.hidden_canonical_passes++;break;
    case RGDS_P3_PASS_LAZY_CANONICAL:
        g.c.canonical_passes++;g.c.lazy_canonical_passes++;break;
    case RGDS_P3_PASS_PREVIEW:
        g.c.preview_passes++;break;
    case RGDS_P3_PASS_IMMEDIATE:
        g.c.immediate_passes++;break;
    case RGDS_P3_PASS_POSE_3_CANONICAL:
        g.c.canonical_passes++;break;
    case RGDS_P3_PASS_POSE_1:
    case RGDS_P3_PASS_POSE_2:
        if(role==RGDS_P3_TGT_UPPER)g.c.upper_passes++;
        else g.c.canonical_passes++;
        break;
    default:break;
    }
    if(kind>=RGDS_P3_PASS_POSE_1&&kind<=RGDS_P3_PASS_POSE_3_UPPER_LAZY){
        if(pose>=1&&pose<=3&&!hidden)g.c.pose[pose-1].passes++;
    }else if(kind==RGDS_P3_PASS_HIDDEN_CANONICAL){
        g.c.hidden.passes++;
    }
    if((role==RGDS_P3_TGT_CANONICAL||role==RGDS_P3_TGT_UPPER||role==RGDS_P3_TGT_PREVIEW)&&width&&height){
        uint64_t color=(uint64_t)width*(uint64_t)height*4u;
        uint64_t depth=(uint64_t)width*(uint64_t)height*4u;
        g.c.model_pass_color_attachment_bytes_d4+=color;
        g.c.model_pass_depth_attachment_bytes_d4+=depth;
        struct RgdsP3PassRecord *r=cur_rec();
        if(r)r->model_attachment_bytes_d4=color+depth;
    }
}
void rgds_p3_pass_census_note_pass_end(void){
    if(!g.enabled)return;
    if(g.cur_open){g.c.completed_passes++;g.cur_open=0;}
}
void rgds_p3_pass_census_note_bind(unsigned target,unsigned fbo){
    if(!g.enabled)return;
    unsigned role=lookup_role(fbo);
    int combined=target==P3PC_GL_FRAMEBUFFER;
    int draw=combined||target==P3PC_GL_DRAW_FRAMEBUFFER;
    int read=combined||target==P3PC_GL_READ_FRAMEBUFFER;
    g.c.fbo_binds++;
    if(target==P3PC_GL_READ_FRAMEBUFFER)g.c.fbo_read_binds++;
    g.c.target_binds[role]++;
    struct RgdsP3PassRecord *r=cur_rec();
    struct RgdsP3PoseCensus *ps=cur_pose();
    if(r)r->fbo_binds++;
    if(draw){
        if(g.have_draw&&g.prev_draw_fbo==fbo){
            g.c.fbo_redundant_binds++;
            if(r)r->fbo_redundant_binds++;
            if(ps)ps->fbo_redundant_binds++;
        }else{
            unsigned prev=g.have_draw?g.prev_draw_role:RGDS_P3_TGT_NONE;
            g.c.fbo_transitions++;
            g.c.transition_matrix[prev][role]++;
            g.c.target_entries[role]++;
            if(r)r->fbo_transitions++;
            if(ps)ps->fbo_transitions++;
            g.prev_draw_fbo=fbo;g.prev_draw_role=role;g.have_draw=1;
        }
    }
    if(read){
        if(!(g.have_read&&g.prev_read_fbo==fbo)){
            g.c.fbo_read_transitions++;
            g.prev_read_fbo=fbo;g.prev_read_role=role;g.have_read=1;
        }
    }
}
void rgds_p3_pass_census_note_clear(unsigned work_target){
    if(!g.enabled)return;
    g.c.geometry_clears++;
    switch(work_target){
    case 0:g.c.canonical_clears++;break;
    case 1:g.c.upper_clears++;break;
    case 2:g.c.preview_clears++;break;
    default:break;
    }
    struct RgdsP3PassRecord *r=cur_rec();
    if(!r)return;
    r->clears++;r->clear_color_depth++;
    if(r->width&&r->height){
        uint64_t bytes=(uint64_t)r->width*(uint64_t)r->height*8u;
        g.c.model_geometry_clear_bytes_d4+=bytes;
        r->model_clear_bytes_d4+=bytes;
        if(r->kind==RGDS_P3_PASS_LAZY_CANONICAL)g.c.lazy_canonical_clears++;
        else if(r->kind==RGDS_P3_PASS_IMMEDIATE)g.c.immediate_clears++;
    }
}
void rgds_p3_pass_census_note_draw(unsigned work_target,unsigned material_class,
    unsigned triangles,unsigned replay){
    if(!g.enabled)return;
    unsigned target=work_target<3u?work_target:2u;
    unsigned mat=material_class<5u?material_class:0u;
    g.c.draws++;g.c.triangles+=triangles;
    if(replay)g.c.batches++;else g.c.immediate_draws++;
    g.c.draws_by_target[target]++;
    g.c.triangles_by_target[target]+=triangles;
    g.c.draws_by_material[mat]++;
    g.c.triangles_by_material[mat]+=triangles;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r){
        r->draws++;r->triangles+=triangles;
        if(replay)r->batches++;else r->immediate_draws++;
    }
    struct RgdsP3PoseCensus *ps=cur_pose();
    if(ps){ps->draws++;ps->triangles+=triangles;if(replay)ps->batches++;}
}
void rgds_p3_pass_census_note_elide(unsigned reason,unsigned triangles){
    if(!g.enabled)return;
    switch(reason){
    case 1:g.c.elided_empty_scissor++;g.c.elided_empty_scissor_triangles+=triangles;break;
    case 2:g.c.elided_const_alpha++;g.c.elided_const_alpha_triangles+=triangles;break;
    default:g.c.elided_no_effect++;g.c.elided_no_effect_triangles+=triangles;break;
    }
    struct RgdsP3PassRecord *r=cur_rec();
    if(r){r->elided_batches++;r->elided_triangles+=triangles;}
}
void rgds_p3_pass_census_note_decal_request(void){
    if(!g.enabled)return;
    g.c.decal_requests++;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r)r->decal_requests++;
}
void rgds_p3_pass_census_note_decal_enter(int alias,int target_kind,
    unsigned original_fbo,unsigned bound_fbo,unsigned width,unsigned height){
    if(!g.enabled)return;
    (void)width;(void)height;
    g.c.decal_entries++;
    if(alias)g.c.decal_alias_entries++;else g.c.decal_noalias_entries++;
    unsigned orig_role=target_kind==1?RGDS_P3_TGT_PREVIEW:
                       target_kind==2?RGDS_P3_TGT_UPPER:RGDS_P3_TGT_CANONICAL;
    rgds_p3_pass_census_register_target(orig_role,original_fbo);
    rgds_p3_pass_census_register_target(alias?RGDS_P3_TGT_DECAL_ALIAS:
                                               RGDS_P3_TGT_DECAL_COLOR_ONLY,bound_fbo);
    struct RgdsP3PassRecord *r=cur_rec();
    if(r)r->decal_entries++;
    struct RgdsP3PoseCensus *ps=cur_pose();
    if(ps)ps->decal_entries++;
}
void rgds_p3_pass_census_note_decal_exit(void){
    if(!g.enabled)return;
    g.c.decal_exits++;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r)r->decal_exits++;
    struct RgdsP3PoseCensus *ps=cur_pose();
    if(ps)ps->decal_exits++;
}
void rgds_p3_pass_census_note_depth_discard(unsigned width,unsigned height){
    if(!g.enabled)return;
    g.c.depth_discards++;
    g.c.invalidate_depth_calls++;
    uint64_t bytes=(uint64_t)width*(uint64_t)height*4u;
    g.c.model_depth_discard_avoided_bytes_d4+=bytes;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r)r->depth_discards++;
    struct RgdsP3PoseCensus *ps=cur_pose();
    if(ps)ps->depth_discards++;
}
void rgds_p3_pass_census_note_lazy(unsigned event){
    if(!g.enabled)return;
    if(event==RGDS_P3_LAZY_DEFERRED){
        g.c.lazy_deferred++;
        struct RgdsP3PassRecord *r=cur_rec();
        if(r&&r->pose==3&&!r->hidden)g.c.pose[2].lazy_deferred++;
    }else if(event==RGDS_P3_LAZY_MATERIALIZED){
        g.c.lazy_materialized++;
        g.c.pose[2].lazy_materialized++;
    }else if(event==RGDS_P3_LAZY_UNNEEDED){
        g.c.lazy_unneeded++;
    }
}
void rgds_p3_pass_census_note_record_sealed(unsigned batches,unsigned vertices){
    if(!g.enabled)return;
    g.c.record_seals++;
    g.c.record_batches+=batches;
    g.c.record_vertices+=vertices;
}
void rgds_p3_pass_census_note_compose_begin(unsigned kind,unsigned width,unsigned height){
    if(!g.enabled)return;
    unsigned pkind=RGDS_P3_PASS_COMPOSE_STACKED;
    unsigned role=RGDS_P3_TGT_DEFAULT_FBO;
    switch(kind){
    case RGDS_P3_COMPOSE_SCANOUT_UPPER:
        pkind=RGDS_P3_PASS_COMPOSE_SCANOUT_UPPER;role=RGDS_P3_TGT_SCANOUT_UPPER;
        g.c.compose_scanout_upper_passes++;break;
    case RGDS_P3_COMPOSE_SCANOUT_LOWER:
        pkind=RGDS_P3_PASS_COMPOSE_SCANOUT_LOWER;role=RGDS_P3_TGT_SCANOUT_LOWER;
        g.c.compose_scanout_lower_passes++;break;
    default:
        g.c.compose_passes++;break;
    }
    begin_record(pkind,0,0,role,width,height,0);
}
void rgds_p3_pass_census_note_compose_clear(int clear_path,int full_overwrite,
    unsigned width,unsigned height){
    if(!g.enabled)return;
    struct RgdsP3PassRecord *r=cur_rec();
    int scanout=r&&(r->kind==RGDS_P3_PASS_COMPOSE_SCANOUT_UPPER||
                    r->kind==RGDS_P3_PASS_COMPOSE_SCANOUT_LOWER);
    if(clear_path){
        g.c.compose_clears++;
        uint64_t bytes=(uint64_t)width*(uint64_t)height*4u;
        g.c.model_compose_clear_bytes_d4+=bytes;
        if(r){r->clears++;r->clear_color_depth++;r->model_clear_bytes_d4+=bytes;}
    }else if(full_overwrite){
        g.c.compose_full_overwrites++;
        g.c.invalidate_color_calls++;
        if(scanout)g.c.scanout_invalidates++;
        else g.c.compose_stacked_invalidates++;
    }
}
void rgds_p3_pass_census_note_compose_layer(int plain,unsigned width,unsigned height){
    if(!g.enabled)return;
    g.c.compose_layers++;
    if(plain)g.c.compose_plain_layers++;else g.c.compose_effect_layers++;
    uint64_t bytes=(uint64_t)width*(uint64_t)height*4u;
    g.c.model_compose_layer_write_bytes_d4+=bytes;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r){r->layers++;if(plain)r->plain_layers++;else r->effect_layers++;
        r->model_layer_bytes_d4+=bytes;}
}
void rgds_p3_pass_census_note_compose_overlay(unsigned width,unsigned height){
    if(!g.enabled)return;
    (void)width;(void)height;
    g.c.compose_overlay_draws++;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r)r->overlay_draws++;
}
void rgds_p3_pass_census_note_compose_end(void){
    if(!g.enabled)return;
    if(g.cur_open){g.c.completed_passes++;g.cur_open=0;}
}
void rgds_p3_pass_census_note_bottom_upload(unsigned bytes,unsigned partial,
    unsigned unchanged){
    if(!g.enabled)return;
    if(unchanged){g.c.bottom_unchanged++;return;}
    g.c.bottom_uploads++;
    g.c.bottom_upload_bytes+=bytes;
    if(partial)g.c.bottom_partial_uploads++;
}
void rgds_p3_pass_census_note_read(unsigned bytes){
    if(!g.enabled)return;
    g.c.read_calls++;
    g.c.read_bytes+=bytes;
    struct RgdsP3PassRecord *r=cur_rec();
    if(r){r->reads++;r->read_bytes+=bytes;}
}
void rgds_p3_pass_census_note_preview_capture(unsigned bytes){
    if(!g.enabled)return;
    (void)bytes;
    g.c.preview_captures++;
}
void rgds_p3_pass_census_note_canonical_opened(unsigned fbo,unsigned depth_fbo){
    if(!g.enabled)return;
    rgds_p3_pass_census_register_target(RGDS_P3_TGT_CANONICAL,fbo);
    rgds_p3_pass_census_register_target(RGDS_P3_TGT_DEPTH_FBO,depth_fbo);
    g.c.canonical_targets_opened++;
}
void rgds_p3_pass_census_note_upper_prepared(unsigned fbo,unsigned width,unsigned height){
    if(!g.enabled)return;
    rgds_p3_pass_census_register_target(RGDS_P3_TGT_UPPER,fbo);
    g.c.upper_targets_prepared++;
    if(width&&height)g.c.model_upper_target_prepare_bytes_d4+=
        (uint64_t)width*(uint64_t)height*8u;
}
void rgds_p3_pass_census_note_preview_opened(unsigned fbo){
    if(!g.enabled)return;
    rgds_p3_pass_census_register_target(RGDS_P3_TGT_PREVIEW,fbo);
    g.c.preview_targets_opened++;
}
void rgds_p3_pass_census_note_scanout_upper_opened(unsigned fbo,unsigned width,unsigned height){
    if(!g.enabled)return;
    (void)width;(void)height;
    rgds_p3_pass_census_register_target(RGDS_P3_TGT_SCANOUT_UPPER,fbo);
    g.c.scanout_upper_targets_opened++;
}
void rgds_p3_pass_census_note_scanout_lower_opened(unsigned fbo,unsigned width,unsigned height){
    if(!g.enabled)return;
    (void)width;(void)height;
    rgds_p3_pass_census_register_target(RGDS_P3_TGT_SCANOUT_LOWER,fbo);
    g.c.scanout_lower_targets_opened++;
}
void rgds_p3_pass_census_note_frame_finished(void){
    if(!g.enabled)return;
    g.c.top_frames_finished++;
}

/* Deterministic JSON output; counters only. */
static const char *kind_name(unsigned k){
    switch(k){
    case RGDS_P3_PASS_POSE_1:return "pose_1";
    case RGDS_P3_PASS_POSE_2:return "pose_2";
    case RGDS_P3_PASS_POSE_3_CANONICAL:return "pose_3_canonical";
    case RGDS_P3_PASS_POSE_3_UPPER_EAGER:return "pose_3_upper_eager";
    case RGDS_P3_PASS_POSE_3_UPPER_LAZY:return "pose_3_upper_lazy";
    case RGDS_P3_PASS_HIDDEN_CANONICAL:return "hidden_canonical";
    case RGDS_P3_PASS_LAZY_CANONICAL:return "lazy_canonical";
    case RGDS_P3_PASS_PREVIEW:return "preview";
    case RGDS_P3_PASS_IMMEDIATE:return "immediate";
    case RGDS_P3_PASS_COMPOSE_STACKED:return "compose_stacked";
    case RGDS_P3_PASS_COMPOSE_SCANOUT_UPPER:return "compose_scanout_upper";
    case RGDS_P3_PASS_COMPOSE_SCANOUT_LOWER:return "compose_scanout_lower";
    default:return "unknown";
    }
}
static const char *role_name(unsigned r){
    switch(r){
    case RGDS_P3_TGT_NONE:return "none";
    case RGDS_P3_TGT_DEFAULT_FBO:return "default_fbo";
    case RGDS_P3_TGT_CANONICAL:return "canonical";
    case RGDS_P3_TGT_UPPER:return "upper";
    case RGDS_P3_TGT_PREVIEW:return "preview";
    case RGDS_P3_TGT_DECAL_ALIAS:return "decal_alias";
    case RGDS_P3_TGT_DECAL_COLOR_ONLY:return "decal_color_only";
    case RGDS_P3_TGT_SCANOUT_UPPER:return "scanout_upper";
    case RGDS_P3_TGT_SCANOUT_LOWER:return "scanout_lower";
    case RGDS_P3_TGT_DEPTH_FBO:return "depth_fbo";
    case RGDS_P3_TGT_OTHER:return "other";
    default:return "unknown";
    }
}
static void jkv_u64(FILE *f,int *first,const char *k,uint64_t v){
    if(!*first)fputc(',',f);
    *first=0;
    fprintf(f,"\"%s\":%llu",k,(unsigned long long)v);
}
static void jkv_u32(FILE *f,int *first,const char *k,unsigned v){
    if(!*first)fputc(',',f);
    *first=0;
    fprintf(f,"\"%s\":%u",k,v);
}
static void jkv_i(FILE *f,int *first,const char *k,int v){
    if(!*first)fputc(',',f);
    *first=0;
    fprintf(f,"\"%s\":%d",k,v);
}
static void jkv_str(FILE *f,int *first,const char *k,const char *v){
    if(!*first)fputc(',',f);
    *first=0;
    fprintf(f,"\"%s\":\"%s\"",k,v);
}
static void jarr_u64(FILE *f,const uint64_t *v,unsigned n){
    fputc('[',f);
    for(unsigned i=0;i<n;i++)fprintf(f,"%s%llu",i?",":"",(unsigned long long)v[i]);
    fputc(']',f);
}
static void jpose(FILE *f,const struct RgdsP3PoseCensus *p){
    int first=1;fputc('{',f);
    jkv_u64(f,&first,"calls",p->calls);
    jkv_u64(f,&first,"passes",p->passes);
    jkv_u64(f,&first,"draws",p->draws);
    jkv_u64(f,&first,"batches",p->batches);
    jkv_u64(f,&first,"triangles",p->triangles);
    jkv_u64(f,&first,"clears",p->clears);
    jkv_u64(f,&first,"depth_discards",p->depth_discards);
    jkv_u64(f,&first,"decal_entries",p->decal_entries);
    jkv_u64(f,&first,"decal_exits",p->decal_exits);
    jkv_u64(f,&first,"lazy_deferred",p->lazy_deferred);
    jkv_u64(f,&first,"lazy_materialized",p->lazy_materialized);
    jkv_u64(f,&first,"fbo_transitions",p->fbo_transitions);
    jkv_u64(f,&first,"fbo_redundant_binds",p->fbo_redundant_binds);
    fputc('}',f);
}
static void jpass(FILE *f,const struct RgdsP3PassRecord *r){
    int first=1;fputc('{',f);
    jkv_u64(f,&first,"seq",r->seq);
    jkv_u32(f,&first,"kind",r->kind);
    jkv_str(f,&first,"kind_name",kind_name(r->kind));
    jkv_u32(f,&first,"pose",r->pose);
    jkv_u32(f,&first,"hidden",r->hidden);
    jkv_u32(f,&first,"role",r->role);
    jkv_str(f,&first,"role_name",role_name(r->role));
    jkv_u32(f,&first,"lazy",r->lazy);
    jkv_u32(f,&first,"width",r->width);
    jkv_u32(f,&first,"height",r->height);
    jkv_u64(f,&first,"draws",r->draws);
    jkv_u64(f,&first,"batches",r->batches);
    jkv_u64(f,&first,"immediate_draws",r->immediate_draws);
    jkv_u64(f,&first,"triangles",r->triangles);
    jkv_u64(f,&first,"elided_batches",r->elided_batches);
    jkv_u64(f,&first,"elided_triangles",r->elided_triangles);
    jkv_u64(f,&first,"clears",r->clears);
    jkv_u64(f,&first,"clear_color_depth",r->clear_color_depth);
    jkv_u64(f,&first,"depth_discards",r->depth_discards);
    jkv_u64(f,&first,"decal_requests",r->decal_requests);
    jkv_u64(f,&first,"decal_entries",r->decal_entries);
    jkv_u64(f,&first,"decal_exits",r->decal_exits);
    jkv_u64(f,&first,"fbo_binds",r->fbo_binds);
    jkv_u64(f,&first,"fbo_transitions",r->fbo_transitions);
    jkv_u64(f,&first,"fbo_redundant_binds",r->fbo_redundant_binds);
    jkv_u64(f,&first,"layers",r->layers);
    jkv_u64(f,&first,"plain_layers",r->plain_layers);
    jkv_u64(f,&first,"effect_layers",r->effect_layers);
    jkv_u64(f,&first,"overlay_draws",r->overlay_draws);
    jkv_u64(f,&first,"reads",r->reads);
    jkv_u64(f,&first,"read_bytes",r->read_bytes);
    jkv_u64(f,&first,"model_attachment_bytes_d4",r->model_attachment_bytes_d4);
    jkv_u64(f,&first,"model_clear_bytes_d4",r->model_clear_bytes_d4);
    jkv_u64(f,&first,"model_layer_bytes_d4",r->model_layer_bytes_d4);
    fputc('}',f);
}
int rgds_p3_pass_census_write_json(FILE *f){
    if(!f)return 0;
    const struct RgdsP3PassCensus *c=&g.c;
    int f1=1;
    fputc('{',f);
    jkv_u32(f,&f1,"schema",c->schema?c->schema:RGDS_P3_PASS_CENSUS_SCHEMA);
    jkv_i(f,&f1,"enabled",g.enabled);
    jkv_str(f,&f1,"mode","opt_in_pass_census_counters_no_hw_timers");
    fputs(",\"evidence\":{",f);
    int e=1;
    jkv_str(f,&e,"counters","observed GL call/pass counts (D3/C3 host); no hardware attribution");
    jkv_str(f,&e,"model_bytes","D4 uncompressed attachment model (RGBA8 4B/px, D24 4B/px); NOT measured; AFBC/CRC/compression/valid-data not modeled");
    jkv_i(f,&e,"hardware_timers",0);
    jkv_i(f,&e,"added_sync_queries_readbacks",0);
    fputc('}',f);
    int a=1;
    fputs(",\"passes\":{",f);a=1;
    jkv_u64(f,&a,"total",c->passes_total);
    jkv_u64(f,&a,"completed",c->completed_passes);
    jkv_u64(f,&a,"top_frames_finished",c->top_frames_finished);
    jkv_u64(f,&a,"canonical",c->canonical_passes);
    jkv_u64(f,&a,"upper",c->upper_passes);
    jkv_u64(f,&a,"upper_eager",c->upper_eager_passes);
    jkv_u64(f,&a,"upper_lazy",c->upper_lazy_passes);
    jkv_u64(f,&a,"preview",c->preview_passes);
    jkv_u64(f,&a,"lazy_canonical",c->lazy_canonical_passes);
    jkv_u64(f,&a,"hidden_canonical",c->hidden_canonical_passes);
    jkv_u64(f,&a,"immediate",c->immediate_passes);
    jkv_u64(f,&a,"compose",c->compose_passes);
    jkv_u64(f,&a,"compose_scanout_upper",c->compose_scanout_upper_passes);
    jkv_u64(f,&a,"compose_scanout_lower",c->compose_scanout_lower_passes);
    fputc('}',f);
    fputs(",\"pose_calls\":{",f);int pc=1;
    jkv_u64(f,&pc,"pose_1",c->pose_calls[0]);
    jkv_u64(f,&pc,"pose_2",c->pose_calls[1]);
    jkv_u64(f,&pc,"pose_3",c->pose_calls[2]);
    jkv_u64(f,&pc,"hidden_canonical",c->hidden_pose_calls);
    fputc('}',f);
    fputs(",\"pose\":[",f);jpose(f,&c->pose[0]);fputc(',',f);jpose(f,&c->pose[1]);fputc(',',f);jpose(f,&c->pose[2]);fputc(']',f);
    fputs(",\"hidden\":",f);jpose(f,&c->hidden);
    fputs(",\"targets\":{\"role_names\":[",f);
    for(unsigned i=0;i<RGDS_P3_TGT_CLASSES;i++)fprintf(f,"%s\"%s\"",i?",":"",role_name(i));
    fputs("],\"binds\":",f);jarr_u64(f,c->target_binds,RGDS_P3_TGT_CLASSES);
    fputs(",\"entries\":",f);jarr_u64(f,c->target_entries,RGDS_P3_TGT_CLASSES);
    fputs(",\"transition_matrix\":[",f);
    for(unsigned i=0;i<RGDS_P3_TGT_CLASSES;i++){
        if(i)fputc(',',f);
        jarr_u64(f,c->transition_matrix[i],RGDS_P3_TGT_CLASSES);
    }
    fputs("]}",f);
    int q=1;
    fputs(",\"fbo\":{",f);q=1;
    jkv_u64(f,&q,"binds",c->fbo_binds);
    jkv_u64(f,&q,"read_binds",c->fbo_read_binds);
    jkv_u64(f,&q,"redundant_binds",c->fbo_redundant_binds);
    jkv_u64(f,&q,"transitions",c->fbo_transitions);
    jkv_u64(f,&q,"read_transitions",c->fbo_read_transitions);
    fputc('}',f);
    fputs(",\"clears\":{",f);q=1;
    jkv_u64(f,&q,"geometry_clears",c->geometry_clears);
    jkv_u64(f,&q,"canonical_clears",c->canonical_clears);
    jkv_u64(f,&q,"upper_clears",c->upper_clears);
    jkv_u64(f,&q,"preview_clears",c->preview_clears);
    jkv_u64(f,&q,"lazy_canonical_clears",c->lazy_canonical_clears);
    jkv_u64(f,&q,"immediate_clears",c->immediate_clears);
    jkv_u64(f,&q,"compose_clears",c->compose_clears);
    jkv_u64(f,&q,"compose_full_overwrites",c->compose_full_overwrites);
    jkv_u64(f,&q,"compose_stacked_invalidates",c->compose_stacked_invalidates);
    jkv_u64(f,&q,"scanout_invalidates",c->scanout_invalidates);
    jkv_u64(f,&q,"depth_discards",c->depth_discards);
    jkv_u64(f,&q,"invalidate_color_calls",c->invalidate_color_calls);
    jkv_u64(f,&q,"invalidate_depth_calls",c->invalidate_depth_calls);
    fputc('}',f);
    fputs(",\"decal\":{",f);q=1;
    jkv_u64(f,&q,"requests",c->decal_requests);
    jkv_u64(f,&q,"entries",c->decal_entries);
    jkv_u64(f,&q,"exits",c->decal_exits);
    jkv_u64(f,&q,"alias_entries",c->decal_alias_entries);
    jkv_u64(f,&q,"noalias_entries",c->decal_noalias_entries);
    fputc('}',f);
    fputs(",\"lazy_canonical\":{",f);q=1;
    jkv_u64(f,&q,"deferred",c->lazy_deferred);
    jkv_u64(f,&q,"materialized",c->lazy_materialized);
    jkv_u64(f,&q,"unneeded",c->lazy_unneeded);
    fputc('}',f);
    fputs(",\"draws\":{",f);q=1;
    jkv_u64(f,&q,"total",c->draws);
    jkv_u64(f,&q,"batches",c->batches);
    jkv_u64(f,&q,"immediate",c->immediate_draws);
    jkv_u64(f,&q,"triangles",c->triangles);
    fputs(",\"by_target\":",f);jarr_u64(f,c->draws_by_target,3);
    fputs(",\"triangles_by_target\":",f);jarr_u64(f,c->triangles_by_target,3);
    fputs(",\"by_material\":",f);jarr_u64(f,c->draws_by_material,5);
    fputs(",\"triangles_by_material\":",f);jarr_u64(f,c->triangles_by_material,5);
    jkv_u64(f,&q,"elided_empty_scissor",c->elided_empty_scissor);
    jkv_u64(f,&q,"elided_const_alpha",c->elided_const_alpha);
    jkv_u64(f,&q,"elided_no_effect",c->elided_no_effect);
    jkv_u64(f,&q,"elided_triangles",c->elided_empty_scissor_triangles+
        c->elided_const_alpha_triangles+c->elided_no_effect_triangles);
    fputc('}',f);
    fputs(",\"records\":{",f);q=1;
    jkv_u64(f,&q,"seals",c->record_seals);
    jkv_u64(f,&q,"batches",c->record_batches);
    jkv_u64(f,&q,"vertices",c->record_vertices);
    fputc('}',f);
    fputs(",\"compose\":{",f);q=1;
    jkv_u64(f,&q,"passes",c->compose_passes);
    jkv_u64(f,&q,"layers",c->compose_layers);
    jkv_u64(f,&q,"plain_layers",c->compose_plain_layers);
    jkv_u64(f,&q,"effect_layers",c->compose_effect_layers);
    jkv_u64(f,&q,"overlay_draws",c->compose_overlay_draws);
    jkv_u64(f,&q,"clears",c->compose_clears);
    jkv_u64(f,&q,"full_overwrites",c->compose_full_overwrites);
    fputc('}',f);
    fputs(",\"uploads\":{",f);q=1;
    jkv_u64(f,&q,"bottom_uploads",c->bottom_uploads);
    jkv_u64(f,&q,"bottom_upload_bytes",c->bottom_upload_bytes);
    jkv_u64(f,&q,"bottom_partial_uploads",c->bottom_partial_uploads);
    jkv_u64(f,&q,"bottom_unchanged",c->bottom_unchanged);
    jkv_u64(f,&q,"upper_targets_prepared",c->upper_targets_prepared);
    fputc('}',f);
    fputs(",\"targets_opened\":{",f);q=1;
    jkv_u64(f,&q,"canonical",c->canonical_targets_opened);
    jkv_u64(f,&q,"preview",c->preview_targets_opened);
    jkv_u64(f,&q,"scanout_upper",c->scanout_upper_targets_opened);
    jkv_u64(f,&q,"scanout_lower",c->scanout_lower_targets_opened);
    fputc('}',f);
    fputs(",\"reads\":{",f);q=1;
    jkv_u64(f,&q,"calls",c->read_calls);
    jkv_u64(f,&q,"bytes",c->read_bytes);
    jkv_u64(f,&q,"preview_captures",c->preview_captures);
    fputc('}',f);
    fputs(",\"model_bytes_d4\":{",f);q=1;
    jkv_str(f,&q,"evidence","D4 uncompressed attachment model; NOT measured hardware bytes");
    jkv_u64(f,&q,"pass_color_attachment",c->model_pass_color_attachment_bytes_d4);
    jkv_u64(f,&q,"pass_depth_attachment",c->model_pass_depth_attachment_bytes_d4);
    jkv_u64(f,&q,"geometry_clear",c->model_geometry_clear_bytes_d4);
    jkv_u64(f,&q,"depth_discard_avoided",c->model_depth_discard_avoided_bytes_d4);
    jkv_u64(f,&q,"compose_layer_write",c->model_compose_layer_write_bytes_d4);
    jkv_u64(f,&q,"compose_clear",c->model_compose_clear_bytes_d4);
    jkv_u64(f,&q,"upper_target_prepare",c->model_upper_target_prepare_bytes_d4);
    fputc('}',f);
    fputs(",\"last_passes\":[",f);
    unsigned start=(c->ring_count>=RGDS_P3_PASS_CENSUS_MAX_PASSES)?c->ring_next:0;
    for(unsigned i=0;i<c->ring_count;i++){
        if(i)fputc(',',f);
        jpass(f,&c->ring[(start+i)%RGDS_P3_PASS_CENSUS_MAX_PASSES]);
    }
    fputs("]}\n",f);
    return ferror(f)?0:1;
}
int rgds_p3_pass_census_write_jsonl(FILE *f){
    if(!f)return 0;
    const struct RgdsP3PassCensus *c=&g.c;
    unsigned start=(c->ring_count>=RGDS_P3_PASS_CENSUS_MAX_PASSES)?c->ring_next:0;
    for(unsigned i=0;i<c->ring_count;i++){
        fputs("{\"schema\":1,\"type\":\"pass\"",f);
        const struct RgdsP3PassRecord *r=&c->ring[(start+i)%RGDS_P3_PASS_CENSUS_MAX_PASSES];
        int first=0;
        jkv_u64(f,&first,"seq",r->seq);
        jkv_u32(f,&first,"kind",r->kind);
        jkv_str(f,&first,"kind_name",kind_name(r->kind));
        jkv_u32(f,&first,"pose",r->pose);
        jkv_u32(f,&first,"hidden",r->hidden);
        jkv_u32(f,&first,"role",r->role);
        jkv_str(f,&first,"role_name",role_name(r->role));
        jkv_u32(f,&first,"width",r->width);
        jkv_u32(f,&first,"height",r->height);
        jkv_u64(f,&first,"draws",r->draws);
        jkv_u64(f,&first,"triangles",r->triangles);
        jkv_u64(f,&first,"clears",r->clears);
        jkv_u64(f,&first,"depth_discards",r->depth_discards);
        jkv_u64(f,&first,"decal_entries",r->decal_entries);
        jkv_u64(f,&first,"decal_exits",r->decal_exits);
        jkv_u64(f,&first,"fbo_binds",r->fbo_binds);
        jkv_u64(f,&first,"fbo_transitions",r->fbo_transitions);
        jkv_u64(f,&first,"layers",r->layers);
        jkv_u64(f,&first,"model_attachment_bytes_d4",r->model_attachment_bytes_d4);
        jkv_u64(f,&first,"model_clear_bytes_d4",r->model_clear_bytes_d4);
        jkv_u64(f,&first,"model_layer_bytes_d4",r->model_layer_bytes_d4);
        fputs("}\n",f);
    }
    return ferror(f)?0:1;
}
int rgds_p3_pass_census_write_json_file(const char *path){
    if(!path||!*path)return 0;
    FILE *f=fopen(path,"w");
    if(!f)return 0;
    int ok=rgds_p3_pass_census_write_json(f);
    if(fclose(f))ok=0;
    return ok;
}
int rgds_p3_pass_census_write_jsonl_file(const char *path){
    if(!path||!*path)return 0;
    FILE *f=fopen(path,"w");
    if(!f)return 0;
    int ok=rgds_p3_pass_census_write_jsonl(f);
    if(fclose(f))ok=0;
    return ok;
}
