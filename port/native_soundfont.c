/* Freestanding game-side cache ownership and soundfont publication. */
#include "array_count.h"
#include "native_soundfont.h"
extern u32 AudioLoad_GetRealTableIndex(s32 tableType, u32 id);

/* All graph storage shares the cache entry. Track owners only to cancel
 * pending sample preloads before their Sample* can be recycled. The native
 * PI shim copies each chunk synchronously; cancellation stops future chunks. */
static struct {
    uintptr_t base;
    u32 capacity;
} sRgdsFontOwners[ARRAY_COUNT(gAudioCtx.fontLoadStatus)];

void PortRgds_AudioCancelPreload(AudioPreloadReq* preload) {
    s32 i;
    if (preload->isFree) return;
    preload->isFree = true;
    for (i = 0; i < ARRAY_COUNT(gAudioCtx.asyncLoads); i++) {
        AudioAsyncLoad* job = &gAudioCtx.asyncLoads[i];
        if (job->status && job->retQueue == &gAudioCtx.preloadSampleQueue &&
            (u32)job->retMsg == (u32)preload->encodedInfo) {
            job->status = 0;
            if (osSendMesg(job->retQueue, (OSMesg)(uintptr_t)(u32)job->retMsg, OS_MESG_NOBLOCK) != 0)
                font64_fatal(0, "cannot deliver canceled preload completion");
            break;
        }
    }
}

void PortRgds_AudioForgetFont(s32 fontId) {
    uintptr_t base, sample;
    u32 capacity;
    s32 i;
    if (fontId < 0 || fontId >= ARRAY_COUNT(sRgdsFontOwners)) return;
    if (gAudioCtx.fontLoadStatus[fontId] == LOAD_STATUS_PERMANENTLY_LOADED) return;
    base = sRgdsFontOwners[fontId].base;
    capacity = sRgdsFontOwners[fontId].capacity;
    if (base && capacity) {
        for (i = 0; i < gAudioCtx.preloadSampleStackTop; i++) {
            AudioPreloadReq* preload = &gAudioCtx.preloadSampleStack[i];
            sample = (uintptr_t)preload->sample;
            if (!preload->isFree && sample >= base && sample - base < capacity)
                PortRgds_AudioCancelPreload(preload);
        }
    }
    sRgdsFontOwners[fontId].base = 0;
    sRgdsFontOwners[fontId].capacity = 0;
    if (gAudioCtx.soundFontList && gAudioCtx.soundFontTable &&
        fontId < gAudioCtx.soundFontTable->header.numEntries) {
        SoundFont* font = &gAudioCtx.soundFontList[fontId];
        font->instruments = NULL;
        font->drums = NULL;
        font->soundEffects = NULL;
        gAudioCtx.fontLoadStatus[fontId] = LOAD_STATUS_NOT_LOADED;
    }
}

void PortRgds_AudioForgetTransientFonts(void) {
    s32 i;
    for (i = 0; i < ARRAY_COUNT(sRgdsFontOwners); i++)
        PortRgds_AudioForgetFont(i);
}

Font64Bank rgds_font_bank(s32 id, s32 base, u32 medium) {
    Font64Bank bank = {0};
    if (id == 0xFF) return bank;
    if (id < 0 || id >= gAudioCtx.sampleBankTable->header.numEntries)
        font64_fatal(id, "invalid sample bank index");
    id = AudioLoad_GetRealTableIndex(SAMPLE_TABLE, id);
    if (id < 0 || id >= gAudioCtx.sampleBankTable->header.numEntries)
        font64_fatal(id, "invalid sample bank alias");
    bank.base = (u32)base; /* original scalar ROM/low-RAM address */
    bank.size = gAudioCtx.sampleBankTable->entries[id].size;
    bank.medium = medium;
    bank.present = bank.size != 0;
    if (medium == MEDIUM_RAM && (bank.base >= 0x80000000u || bank.size > 0x80000000u-bank.base))
        font64_fatal(id, "sample bank outside native command address range");
    return bank;
}

void rgds_font_reset_owners(void) {
    s32 i;
    for (i = 0; i < ARRAY_COUNT(sRgdsFontOwners); i++) {
        sRgdsFontOwners[i].base = 0;
        sRgdsFontOwners[i].capacity = 0;
    }
}

void rgds_font_publish(s32 fontId, void *fontDataStartAddr, const Font64Bank banks[2]) {
    Font64View view;
    SoundFont* font;
    u32 rawSize, capacity;
    unsigned i;
    if (fontId < 0 || fontId >= ARRAY_COUNT(sRgdsFontOwners) ||
        fontId >= gAudioCtx.soundFontTable->header.numEntries)
        font64_fatal(fontId, "invalid font index");
    font = &gAudioCtx.soundFontList[fontId];
    rawSize = gAudioCtx.soundFontTable->entries[fontId].size;
    capacity = font64_cache_size(rawSize);
    if (!capacity || (uintptr_t)fontDataStartAddr < 0x00100000u ||
        (uintptr_t)fontDataStartAddr >= 0x80000000u ||
        capacity > 0x80000000u-(uintptr_t)fontDataStartAddr)
        font64_fatal(fontId, "font allocation outside native command address range");
    if (!font64_cache_decode(fontDataStartAddr, capacity, rawSize,
            font->numInstruments > 126 ? 126 : font->numInstruments,
            font->numDrums, font->numSfx, banks, &view))
        font64_fatal(fontId, "malformed or oversized native soundfont");
    /* Publish only a fully decoded graph; all storage belongs to this cache. */
    font->instruments = (Instrument**)view.instruments;
    font->drums = (Drum**)view.drums;
    font->soundEffects = (SoundEffect*)view.sfx;
    if (font->numInstruments > 126) font->numInstruments = 126;
    sRgdsFontOwners[fontId].base = (uintptr_t)fontDataStartAddr;
    sRgdsFontOwners[fontId].capacity = capacity;
    /* Bound the original optional sample preload scratch list. Other
     * samples remain available via normal on-demand DMA. */
    for (i = 0; i < view.sample_count; i++) {
        Sample* sample = (Sample*)view.samples[i];
        if (sample->size && sample->unk_bit26 && sample->medium != MEDIUM_RAM &&
            gAudioCtx.numUsedSamples < ARRAY_COUNT(gAudioCtx.usedSamples))
            gAudioCtx.usedSamples[gAudioCtx.numUsedSamples++] = sample;
    }
}
