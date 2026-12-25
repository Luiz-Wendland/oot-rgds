/* One cooperative game loop. The donor owns display-list construction;
 * the RG DS owns presentation, transitions, save boundaries and shutdown. */
#include "game.h"
#include "gfx.h"
#include "play_state.h"
#include "player.h"
#include "z_game_dlftbls.h"
#include "fault.h"
#include "libc64/malloc.h"
#include "libu64/runtime.h"
#include "native_save_session.h"

extern void Graph_Init(GraphicsContext *);
extern void Graph_Destroy(GraphicsContext *);
extern void Graph_Update(GraphicsContext *, GameState *);
extern GameStateOverlay *Graph_GetNextGameState(GameState *);
extern int PortRgds_RunUpdate(void (*)(void *), void *);
extern int PortRgds_ShouldQuit(void);
extern int PortRgds_ExitStatus(void);
extern void PortRgds_BadTransition(void);
extern void PortRgds_ResetGameUI(void);
extern void PortRgds_HudSessionBegin(void);
extern void PortRgds_HudSessionEnd(void);
extern void PortDbgX(const char *, unsigned);
extern int PortBenchmark_Entrance(void);
extern void PortBenchmark_PlayBegin(void);
extern void PortBenchmark_AfterUpdate(int scene, int room, float x, float y, float z, int yaw);
extern int gPortMenuInput;
extern u32 gSystemHeapSize;

/* The framebuffer and arena are separate mappings, so their address
 * difference is never a heap extent. Main is the sole caller. */
void rgds_runtime_init(void *start, u32 size) {
    (void)start;
    (void)size;
    gSystemHeapSize = 0;
    Runtime_Init(NULL, 0);
}

typedef struct {
    GraphicsContext *gfx;
    GameState *state;
    GameStateId id;
} NativeTick;

static void tick(void *arg) {
    NativeTick *t = arg;
    if (t->id == GAMESTATE_FILE_SELECT) gPortMenuInput = 2;
    Graph_Update(t->gfx, t->state);
    if (t->id == GAMESTATE_PLAY && PortBenchmark_Entrance() >= 0) {
        PlayState *play = (PlayState *)t->state;
        Player *player = GET_PLAYER(play);
        if (player != NULL) {
            PortBenchmark_AfterUpdate(play->sceneId, play->roomCtx.curRoom.num,
                                      player->actor.world.pos.x, player->actor.world.pos.y,
                                      player->actor.world.pos.z, player->actor.shape.rot.y);
        } else {
            PortBenchmark_AfterUpdate(play->sceneId, play->roomCtx.curRoom.num, 0.0f, 0.0f, 0.0f, 0);
        }
    }
    if (t->id == GAMESTATE_FILE_SELECT && !GameState_IsRunning(t->state) &&
        GameState_GetInit(t->state) == Play_Init)
        PortRgds_HudSessionBegin();
#ifdef RGDS_PRIVATE_AUTOSAVE
    if (t->state->main == Play_Main && GameState_IsRunning(t->state) && !PortRgds_ShouldQuit())
        PortRgds_AutosaveAtSafePoint((PlayState *)t->state, 0);
#endif
}

static GameStateOverlay *transition(NativeTick *t) {
    GameStateOverlay *next = NULL;
    if (!PortRgds_ShouldQuit()) {
        next = Graph_GetNextGameState(t->state);
        if (!next) {
            PortDbgX("graph: unknown next init", (unsigned)(uintptr_t)GameState_GetInit(t->state));
            PortRgds_BadTransition();
        }
    }
#ifdef RGDS_PRIVATE_AUTOSAVE
    if (t->id == GAMESTATE_PLAY) {
        if (PortRgds_ShouldQuit() && !PortRgds_ExitStatus() && GameState_IsRunning(t->state))
            PortRgds_AutosaveAtSafePoint((PlayState *)t->state, 1);
        if (next != &gGameStateOverlayTable[GAMESTATE_PLAY]) PortRgds_AutosaveSessionClosed();
    }
#endif
    return next;
}

void Graph_ThreadEntry(void *unused) {
    GraphicsContext gfx;
    GameStateOverlay *next = &gGameStateOverlayTable[GAMESTATE_SETUP];
    NativeTick current;
    (void)unused;
    current.gfx = &gfx;
    Graph_Init(&gfx);
    while (next) {
        GameStateOverlay *active = next;
        current.id = active - gGameStateOverlayTable;
        PortDbgX("graph: gamestate index", current.id);
        PortDbgX("graph: instance size", active->instanceSize);
        Overlay_LoadGameState(active);
        current.state = SystemArena_Malloc(active->instanceSize);
        if (!current.state) Fault_AddHungupAndCrash("native_graph.c", __LINE__);
        if (current.id == GAMESTATE_FILE_SELECT) PortRgds_HudSessionEnd();
        GameState_Init(current.state, active->init, &gfx);
        if (current.id == GAMESTATE_PLAY) PortBenchmark_PlayBegin();
        while (GameState_IsRunning(current.state) && !PortRgds_ShouldQuit()) {
            if (!PortRgds_RunUpdate(tick, &current)) break;
        }
        next = transition(&current);
        /* Release borrowed icons and map pointers before their overlay. */
        PortRgds_ResetGameUI();
        GameState_Destroy(current.state);
        SystemArena_Free(current.state);
        Overlay_FreeGameState(active);
    }
    Graph_Destroy(&gfx);
}
