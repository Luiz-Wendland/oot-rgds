/* Differential fixture: candidate vs independently materialized donor body.
 * Synthetic callbacks are observable and compare full ordered arguments, RNG
 * consumption, returned results and state. No ROM or retail assets. */
#include "native_water_spawn.h"
#include "save.h"
#include "rand.h"
#include "z_lib.h"
#include "string.h"

void EnEncount1_Init(Actor *, PlayState *);
void reference_water_spawn(EnEncount1 *, PlayState *);
void reference_original_water_spawn(EnEncount1 *, PlayState *);
SaveContext gSaveContext;
static PlayState play, initialPlay, actualPlay;
static Player player, initialPlayer, actualPlayer;
static SaveContext initialSave, actualSave;
static EnEncount1 actor, initialActor, actualActor;
static int enabled, mask, failAt, rayIndex, spawnIndex, badDepth, killed;
static f32 expectedDepth, floors[4];
static u32 rng, seed;
static u32 events[512], actualEvents[512], nEvents, actualN, overflow;
static u32 actualRng, actualOverflow;
static int actualBad, actualRay, actualSpawn;

static int bytes_differ(const void *a, const void *b, u32 n) { const u8 *x=a, *y=b; while(n--) if (*x++!=*y++) return 1; return 0; }
static u32 bits(f32 v) { union { f32 f; u32 u; } x; x.f=v; return x.u; }
static f32 adjacent(f32 v, int up) {
    union { f32 f; u32 u; } x; x.f=v;
    if ((x.u & 0x7fffffffU)==0) x.u=up ? 1u : 0x80000001u;
    else if ((x.u>>31) == (u32)up) x.u--; else x.u++;
    return x.f;
}
static void event(u32 v) {
    if (bits(player.actor.depthInWater) != bits(expectedDepth)) badDepth++;
    if (nEvents < sizeof(events)/sizeof(events[0])) events[nEvents++] = v;
    else overflow++;
}
static void vec(Vec3f *v) { event(bits(v->x)); event(bits(v->y)); event(bits(v->z)); }
int PortRgds_FixWaterSpawnsEnabled(void) { if (bits(player.actor.depthInWater)!=bits(expectedDepth)) badDepth++; return enabled; }
u8 Player_GetMask(PlayState *p) { event(2); event(p == &play); event(mask); return mask; }
f32 Rand_CenteredFloat(f32 range) {
    f32 value;
    rng = rng * 1664525u + 1013904223u;
    value = ((s32)((rng >> 24) & 255) - 128) * (range / 256.0f);
    event(3); event(bits(range)); event(rng); event(bits(value)); return value;
}
f32 Rand_ZeroFloat(f32 range) { event(4); event(bits(range)); return 0.0f; }
f32 Math_SinS(s16 a) { f32 v = (a % 97) / 100.0f; event(5); event((u16)a); event(bits(v)); return v; }
f32 Math_CosS(s16 a) { f32 v = (a % 83) / 100.0f; event(6); event((u16)a); event(bits(v)); return v; }
f32 BgCheck_EntityRaycastDown4(CollisionContext *c, CollisionPoly **poly, s32 *bg, Actor *a, Vec3f *p) {
    f32 result = floors[rayIndex < 4 ? rayIndex : 3];
    event(7); event(c == &play.colCtx); event(a == &actor.actor); vec(p);
    event(bits(result)); rayIndex++; *poly = 0; *bg = BGCHECK_SCENE; return result;
}
Actor *Actor_SpawnAsChild(ActorContext *c, Actor *parent, PlayState *p, s16 id, f32 x, f32 y, f32 z,
                          s16 rx, s16 ry, s16 rz, s16 params) {
    int success = spawnIndex != failAt;
    event(8); event(c == &play.actorCtx); event(parent == &actor.actor); event(p == &play);
    event((u16)id); event(bits(x)); event(bits(y)); event(bits(z));
    event((u16)rx); event((u16)ry); event((u16)rz); event((u16)params); event(success);
    spawnIndex++; return success ? &player.actor : 0;
}
void Actor_Kill(Actor *a) { (void)a; killed++; }
u32 SurfaceType_GetFloorType(CollisionContext *c, CollisionPoly *p, s32 bg) {
    (void)c; (void)p; (void)bg; return 0;
}

void PRINTF(const char *fmt, ...) {
    (void)fmt;
}

