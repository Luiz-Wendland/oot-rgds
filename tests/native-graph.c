#include "game.h"
#include "gfx.h"
#include "play_state.h"
#include "z_game_dlftbls.h"
#include "native_save_session.h"

GameStateOverlay gGameStateOverlayTable[GAMESTATE_ID_MAX];
u32 gSystemHeapSize = 123;
int gPortMenuInput;
static GameState state;
static int id, phase, fail, quit, error, scenario, frames, retired, opened, ended;
static int saves, exits, closed, bad, destroyed;
#define CHECK(x) do { if (!(x)) fail = __LINE__; } while (0)
extern void rgds_runtime_init(void *, u32);
void Runtime_Init(void *p, u32 n) { CHECK(!p && !n && !gSystemHeapSize); }
void PortDbgX(const char *s, unsigned x) { (void)s; (void)x; }
void Fault_AddHungupAndCrash(const char *s, int n) { (void)s; (void)n; __builtin_trap(); }
void Graph_Init(GraphicsContext *g) { CHECK(g && !phase); }
void Graph_Destroy(GraphicsContext *g) { CHECK(g && !phase); destroyed++; }
void Overlay_LoadGameState(GameStateOverlay *o) {
    CHECK(!phase);
    id = o - gGameStateOverlayTable;
    phase = 1;
}
void *SystemArena_Malloc(u32 n) { CHECK(phase == 1 && n == sizeof(state)); return &state; }
void Play_Init(GameState *s) { (void)s; }
void Play_Main(GameState *s) { (void)s; }
void GameState_Init(GameState *s, GameStateFunc init, GraphicsContext *g) {
    CHECK(phase == 1 && g && s == &state);
    s->init = init;
    s->main = id == GAMESTATE_PLAY ? Play_Main : NULL;
    s->running = 1;
    phase = 2;
}
GameStateFunc GameState_GetInit(GameState *s) { return s->init; }
u32 GameState_IsRunning(GameState *s) { return s->running; }
int PortRgds_ShouldQuit(void) { return quit; }
int PortRgds_ExitStatus(void) { return error; }
int PortRgds_RunUpdate(void (*update)(void *), void *p) {
    CHECK(phase == 2);
    update(p);
    return !quit;
}
void Graph_Update(GraphicsContext *g, GameState *s) {
    CHECK(g && phase == 2 && s == &state);
    if (id == GAMESTATE_FILE_SELECT) {
        CHECK(gPortMenuInput == 2 && ended == 1);
        s->init = Play_Init;
    }
    if (id == GAMESTATE_PLAY) {
        CHECK(opened == 1);
        if (++frames == 1) return;
        if (scenario != 2) {
            quit = 1;
            error = scenario;
            return;
        }
    }
    s->running = 0;
}
GameStateOverlay *Graph_GetNextGameState(GameState *s) {
    CHECK(!s->running && !quit);
    if (id == GAMESTATE_PLAY) return NULL;
    return &gGameStateOverlayTable[id == GAMESTATE_SETUP ? GAMESTATE_FILE_SELECT : GAMESTATE_PLAY];
}
void PortRgds_BadTransition(void) { bad++; quit = error = 1; }
void PortRgds_HudSessionEnd(void) { CHECK(phase == 1); ended++; }
void PortRgds_HudSessionBegin(void) { CHECK(phase == 2 && id == GAMESTATE_FILE_SELECT); opened++; }
void PortRgds_AutosaveAtSafePoint(PlayState *p, int exit) {
    CHECK((void *)p == &state && phase == 2 && !error && state.running);
    if (exit) exits++; else saves++;
}
void PortRgds_AutosaveSessionClosed(void) { CHECK(id == GAMESTATE_PLAY); closed++; }
void PortRgds_ResetGameUI(void) { CHECK(phase == 2); retired++; phase = 3; }
void GameState_Destroy(GameState *s) { CHECK(s == &state && phase == 3); phase = 4; }
void SystemArena_Free(void *p) { CHECK(p == &state && phase == 4); phase = 5; }
void Overlay_FreeGameState(GameStateOverlay *o) {
    CHECK(o == &gGameStateOverlayTable[id] && phase == 5);
    phase = 0;
}
int main(void) {
    int i;
    rgds_runtime_init(&state, 123);
    for (i = 0; i < GAMESTATE_ID_MAX; i++) gGameStateOverlayTable[i].instanceSize = sizeof(state);
    for (scenario = 0; scenario < 3; scenario++) {
        quit = error = frames = retired = opened = ended = gPortMenuInput = 0;
        saves = exits = closed = bad = destroyed = 0;
        Graph_ThreadEntry(NULL);
        CHECK(retired == 3 && destroyed == 1 && frames == 2 && !phase);
        CHECK(bad == (scenario == 2));
#ifdef RGDS_PRIVATE_AUTOSAVE
        CHECK(saves == 1 && exits == (scenario == 0) && closed == 1);
#else
        CHECK(!saves && !exits && !closed);
#endif
    }
    return fail;
}
