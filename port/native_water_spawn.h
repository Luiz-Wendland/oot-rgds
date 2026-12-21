#ifndef RGDS_NATIVE_WATER_SPAWN_H
#define RGDS_NATIVE_WATER_SPAWN_H
#include "play_state.h"
#include "player.h"
#include "overlays/actors/ovl_En_Encount1/z_en_encount1.h"
#include "rgds_fix_rules.h"
#include "rgds_settings.h"
void EnEncount1_SpawnStalchildOrWolfos(EnEncount1 *this, PlayState *play);
#ifdef RGDS_WATER_SPAWN_BIND
#pragma weak EnEncount1_SpawnStalchildOrWolfos
#endif
#endif