static void reset_run(void) {
    play=initialPlay; player=initialPlayer; actor=initialActor; gSaveContext=initialSave;
    rng=seed; nEvents=overflow=0; badDepth=rayIndex=spawnIndex=0;
    expectedDepth=player.actor.depthInWater;
}
static int compare(int original) {
    u32 i;
    reset_run(); EnEncount1_SpawnStalchildOrWolfos(&actor,&play);
    actualActor=actor; actualPlayer=player; actualPlay=play; actualSave=gSaveContext;
    actualRng=rng; actualN=nEvents; actualOverflow=overflow; actualBad=badDepth;
    actualRay=rayIndex; actualSpawn=spawnIndex;
    for(i=0;i<nEvents;i++) actualEvents[i]=events[i];
    reset_run();
    if (original) reference_original_water_spawn(&actor,&play); else reference_water_spawn(&actor,&play);
    if (badDepth || actualBad || overflow || actualOverflow || nEvents!=actualN || rng!=actualRng ||
        rayIndex!=actualRay || spawnIndex!=actualSpawn) return 1;
    for(i=0;i<nEvents;i++) if(events[i]!=actualEvents[i]) return 2;
    if (bytes_differ(&actor,&actualActor,sizeof(actor)) || bytes_differ(&player,&actualPlayer,sizeof(player)) ||
        bytes_differ(&play,&actualPlay,sizeof(play)) || bytes_differ(&gSaveContext,&actualSave,sizeof(gSaveContext))) return 3;
    return 0;
}
static void setup(unsigned scenario, unsigned iteration, int mode) {
    f32 y = (iteration & 1) ? -50.0f : 100.0f;
    static const f32 depths[] = {-32001.0f,-32000.0f,-31999.0f,-100.0f,-10.0f,-1.0f,-0.0f,
                                  0.0f,1.0f,10.0f,100.0f,31999.0f,32000.0f,32001.0f};
    f32 depth=depths[(iteration/2)%(sizeof(depths)/sizeof(depths[0]))];
    f32 threshold = mode ? y+depth : y-depth;
    memset(&initialPlay,0,sizeof(initialPlay)); memset(&initialPlayer,0,sizeof(initialPlayer));
    memset(&initialActor,0,sizeof(initialActor)); memset(&initialSave,0,sizeof(initialSave));
    initialPlay.sceneId=SCENE_HYRULE_FIELD;
    initialPlay.actorCtx.actorLists[ACTORCAT_PLAYER].head=&player.actor;
    initialSave.save.nightFlag=1;
    initialPlayer.actor.world.pos.x=23.0f; initialPlayer.actor.world.pos.y=y; initialPlayer.actor.world.pos.z=-17.0f;
    initialPlayer.actor.floorHeight=y; initialPlayer.actor.floorBgId=BGCHECK_SCENE;
    initialPlayer.actor.bgCheckFlags=BGCHECKFLAG_GROUND; initialPlayer.actor.shape.rot.y=(s16)(iteration*977u);
    initialPlayer.actor.depthInWater=depth; initialPlayer.floorSfxOffset=SURFACE_SFX_OFFSET_GRASS;
    initialActor.actor.world.pos.y=y; initialActor.spawnType=(iteration & 1)?SPAWNER_WOLFOS:SPAWNER_STALCHILDREN;
    initialActor.maxCurSpawns=3; initialActor.maxTotalSpawns=5; initialActor.spawnRange=1000.0f;
    initialActor.killCount=(s16)(iteration%32); initialActor.outOfRangeTimer=4;
    enabled=mode; mask=0; failAt=-1; seed=0x946a3u+iteration*2654435761u+scenario;
    floors[0]=floors[1]=floors[2]=floors[3]=threshold+1.0f;
    switch (scenario) {
      case 0: break; /* multiple successful spawns, both RNG branches */
      case 1: failAt=0; break;
      case 2: failAt=1; break;
      case 3: floors[0]=threshold; break;
      case 4: floors[0]=threshold-1.0f; break;
      case 5: floors[0]=BGCHECK_Y_MIN; break;
      case 6: floors[0]=BGCHECK_Y_MIN-1.0f; break;
      case 7: floors[0]=BGCHECK_Y_MIN+1.0f; break;
      case 8: floors[1]=threshold-1.0f; break;
      case 9: initialActor.fieldSpawnTimer=60; break;
      case 10: initialActor.fieldSpawnTimer=1; break;
      case 11: initialPlayer.floorSfxOffset=SURFACE_SFX_OFFSET_DIRT; break;
      case 12: initialPlayer.actor.floorBgId=0; break;
      case 13: initialPlayer.actor.bgCheckFlags=0; break;
      case 14: initialPlayer.stateFlags1=PLAYER_STATE1_27; break;
      case 15: initialSave.save.nightFlag=0; break;
      case 16: mask=PLAYER_MASK_BUNNY; break;
      case 17: initialPlay.sceneId=SCENE_KOKIRI_FOREST; break;
      case 18: initialPlay.sceneId=SCENE_KOKIRI_FOREST; initialActor.actor.world.pos.y=y+101.0f; break;
      case 19: initialPlay.sceneId=SCENE_KOKIRI_FOREST; initialActor.actor.xzDistToPlayer=1001.0f; break;
      case 20: initialActor.curNumSpawn=3; break;
      case 21: initialActor.totalNumSpawn=5; break;
      case 22: initialPlay.sceneId=SCENE_KOKIRI_FOREST; failAt=1; break;
      case 23: initialActor.curNumSpawn=1; break;
      case 24: floors[0]=adjacent(threshold,0); break;
      case 25: floors[0]=adjacent(threshold,1); break;
    }
}
/* Independent mathematical rule: original break iff floorY < (playerY - depth);
 * water-surface break iff floorY < (playerY + depth). Checked directly against
 * rgds_fix_floor_under_water, independent of candidate and reference bodies. */
