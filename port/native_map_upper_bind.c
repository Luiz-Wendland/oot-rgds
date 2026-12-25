/* Strong Minimap_Draw replacement for pristine donor src/code/z_map_exp.c.
 *
 * Provenance: adapted from pinned donor src/code/z_map_exp.c:416-652
 * (commit 2e5f586466b95fd64eb82914a1fc5e83e3de3f94).
 *
 * Bound via `#pragma weak Minimap_Draw` in port/native_map_upper_bind.h
 * (force-included only for z_map_exp.c alongside native_donor_paths.h).
 * Covers the remaining RG DS deltas from native-base.diff that __3DS__
 * alone does not activate:
 *   1. Deliberate-hide empty frame publication (except while paused).
 *   2. Bounds-checked base-map entrance flag lookup + optional zero-Y
 *      exclusion via rgds_fix_entrance_visible() in both bottom and top
 *      screen paths.
 *   3. Signed coordinate `* 4` instead of `<< 2` on the overworld
 *      upper-screen entrance icon gSPTextureRectangle emission.
 *
 * Pristine z_map_exp.o continues to own Map_Init*, Map_Destroy,
 * Map_Update, Map_ExportFloors, Minimap_DrawCompassIcons, gMapData,
 * gPortFloorMap, gPortFloorReq, sPlayerInitial*, and sEntranceIconMapIndex.
 */
#include "gfx.h"
#include "gfx_setupdl.h"
#include "controller.h"
#include "map.h"
#include "printf.h"
#include "regs.h"
#include "sfx.h"
#include "play_state.h"
#include "player.h"
#include "save.h"
#include "port_minimap.h"
#include "rgds_fix_rules.h"

extern s16 sPlayerInitialPosX;
extern s16 sPlayerInitialPosZ;
extern s16 sPlayerInitialDirection;
extern s16 sEntranceIconMapIndex;

extern int PortRgds_FixEntranceIconsEnabled(void);
extern void Minimap_DrawCompassIcons(PlayState* play);
extern void MapMark_Draw(PlayState* play);
extern void MapMark_Export(PlayState* play);
extern u64 gMapDungeonEntranceIconTex[];

static int Map_RgdsEntranceVisible(int mapIndex) {
    if (gMapData == NULL) {
        return 0;
    }
    return rgds_fix_entrance_visible(mapIndex, sEntranceIconMapIndex,
                                     gMapData->owEntranceFlag,
                                     gMapData->owEntranceIconPosY,
                                     gSaveContext.save.info.infTable[INFTABLE_INDEX_1AX],
                                     PortRgds_FixEntranceIconsEnabled());
}

