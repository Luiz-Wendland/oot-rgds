#include "native_sram.h"
#include "rgds_autosave.h"
#include <stdio.h>
#include <string.h>

/* One cartridge per process. Only the owner thread advances the debounce. */
static struct {
    unsigned char image[RGDS_SRAM_BYTES];
    int loaded, dirty;
    unsigned age;
} cart;

static struct {
    unsigned char before[RGDS_SRAM_BYTES];
    unsigned first, second, length, mask;
    int active, bad;
} transaction;

static int load(void)
{
    int result = PortRgds_SramLoad(cart.image, RGDS_SRAM_BYTES);
    if (result < 0) {
        fprintf(stderr, "[save] invalid SRAM or locked save session; refusing blank save\n");
        return 0;
    }
    cart.loaded = 1;
    if (result == RGDS_SRAM_READ_BACKUP) {
        fprintf(stderr, "[save] recovered complete backup SRAM; slot checks follow\n");
        cart.dirty = 1;
    }
    return 1;
}

int rgds_sram_transfer(unsigned offset, void *data, unsigned length, int writing)
{
    if (!cart.loaded && !load()) return 0;
    if (transaction.active && writing) {
        unsigned bit = 0;
        if (length == transaction.length) {
            if (offset == transaction.first) bit = 1;
            if (offset == transaction.second) bit = 2;
        }
        if (!bit || (transaction.mask & bit)) transaction.bad = 1;
        transaction.mask |= bit;
    }
    /* Out-of-window DMA historically completes without copying. */
    if (offset >= RGDS_SRAM_BYTES || length > RGDS_SRAM_BYTES - offset) return 1;
    if (length && !data) return 0;
    if (writing) {
        if (length) memcpy(cart.image + offset, data, length);
        cart.dirty = 1;
        cart.age = 0;
    } else if (length) {
        memcpy(data, cart.image + offset, length);
    }
    return 1;
}

int PortSram_FlushVerified(void)
{
    if (transaction.active) return 0;
    if (!cart.dirty) return 1;
    int result = PortRgds_SramCommit(cart.image, RGDS_SRAM_BYTES);
    cart.age = 0;
    if (result == RGDS_SRAM_DURABLE) {
        cart.dirty = 0;
        return 1;
    }
    fprintf(stderr, "[save] SRAM commit pending (result=%d); previous backup retained\n", result);
    return 0;
}

void PortSram_Tick(void)
{
    if (!transaction.active && cart.dirty && ++cart.age >= 10) PortSram_FlushNow();
}

void PortSram_FlushNow(void)
{
    (void)PortSram_FlushVerified();
}

int PortSram_AutosaveBegin(unsigned first, unsigned second, unsigned length)
{
    if (transaction.active || !cart.loaded || !length || first >= second ||
        second >= RGDS_SRAM_BYTES || length > second - first ||
        length > RGDS_SRAM_BYTES - second || !PortSram_FlushVerified()) return 0;
    memcpy(transaction.before, cart.image, RGDS_SRAM_BYTES);
    transaction.first = first;
    transaction.second = second;
    transaction.length = length;
    transaction.mask = 0;
    transaction.bad = 0;
    transaction.active = 1;
    return 1;
}

int PortSram_AutosaveFinish(int serialized)
{
    int result = RGDS_SRAM_NOT_PUBLISHED;
    if (!transaction.active) return result;
    transaction.active = 0;
    if (serialized && !transaction.bad && transaction.mask == 3 && cart.dirty &&
        !memcmp(cart.image + transaction.first, cart.image + transaction.second, transaction.length))
        result = PortRgds_SramCommit(cart.image, RGDS_SRAM_BYTES);
    if (result == RGDS_SRAM_NOT_PUBLISHED) memcpy(cart.image, transaction.before, RGDS_SRAM_BYTES);
    cart.dirty = result == RGDS_SRAM_VISIBLE_UNSYNCED;
    cart.age = 0;
    return result;
}
