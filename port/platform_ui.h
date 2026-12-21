#ifndef RGDS_PLATFORM_UI_H
#define RGDS_PLATFORM_UI_H
#include "rgds_panel.h"
#include "rgds_settings_panel.h"

/* CPU-only lower screen owner; no SDL, GLES, or swap operations. */
struct RgdsUiNavigation {
    unsigned previous;
    int armed,release_pending;
    uint64_t repeat_at;
};
struct RgdsPlatformUi {
    struct RgdsPanel panel;
    struct RgdsTouch touch;
    struct RgdsSettingsPanel settings;
    struct RgdsUiNavigation menu_input;
    int64_t settings_contact;
    int button_drawn,needs_present;
    int exit_confirm,exit_drawn,exit_restore_pending;
    int64_t exit_contact;
    int exit_contact_choice,exit_contact_dragged;
};
struct RgdsUiTouchResult {int accepted,opened,swallowed;};
void rgds_ui_begin(struct RgdsPlatformUi *u);
void rgds_ui_init_panels(struct RgdsPlatformUi *u);
void rgds_ui_clear_navigation(struct RgdsUiNavigation *n);
void rgds_ui_cancel_touch(struct RgdsPlatformUi *u);
void rgds_ui_reset_input(struct RgdsPlatformUi *u);
int rgds_ui_is_open(const struct RgdsPlatformUi *u);
int rgds_ui_open(struct RgdsPlatformUi *u);
void rgds_ui_request_exit(struct RgdsPlatformUi *u);
int rgds_ui_exit_confirmed(const struct RgdsPlatformUi *u);
void rgds_ui_exit_cancel(struct RgdsPlatformUi *u);
int rgds_ui_exit_button(struct RgdsPlatformUi *u,unsigned edge);
unsigned rgds_ui_menu_edges(struct RgdsUiNavigation *n,unsigned buttons,
                             unsigned raw,int hotkey_held,uint64_t now);
void rgds_ui_menu_navigate(struct RgdsPlatformUi *u,unsigned edge);
void rgds_ui_release_gate(struct RgdsUiNavigation *n,unsigned raw,int hotkey_held);
int rgds_ui_mouse(struct RgdsPlatformUi *u,int x,int y,int ww,int wh,int w,int h,int fallback);
struct RgdsUiTouchResult rgds_ui_finger(struct RgdsPlatformUi *u,int event,int64_t contact,
                                       double x,double y,int w,int h,int fallback);
void rgds_ui_script_tap(struct RgdsPlatformUi *u,int x,int y);
int rgds_ui_owns_tick(struct RgdsPlatformUi *u,int hotkey_owned);
void rgds_ui_clear_game_requests(void);
uint16_t rgds_ui_poll_game(struct RgdsPlatformUi *u,uint16_t buttons,int owned);
void rgds_ui_persist_map_zoom(struct RgdsPlatformUi *u);
int rgds_ui_draw(struct RgdsPlatformUi *u,int fallback);
void rgds_ui_draw_restore(struct RgdsPlatformUi *u,int fallback);
int rgds_ui_reset_scene(struct RgdsPlatformUi *u,int fallback);
void rgds_ui_probe(struct RgdsPlatformUi *u);
/* Borrowed pixels valid until next UI mutation. */
const uint8_t *rgds_ui_pixels(const struct RgdsPlatformUi *u);
#endif