static s32 Minimap_ExportToBottomRgds(PlayState* play, s32 dungeon) {
    InterfaceContext* interfaceCtx = &play->interfaceCtx;
    s32 mapIndex = gSaveContext.mapIndex;
    Player* player = GET_PLAYER(play);
    PortMinimap* m = &gPortMinimap;

    /* A deliberate hide is not a missing export. Publish an empty frame
     * immediately, except during pause when the room snapshot must stay
     * intact and the game's mapSegment may contain the floor-map DMA. */
    if (!gPortMinimapOnBottom ||
        (!IS_PAUSED(&play->pauseCtx) &&
         (R_MINIMAP_DISABLED || interfaceCtx->minimapAlpha == 0))) {
        m->tex = NULL;
        m->w = m->h = 0;
        m->compass = m->numIcons = m->numMarks = 0;
        m->serial++;
        return gPortMinimapOnBottom != 0;
    }
    if (R_MINIMAP_DISABLED || (interfaceCtx->minimapAlpha == 0)) {
        return 1;
    }
    if (IS_PAUSED(&play->pauseCtx)) {
        return 1;
    }

    m->tex = NULL;
    m->numIcons = 0;
    m->numMarks = 0;
    if (dungeon) {
        m->compass = CHECK_DUNGEON_ITEM(DUNGEON_COMPASS, mapIndex);
        if (CHECK_DUNGEON_ITEM(DUNGEON_MAP, mapIndex)) {
            m->tex = interfaceCtx->mapSegment;
            m->fmt = PORT_MINIMAP_I4;
            m->r = 100;
            m->g = 255;
            m->b = 255;
            m->w = MAP_I_TEX_WIDTH;
            m->h = MAP_I_TEX_HEIGHT;
            m->x = R_DGN_MINIMAP_X;
            m->y = R_DGN_MINIMAP_Y;
        } else {
            /* No map item: the frame still anchors the compass arrows. */
            m->w = MAP_I_TEX_WIDTH;
            m->h = MAP_I_TEX_HEIGHT;
            m->x = R_DGN_MINIMAP_X;
            m->y = R_DGN_MINIMAP_Y;
        }
        if (m->compass) {
            MapMark_Export(play);
        }
    } else {
        m->compass = 1;
        m->tex = interfaceCtx->mapSegment;
        m->fmt = PORT_MINIMAP_IA4;
        m->r = R_MINIMAP_COLOR(0);
        m->g = R_MINIMAP_COLOR(1);
        m->b = R_MINIMAP_COLOR(2);
        m->w = gMapData->owMinimapWidth[mapIndex];
        m->h = gMapData->owMinimapHeight[mapIndex];
        m->x = R_OW_MINIMAP_X;
        m->y = R_OW_MINIMAP_Y;
        if (((play->sceneId != SCENE_KAKARIKO_VILLAGE) &&
             (play->sceneId != SCENE_KOKIRI_FOREST) &&
             (play->sceneId != SCENE_ZORAS_FOUNTAIN)) ||
            (LINK_AGE_IN_YEARS != YEARS_ADULT)) {
            if (Map_RgdsEntranceVisible(mapIndex)) {
                m->iconX[m->numIcons] = gMapData->owEntranceIconPosX[sEntranceIconMapIndex];
                m->iconY[m->numIcons] = gMapData->owEntranceIconPosY[sEntranceIconMapIndex];
                m->numIcons++;
            }
        }
        if ((play->sceneId == SCENE_ZORAS_FOUNTAIN) &&
            (gSaveContext.save.info.infTable[INFTABLE_INDEX_1AX] & gBitFlags[INFTABLE_1A9_SHIFT])) {
            m->iconX[m->numIcons] = 270;
            m->iconY[m->numIcons] = 154;
            m->numIcons++;
        }
    }
    if (m->compass) {
        s16 tempX = player->actor.world.pos.x;
        s16 tempZ = player->actor.world.pos.z;

        tempX /= R_COMPASS_SCALE_X;
        tempZ /= R_COMPASS_SCALE_Y;
        m->playerX = 160.0f + (R_COMPASS_OFFSET_X + tempX) / 10.0f;
        m->playerY = 120.0f - (R_COMPASS_OFFSET_Y - tempZ) / 10.0f;
        m->playerYaw = player->actor.shape.rot.y;
        tempX = sPlayerInitialPosX;
        tempZ = sPlayerInitialPosZ;
        tempX /= R_COMPASS_SCALE_X;
        tempZ /= R_COMPASS_SCALE_Y;
        m->startX = 160.0f + (R_COMPASS_OFFSET_X + tempX) / 10.0f;
        m->startY = 120.0f - (R_COMPASS_OFFSET_Y - tempZ) / 10.0f;
        m->startYaw = 0x7FFF - sPlayerInitialDirection * 0x400;
    }
    m->serial++;
    return 1;
}

