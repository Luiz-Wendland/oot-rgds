/* Game-side dialogue policy. The interpreter owns page changes and input. */
#include "native_dialogue.h"
#include "play_state.h"

#include "rgds_settings.h"

extern MessageTableEntry *sJpnMessageEntryTablePtr;
extern MessageTableEntry *sNesMessageEntryTablePtr;
extern MessageTableEntry *sStaffMessageEntryTablePtr;

void rgds_dialogue_lookup(Font *font, const MessageTableEntry *table, unsigned bank, u16 id) {
    const MessageTableEntry *entry = table;
    while (entry->textId != 0xffff && entry->textId != id) ++entry;
    if (entry->textId == 0xffff) {
        if (bank == RGDS_MSG_STAFF)
            PortRgds_MessageFault("missing staff message", bank, id);
        entry = table; /* NTSC fallback for Japanese and English dialogue. */
    }
    if (!PortRgds_MessageSpan(bank, entry->segment, &font->msgOffset, &font->msgLength))
        PortRgds_MessageFault("message table span invalid", bank, id);
    font->charTexBuf[0] = entry->typePos;
}

void rgds_dialogue_choice(MessageContext *ctx) {
    if (!PortRgds_BetterOwlEnabled()) return;
    switch (ctx->textId) {
        case 0x2066: case 0x607b: case 0x10c2: case 0x10c6: case 0x206a:
            ctx->choiceIndex = 1;
            break;
    }
}

void rgds_dialogue_advance(const MessageContext *ctx) {
    PortRgds_SettingsTrace("A vanilla advance", ctx->textId, ctx->msgMode,
                           ctx->textboxEndType, ctx->textDrawPos);
}

int rgds_dialogue_reveal(MessageContext *ctx, int credits, int blocked, int wide) {
    int enabled = PortRgds_FastTextEnabled();
    unsigned reveal = 0;
    PortRgds_SettingsTrace("A displaying", ctx->textId, ctx->textDrawPos, ctx->decodedTextLen, enabled);
    if (enabled && !blocked && !credits) {
        const void *buf = wide ? (const void *)ctx->msgBufDecodedWide : (const void *)ctx->msgBufDecoded;
        reveal = PortRgds_RevealText(buf, ctx->decodedTextLen, ctx->textDrawPos, wide);
    }
    if (!reveal) {
        PortRgds_SettingsTrace("A unchanged", ctx->textId, ctx->textDrawPos, ctx->decodedTextLen, blocked);
        return 0;
    }
    ctx->textDrawPos = reveal;
    PortRgds_SettingsTrace("A revealed", ctx->textId, reveal, ctx->decodedTextLen, ctx->textUnskippable);
    return 1;
}

void Message_FindMessageJPN(PlayState *play, u16 textId) {
    rgds_dialogue_lookup(&play->msgCtx.font, sJpnMessageEntryTablePtr, RGDS_MSG_JPN, textId);
}

void Message_FindMessageNES(PlayState *play, u16 textId) {
    rgds_dialogue_lookup(&play->msgCtx.font, sNesMessageEntryTablePtr, RGDS_MSG_NES, textId);
}

void Message_FindCreditsMessage(PlayState *play, u16 textId) {
    rgds_dialogue_lookup(&play->msgCtx.font, sStaffMessageEntryTablePtr, RGDS_MSG_STAFF, textId);
}
