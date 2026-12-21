#ifndef RGDS_NATIVE_MAP_UPPER_BIND_H
#define RGDS_NATIVE_MAP_UPPER_BIND_H

/* Forced only for src/code/z_map_exp.c in Makefile.native (alongside
 * port/native_donor_paths.h, which defines __3DS__ for the donor's
 * floor-map export and minimap hooks).
 *
 * Keep Minimap_Draw interposable so port/native_map_upper_bind.c can
 * supply the strong replacement covering all RG DS hunks in
 * z_map_exp.c that __3DS__ alone does not activate:
 *   - Minimap_ExportToBottom deliberate-hide frame clearing & serial bump
 *     (while keeping the panel snapshot intact when paused)
 *   - rgds_fix_entrance_visible() bounds check, base-map flag lookup,
 *     and optional zero-Y exclusion in both lower and upper paths
 *   - signed-coordinate * 4 instead of << 2 for gSPTextureRectangle on
 *     the overworld upper-screen entrance icon path
 *
 * All other z_map_exp.c functions (Map_Init*, Map_Destroy, Map_Update,
 * Map_ExportFloors, Minimap_DrawCompassIcons, etc.) remain pristine in
 * the donor object. */
#pragma weak Minimap_Draw

#endif
