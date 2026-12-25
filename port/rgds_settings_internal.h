#ifndef RGDS_SETTINGS_INTERNAL_H
#define RGDS_SETTINGS_INTERNAL_H
#include "rgds_settings.h"

/* Private model/store boundary. Model owns live state and consumer
 * callbacks; storage reads/writes explicit values, never live globals. */
extern const int rgds_settings_image_keys[RGDS_IMAGE_FIELDS];
int rgds_settings_value_valid(int option,int value);
int rgds_settings_image_matches(const struct RgdsSettings *s,int preset);
void rgds_settings_remember_image(struct RgdsSettings *s);
int rgds_settings_valid_image_state(const struct RgdsSettings *s);

/* Load commits the output only on success, including ENOENT defaults.
 * Save publishes by rename. A parent sync failure does not roll it back. */
int rgds_settings_store_load(const char *path,struct RgdsSettings *out);
enum { RGDS_STORE_FAILED, RGDS_STORE_SYNCED, RGDS_STORE_PUBLISHED };
int rgds_settings_sync_parent(const char *path);
int rgds_settings_store_save(const char *path,const struct RgdsSettings *candidate);
#endif
