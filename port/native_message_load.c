/* Game-side Message_Find* overrides for src/code/z_message.c. */
#include "native_dialogue.h"
#include "play_state.h"

extern MessageTableEntry *sJpnMessageEntryTablePtr;
extern MessageTableEntry *sNesMessageEntryTablePtr;
extern MessageTableEntry *sStaffMessageEntryTablePtr;

void Message_FindMessageJPN(PlayState *play, u16 textId) {
    rgds_dialogue_lookup(&play->msgCtx.font, sJpnMessageEntryTablePtr, RGDS_MSG_JPN, textId);
}

void Message_FindMessageNES(PlayState *play, u16 textId) {
    rgds_dialogue_lookup(&play->msgCtx.font, sNesMessageEntryTablePtr, RGDS_MSG_NES, textId);
}

void Message_FindCreditsMessage(PlayState *play, u16 textId) {
    rgds_dialogue_lookup(&play->msgCtx.font, sStaffMessageEntryTablePtr, RGDS_MSG_STAFF, textId);
}