void Minimap_Draw(PlayState* play) {
    InterfaceContext* interfaceCtx = &play->interfaceCtx;
    s32 mapIndex = gSaveContext.mapIndex;

    OPEN_DISPS(play->state.gfxCtx, "../z_map_exp.c", 626);

    if (play->pauseCtx.state <= PAUSE_STATE_INIT) {
        switch (play->sceneId) {
            case SCENE_DEKU_TREE:
            case SCENE_DODONGOS_CAVERN:
            case SCENE_JABU_JABU:
            case SCENE_FOREST_TEMPLE:
            case SCENE_FIRE_TEMPLE:
            case SCENE_WATER_TEMPLE:
            case SCENE_SPIRIT_TEMPLE:
            case SCENE_SHADOW_TEMPLE:
            case SCENE_BOTTOM_OF_THE_WELL:
            case SCENE_ICE_CAVERN:
                if (Minimap_ExportToBottomRgds(play, 1)) {
                } else if (!R_MINIMAP_DISABLED) {
                    Gfx_SetupDL_39Overlay(play->state.gfxCtx);
                    gDPSetCombineLERP(OVERLAY_DISP++, 1, 0, PRIMITIVE, 0, TEXEL0, 0, PRIMITIVE, 0,
                                      1, 0, PRIMITIVE, 0, TEXEL0, 0, PRIMITIVE, 0);

                    if (CHECK_DUNGEON_ITEM(DUNGEON_MAP, mapIndex)) {
                        gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 100, 255, 255,
                                        interfaceCtx->minimapAlpha);

                        gDPLoadTextureBlock_4b(OVERLAY_DISP++, interfaceCtx->mapSegment, G_IM_FMT_I,
                                               MAP_I_TEX_WIDTH, MAP_I_TEX_HEIGHT, 0,
                                               G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP,
                                               G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);

                        gSPTextureRectangle(OVERLAY_DISP++, R_DGN_MINIMAP_X * 4,
                                            R_DGN_MINIMAP_Y * 4,
                                            (R_DGN_MINIMAP_X + MAP_I_TEX_WIDTH) * 4,
                                            (R_DGN_MINIMAP_Y + MAP_I_TEX_HEIGHT) * 4,
                                            G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
                    }

                    if (CHECK_DUNGEON_ITEM(DUNGEON_COMPASS, mapIndex)) {
                        Minimap_DrawCompassIcons(play);
                        Gfx_SetupDL_39Overlay(play->state.gfxCtx);
                        MapMark_Draw(play);
                    }
                }

                if (CHECK_BTN_ALL(play->state.input[0].press.button, BTN_L) &&
                    !Play_InCsMode(play)) {
                    PRINTF("Game_play_demo_mode_check=%d\n", Play_InCsMode(play));
                    if (!R_MINIMAP_DISABLED) {
                        SFX_PLAY_CENTERED(NA_SE_SY_CAMERA_ZOOM_UP);
                    } else {
                        SFX_PLAY_CENTERED(NA_SE_SY_CAMERA_ZOOM_DOWN);
                    }
                    R_MINIMAP_DISABLED ^= 1;
                }
                break;

            case SCENE_HYRULE_FIELD:
            case SCENE_KAKARIKO_VILLAGE:
            case SCENE_GRAVEYARD:
            case SCENE_ZORAS_RIVER:
            case SCENE_KOKIRI_FOREST:
            case SCENE_SACRED_FOREST_MEADOW:
            case SCENE_LAKE_HYLIA:
            case SCENE_ZORAS_DOMAIN:
            case SCENE_ZORAS_FOUNTAIN:
            case SCENE_GERUDO_VALLEY:
            case SCENE_LOST_WOODS:
            case SCENE_DESERT_COLOSSUS:
            case SCENE_GERUDOS_FORTRESS:
            case SCENE_HAUNTED_WASTELAND:
            case SCENE_HYRULE_CASTLE:
            case SCENE_DEATH_MOUNTAIN_TRAIL:
            case SCENE_DEATH_MOUNTAIN_CRATER:
            case SCENE_GORON_CITY:
            case SCENE_LON_LON_RANCH:
            case SCENE_OUTSIDE_GANONS_CASTLE:
                if (Minimap_ExportToBottomRgds(play, 0)) {
                } else if (!R_MINIMAP_DISABLED) {
                    Gfx_SetupDL_39Overlay(play->state.gfxCtx);

                    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
                    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, R_MINIMAP_COLOR(0), R_MINIMAP_COLOR(1),
                                    R_MINIMAP_COLOR(2), interfaceCtx->minimapAlpha);

                    gDPLoadTextureBlock_4b(OVERLAY_DISP++, interfaceCtx->mapSegment, G_IM_FMT_IA,
                                           gMapData->owMinimapWidth[mapIndex],
                                           gMapData->owMinimapHeight[mapIndex], 0,
                                           G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP,
                                           G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);

                    gSPTextureRectangle(OVERLAY_DISP++, R_OW_MINIMAP_X * 4, R_OW_MINIMAP_Y * 4,
                                        (R_OW_MINIMAP_X + gMapData->owMinimapWidth[mapIndex]) * 4,
                                        (R_OW_MINIMAP_Y + gMapData->owMinimapHeight[mapIndex]) * 4,
                                        G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);

                    if (((play->sceneId != SCENE_KAKARIKO_VILLAGE) &&
                         (play->sceneId != SCENE_KOKIRI_FOREST) &&
                         (play->sceneId != SCENE_ZORAS_FOUNTAIN)) ||
                        (LINK_AGE_IN_YEARS != YEARS_ADULT)) {
                        if (Map_RgdsEntranceVisible(mapIndex)) {
                            gDPLoadTextureBlock(OVERLAY_DISP++, gMapDungeonEntranceIconTex,
                                                G_IM_FMT_RGBA, G_IM_SIZ_16b, 8, 8, 0,
                                                G_TX_NOMIRROR | G_TX_WRAP,
                                                G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK,
                                                G_TX_NOLOD, G_TX_NOLOD);

                            /* Signed map coordinates can be negative; shifting them is undefined. */
                            gSPTextureRectangle(
                                OVERLAY_DISP++,
                                gMapData->owEntranceIconPosX[sEntranceIconMapIndex] * 4,
                                gMapData->owEntranceIconPosY[sEntranceIconMapIndex] * 4,
                                (gMapData->owEntranceIconPosX[sEntranceIconMapIndex] + 8) * 4,
                                (gMapData->owEntranceIconPosY[sEntranceIconMapIndex] + 8) * 4,
                                G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
                        }
                    }

                    if ((play->sceneId == SCENE_ZORAS_FOUNTAIN) &&
                        (gSaveContext.save.info.infTable[INFTABLE_INDEX_1AX] &
                         gBitFlags[INFTABLE_1A9_SHIFT])) {
                        gDPLoadTextureBlock(OVERLAY_DISP++, gMapDungeonEntranceIconTex,
                                            G_IM_FMT_RGBA, G_IM_SIZ_16b, 8, 8, 0,
                                            G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMIRROR | G_TX_WRAP,
                                            G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);

                        gSPTextureRectangle(OVERLAY_DISP++, 270 << 2, 154 << 2, 278 << 2, 162 << 2,
                                            G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
                    }

                    Minimap_DrawCompassIcons(play);
                }

                if (CHECK_BTN_ALL(play->state.input[0].press.button, BTN_L) &&
                    !Play_InCsMode(play)) {
                    if (!R_MINIMAP_DISABLED) {
                        SFX_PLAY_CENTERED(NA_SE_SY_CAMERA_ZOOM_UP);
                    } else {
                        SFX_PLAY_CENTERED(NA_SE_SY_CAMERA_ZOOM_DOWN);
                    }
                    R_MINIMAP_DISABLED ^= 1;
                }
                break;
        }
    }

    CLOSE_DISPS(play->state.gfxCtx, "../z_map_exp.c", 782);
}
