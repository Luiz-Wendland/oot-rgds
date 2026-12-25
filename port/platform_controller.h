#ifndef RGDS_PLATFORM_CONTROLLER_H
#define RGDS_PLATFORM_CONTROLLER_H

#include <SDL.h>
#include "banana_physical_input.h"
#include "banana_hotkeys.h"

/* Single owner, game/render thread. The platform coordinates ownership
 * transitions; controller internals never invoke the menu, game or GL. */
struct RgdsController {
    SDL_GameController *handle;
    struct RgdsPhysicalLatch latch;
    struct RgdsBananaHotkeys hotkeys;
    uint32_t blocked_buttons;
    int builtin;
};
struct RgdsPadState {
    uint16_t buttons;
    signed char x,y,camera_x,camera_y;
};

void rgds_controller_install_mappings(int board);
void rgds_controller_register_mappings(int board);
void rgds_controller_scan(struct RgdsController *c,int handheld,int f2_down);
void rgds_controller_close(struct RgdsController *c,int f2_down);
int rgds_controller_present(const struct RgdsController *c);
int rgds_controller_start_down(const struct RgdsController *c);
unsigned rgds_controller_menu_buttons(const struct RgdsController *c,int raw);
void rgds_controller_clear_latch(struct RgdsController *c);
void rgds_controller_block_held(struct RgdsController *c);
void rgds_controller_unbind(struct RgdsController *c);
void rgds_controller_clear_hotkeys(struct RgdsController *c);
int rgds_controller_hotkey_held(const struct RgdsController *c);
void rgds_controller_f2_event(struct RgdsController *c,int down,int start_down);
int rgds_controller_take_settings(struct RgdsController *c);
unsigned rgds_controller_take_actions(struct RgdsController *c);
/* Only the selected controller contributes. allow_latch is the caller's
 * game/menu ownership decision; hotkeys remain live regardless. */
void rgds_controller_button_event(struct RgdsController *c,int32_t instance,
                                  unsigned key,int down,int allow_latch,int trace);
/* Commit one 20 Hz input snapshot. Hotkey/menu arbitration remains with
 * the platform; the snapshot itself has no game or render side effects. */
struct RgdsPadState rgds_controller_sample(struct RgdsController *c,int suspended,
                                           int board,int menu_direction);

#endif
