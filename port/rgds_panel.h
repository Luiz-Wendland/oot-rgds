#ifndef RGDS_PANEL_INCLUDED_H
#define RGDS_PANEL_INCLUDED_H
#include <stdint.h>
#include <stddef.h>
#include "port_minimap.h"
#define RGDS_PANEL_W 320
#define RGDS_PANEL_H 240
#define RGDS_MAP_BASE_W 188
#define RGDS_MAP_BASE_H 170
/* The physical touch events must refer to the bottom display only, after
 * firmware orientation correction. The normalized path uses the stacked
 * SDL window (top first) and rejects top-panel contacts. */
struct RgdsTouch { int held, queued; int64_t contact; int x,y, tap_x,tap_y; int moved; };
void rgds_touch_reset(struct RgdsTouch *t);
int rgds_touch_stacked(struct RgdsTouch *t,int event,int64_t contact,int x,int y,int w,int h);
int rgds_touch_bottom(struct RgdsTouch *t,int event,int64_t contact,int x,int y);
enum { RGDS_TOUCH_DOWN=1, RGDS_TOUCH_MOVE=2, RGDS_TOUCH_UP=3 };
enum { PANEL_PAGE_MAP=0, PANEL_PAGE_ITEMS=1, PANEL_PAGE_GEAR=2, PANEL_PAGE_QUEST=3, PANEL_PAGE_COUNT=4 };
struct RgdsPanel {
    unsigned play_serial,hud_serial,map_serial;
    unsigned play_age,hud_age,map_age;
    unsigned floor_serial,floor_age,floor_requested_serial;
    int floor_count,floor_view,floor_ready,map_dirty;
    unsigned map_compositions;
    PortFloorMap floor_snapshot; /* tex is NULL or points into floor_source */
    uint8_t floor_source[4096];
    /* Visibility belongs to a confirmed save session, not a PlayState. */
    unsigned session_epoch;
    int active, hud_live, touch_allowed, paused, map_live, map_owned;
    int hud_navi, hud_drawn_navi;
    int held_pad;
    uint16_t previous_pad;
    /* Phase 2 interactive pages, HUD options, and touch safety. */
    int page, drawn_page;
    int selected_item_slot, drawn_selected_slot;
    int map_zoom, drawn_map_zoom, map_zoom_dirty;
    int show_enemy_hp, drawn_show_enemy_hp;
    int touch_lockout;
    /* Brief visual acknowledgement of an accepted tap; never drives input. */
    int tap_feedback_ticks,tap_feedback_x,tap_feedback_y,drawn_tap_feedback_ticks;
    int drawn_tap_feedback_x,drawn_tap_feedback_y;
    int drawn_save_notice;
    int last_link_age;
    int page_notice; /* 0 = none, 1 = age restricted */
    int drawn_page_notice;
    PortHudInfo hud;
    /* Exact owned HUD snapshot, independent from moving map markers. */
    PortHudInfo hud_drawn;
    int draw_mode,hud_drawn_pad,hud_drawn_touch;
    unsigned icon_mask,hud_redraws;
    uint8_t icon_bytes[6][4096]; /* 0..2: C-btns, 3: Ocarina, 4: Boots, 5: B-item */
    unsigned page_icon_mask;
    uint8_t page_icon_ids[24];
    uint8_t page_icon_bytes[24][4096];
    /* Owned byte-exact cache of the room map, never a retained donor pointer. */
    unsigned map_base_builds;
    int map_base_valid,map_base_has_pixels,map_key[11];
    float map_scale,map_ox,map_oy;
    PortMinimap map_snapshot; /* tex points only to the owned byte array below */
    uint8_t map_source[256*256/2];
    uint8_t map_base[RGDS_MAP_BASE_W*RGDS_MAP_BASE_H*4];
    uint8_t rgba[RGDS_PANEL_W*RGDS_PANEL_H*4];
    uint8_t previous[RGDS_PANEL_W*RGDS_PANEL_H*4];
};
/* Hooks called by the native donor only after real FileSelect_LoadGame,
 * or when leaving normal play. Both run on the game owner thread. */
void PortRgds_HudSessionBegin(void);
void PortRgds_HudSessionEnd(void);
/* Notify the owned lower panel after the canonical SRAM commit completes.
 * Only a durable commit is displayed; non-durable results are ignored. */
void rgds_panel_autosave_result(int durable);
/* Reset scene data. A confirmed session retains only owned HUD bytes and
 * scalar values; maps and all input are retired. */
void rgds_panel_init(struct RgdsPanel *p);
/* Optional explicit retirement for callers that know the transition. */
void rgds_panel_retire_scene(struct RgdsPanel *p,struct RgdsTouch *t,int keep_hud);
/* Call from game owner thread, once per logic update, while the donor's
 * map/icon pointers are valid. Input result is OR'd with physical N64 bits.
 * The game itself consumes ocarina/boots/assign/equip globals using its own rules. */
uint16_t rgds_panel_poll(struct RgdsPanel *p,struct RgdsTouch *t,uint16_t physical);
/* Draw a row-major RGBA panel using live donor globals. Returns 1 if pixels
 * changed, 0 if identical. No pointers retained beyond this call. */
int rgds_panel_draw(struct RgdsPanel *p);
void rgds_panel_probe(struct RgdsPanel *p,const struct RgdsTouch *t);
#endif
