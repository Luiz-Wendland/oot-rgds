/* NTSC glyph sources. The ordered list lives in the message bank; adjacent
 * linker symbols need not be contiguous in a repacked image. */
#include "dma.h"
#include "font.h"
#include "kanread.h"
#include "message.h"
#include "message_data_static.h"
#include "segment_symbols.h"
#include "native_messages.h"

static void glyph(u8 *dest, uintptr_t bank, u32 offset) {
    DMA_REQUEST_SYNC(dest, bank + offset, FONT_CHAR_TEX_SIZE, "native_font.c", __LINE__);
}

void Font_LoadCharWide(Font *font, u16 character, u16 index) {
    glyph(font->charTexBuf + index, (uintptr_t)_kanjiSegmentRomStart,
          Kanji_OffsetFromShiftJIS(character));
}

void Font_LoadChar(Font *font, u8 character, u16 index) {
    glyph(font->charTexBuf + index, (uintptr_t)_nes_font_staticSegmentRomStart,
          character * FONT_CHAR_TEX_SIZE);
}

void Font_LoadMessageBoxIcon(Font *font, u16 icon) {
    glyph(font->iconBuf, (uintptr_t)_message_staticSegmentRomStart,
          4 * MESSAGE_STATIC_TEX_SIZE + icon * FONT_CHAR_TEX_SIZE);
}

void Font_LoadOrderedFont(Font *font) {
    u32 i, written = 0;
    if (!PortRgds_MessageSpan(RGDS_MSG_JPN, _message_0xFFFC_jpn, &font->msgOffset, &font->msgLength) ||
        (font->msgLength & 1) || font->msgLength > sizeof(font->msgBufWide) ||
        !PortRgds_CopyMessage(RGDS_MSG_JPN, font->msgOffset, font->msgLength,
                              font->msgBufWide, sizeof(font->msgBufWide)))
        PortRgds_MessageFault("ordered font span invalid", RGDS_MSG_JPN, 0xFFFC);
    for (i = 0; i < font->msgLength / sizeof(u16); ++i) {
        u16 code = font->msgBufWide[i];
        if (code == MESSAGE_WIDE_END) return;
        if (code == MESSAGE_WIDE_NEWLINE) continue;
        if (written > sizeof(font->fontBuf) - FONT_CHAR_TEX_SIZE)
            PortRgds_MessageFault("ordered glyph buffer overflow", RGDS_MSG_JPN, i);
        glyph(font->fontBuf + written, (uintptr_t)_kanjiSegmentRomStart,
              Kanji_OffsetFromShiftJIS(code));
        written += FONT_CHAR_TEX_SIZE;
    }
    PortRgds_MessageFault("unterminated ordered font", RGDS_MSG_JPN, 0xFFFC);
}
