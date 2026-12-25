#ifndef RGDS_NATIVE_MESSAGE_BIND_H
#define RGDS_NATIVE_MESSAGE_BIND_H
/* Mark donor lookup functions weak so port/native_dialogue.c supplies the
 * strong wrappers delegating to rgds_dialogue_lookup(). */
#pragma weak Message_FindMessageJPN
#pragma weak Message_FindMessageNES
#pragma weak Message_FindCreditsMessage
#endif
