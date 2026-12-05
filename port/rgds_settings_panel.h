#ifndef RGDS_SETTINGS_PANEL_H
#define RGDS_SETTINGS_PANEL_H
#include <stdint.h>
#include "rgds_settings.h"
#include "rgds_panel.h"
struct RgdsSettingsPanel {
    struct RgdsSettingsMenu menu,drawn_menu;
    struct RgdsCapabilities drawn_caps;
    int swallow_contact,visible;
    int gesture_active,gesture_kind,gesture_x,gesture_y,gesture_scroll;
    uint8_t rgba[320*240*4],last[320*240*4];
};
void rgds_settings_panel_reset(struct RgdsSettingsPanel *p);
void rgds_settings_panel_cancel_touch(struct RgdsSettingsPanel *p);
/* returns 1 when menu owns this tick; consumed touches never reach gameplay */
int rgds_settings_panel_input(struct RgdsSettingsPanel *p,struct RgdsTouch *t,const char *path);
/* composited CPU bottom pixels; returns 1 only when changed */
int rgds_settings_panel_draw(struct RgdsSettingsPanel *p,const uint8_t *game,int game_changed);
#endif
