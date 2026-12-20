#ifndef RGDS_NATIVE_DIALOGUE_H
#define RGDS_NATIVE_DIALOGUE_H
#include "native_messages.h"
#include "message.h"
#include "message_data_static.h"

void rgds_dialogue_lookup(Font *font, const MessageTableEntry *table, unsigned bank, u16 id);
void rgds_dialogue_choice(MessageContext *ctx);
void rgds_dialogue_advance(const MessageContext *ctx);
int rgds_dialogue_reveal(MessageContext *ctx, int credits, int blocked, int wide);
#endif
