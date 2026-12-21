#ifndef RGDS_PLATFORM_SETTINGS_H
#define RGDS_PLATFORM_SETTINGS_H
struct RgdsPanel;
/* Single owner-thread registration. The panel is process-lifetime storage,
 * not a scene pointer. Call only after graphics initialization. */
int rgds_platform_register_settings(struct RgdsPanel *panel,int right_stick);
/* Effective renderer mode; may differ from the persisted preference after a
 * safe session-only fallback. */
int rgds_platform_effective_resolution(void);
#endif