static int math_rule(void) {
    static const f32 depths[] = { 10.0f, -10.0f, 0.0f, 5.0f, -5.0f, 100.0f, -100.0f,
                                  32000.0f, -32000.0f, 1.0f, -1.0f };
    static const f32 ys[] = { 100.0f, -50.0f };
    f32 y, depth, floorY;
    size_t di, yi;
    int mode;

    for (mode = 0; mode < 2; mode++) {
        for (yi = 0; yi < sizeof(ys)/sizeof(ys[0]); yi++) {
            y = ys[yi];
            for (di = 0; di < sizeof(depths)/sizeof(depths[0]); di++) {
                depth = depths[di];
                /* Boundary, below, above the mathematical threshold. */
                floorY = y - depth - 1.0f;  /* below threshold -> break under original */
                if (rgds_fix_floor_under_water(floorY, y, depth, 0) == 0) return 1;
                floorY = y - depth;          /* at threshold -> no break (strict <) */
                if (rgds_fix_floor_under_water(floorY, y, depth, 0) != 0) return 2;
                floorY = y - depth + 1.0f;   /* above threshold -> no break under original */
                if (rgds_fix_floor_under_water(floorY, y, depth, 0) != 0) return 3;
                /* Water surface: floorY < (y + depth) when enabled. */
                floorY = y + depth - 1.0f;   /* below surface -> break under fix */
                if (rgds_fix_floor_under_water(floorY, y, depth, 1) == 0) return 4;
                floorY = y + depth;          /* at surface -> no break (strict <) */
                if (rgds_fix_floor_under_water(floorY, y, depth, 1) != 0) return 5;
                floorY = y + depth + 1.0f;   /* above surface -> no break under fix */
                if (rgds_fix_floor_under_water(floorY, y, depth, 1) != 0) return 6;
                /* The mathematical function applies regardless of depth value;
                 * BGCHECK_Y_MIN suppression is done by the caller, not here. */
            }
        }
    }
    return 0;
}

int main(void) {
    unsigned scenario,i,mode; int r;
    int mr;

    mr = math_rule(); if (mr) return 90 + mr;
    for(mode=0;mode<2;mode++) for(scenario=0;scenario<26;scenario++) for(i=0;i<112;i++) {
        setup(scenario,i,mode);
        r=compare(0); if(r) return 10+r;
        if(!mode) { r=compare(1); if(r) return 20+r; }
    }
    memset(&actor,0,sizeof(actor)); memset(&play,0,sizeof(play)); killed=0;
    play.sceneId=SCENE_HYRULE_FIELD;
    actor.actor.params=SPAWNER_PARAMS(SPAWNER_STALCHILDREN,1,1);
    EnEncount1_Init(&actor.actor,&play);
    if(killed || actor.updateFunc!=EnEncount1_SpawnStalchildOrWolfos) return 31;
    memset(&actor,0,sizeof(actor)); actor.actor.params=SPAWNER_PARAMS(SPAWNER_WOLFOS,1,1);
    EnEncount1_Init(&actor.actor,&play);
    if(killed || actor.updateFunc!=EnEncount1_SpawnStalchildOrWolfos) return 32;
    actor.actor.params=0; EnEncount1_Init(&actor.actor,&play); if(killed!=1) return 33;
    return 0;
}
